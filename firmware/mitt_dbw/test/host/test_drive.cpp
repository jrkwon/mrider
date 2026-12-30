// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// DriveControl (04 §7, 06 §7 test_drive): on a simulated drive wheel and its x4 encoder
// (sim/drive_wheel.h) through WheelSpeed, as in the firmware.
//   - the loop runs only in MANUAL_RC and AUTONOMOUS, with Enabled() gains; elsewhere effort 0
//   - targets and their caps, the AUTONOMOUS speed deadband (team default, not in 04), the a_max
//     ramp, REV, DIR, CRP, the conditional integral and the first-move cap
//   - "PC 테스트에 넣을 것" of 04 §7 with the real N, M, K, K_run: a reversed motor or encoder
//     with the throttle held or released, not stopping after the target went to 0, one channel
//     stuck HIGH or LOW and both channels gone (also at a small v_ref), the encoder lost while
//     running at 0.4 and 1.0 m/s: all latch. A flickering channel at rest, full-speed reversals
//     and stops, fast forward-back repeats, releasing the throttle: none latch.
// The rig plays the Supervisor's part: once a watch reported, the next tick is ESTOP (effort 0).
// Gains are the test values of sim/gains_fixture.h (effort_max 0.30: the wheel tops out at
// ~0.44 m/s), or FastGains() (effort_max 0.8) where the test needs 1.0 m/s.
//   ./test/host/run_host_tests.sh

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include <algorithm>
#include <initializer_list>
#include <limits>

#include "check.h"
#include "config/mitt_config.h"
#include "core/control/drive_control.h"
#include "core/control/gains.h"
#include "core/dbw_logic.h"
#include "core/input/command_freshness.h"
#include "core/input/rc_input.h"
#include "core/input/wheel_speed.h"
#include "core/types.h"
#include "sim/drive_wheel.h"
#include "sim/gains_fixture.h"
#include "sim/vehicle_fixture.h"

namespace {

using mitt::config::kDriveAccelMax;
using mitt::config::kDriveCmdDeadbandMps;
using mitt::config::kDriveEffortCeiling;
using mitt::config::kDriveFirstMoveDelta;
using mitt::config::kDriveFirstMoveMargin;
using mitt::config::kDriveIntegralMax;
using mitt::config::kDriveNoRespEffort;
using mitt::config::kDriveNoRespMs;
using mitt::config::kDriveRollingTicks;
using mitt::config::kDriveRunDropMs;
using mitt::config::kDriveStopTimeoutMs;
using mitt::config::kDriveVmaxFwd;
using mitt::config::kDriveVmaxRc;
using mitt::config::kDriveVmaxRev;
using mitt::config::kTickUs;
using mitt::core::CommandOut;
using mitt::core::DefaultGains;
using mitt::core::DriveControl;
using mitt::core::DriveGains;
using mitt::core::DriveOut;
using mitt::core::DriveWatch;
using mitt::core::RcOut;
using mitt::core::SupervisorState;
using mitt::core::WheelOut;
using mitt::core::WheelSpeed;
using mitt::test::DriveLoopGains;
using mitt::test::DriveWheel;
using Stuck = mitt::test::DriveWheel::Stuck;

constexpr float kMetersPerTick = 0.643f / 36.0f;  // Vehicle2Like(), sim/drive_wheel.h
constexpr float kDt = static_cast<float>(kTickUs) * 1e-6f;
constexpr float kStep = kDriveAccelMax * kDt;  // the most v_ref moves in one tick
constexpr uint64_t Ms(uint32_t ms) { return uint64_t{ms} * 1000u; }

bool Near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

// effort_max 0.8: the wheel reaches 1.0 m/s (FF 0.6 at 1.0 m/s, sim wheel 2 m/s per effort).
DriveGains FastGains() {
  DriveGains g = DriveLoopGains().drive;
  g.effort_max = 0.8f;
  return g;
}

DriveGains WithKp(DriveGains g, float kp_v, float ki_v) {
  g.kp_v = kp_v;
  g.ki_v = ki_v;
  return g;
}

// The first-move cap of 04 §7 for this v_ref.
float FirstMoveCap(const DriveGains& g, float v_ref) {
  const float ff = g.kff * fabsf(v_ref) + (v_ref != 0.0f ? g.u_static : 0.0f);
  return std::max(ff + kDriveFirstMoveMargin, kDriveNoRespEffort + kDriveFirstMoveDelta);
}

// A DriveControl driven tick by tick on the simulated wheel, the count through WheelSpeed.
struct DriveRig {
  explicit DriveRig(const DriveGains& g = DriveLoopGains().drive, int8_t ticks_sign = 1)
      : gains(g), ctl(g), speed(kMetersPerTick, ticks_sign) {
    wheel.meters_per_tick = kMetersPerTick;
    rc.ok = true;
    rc.lost = false;
    cmd.fresh = true;
    cmd.stale = false;
  }

  DriveOut Step() {
    now_us += kTickUs;
    w = speed.Update(wheel.Count(), now_us);
    // The Supervisor latches a reported watch and is in ESTOP from the next tick (04 §3).
    const SupervisorState s = Latched() ? SupervisorState::kEstopNeutral : state;
    prev = out;
    out = ctl.Update(s, w, rc, cmd, kTickUs, now_us);
    if (out.report.watch != DriveWatch::kNone) {
      ++events;
      if (!Latched()) {
        latched = out.report.watch;
        latch_us = now_us;
        event_effort = out.effort;
        effort_before_event = prev.effort;
      }
    }
    max_abs_u = std::max(max_abs_u, fabsf(out.effort));
    wheel.Step(out.effort, kDt);
    return out;
  }
  DriveOut Run(uint32_t ms) {
    const uint64_t end = now_us + Ms(ms);
    while (now_us < end) Step();
    return out;
  }
  template <typename Pred>
  bool RunUntil(Pred done, uint32_t max_ms) {
    const uint64_t end = now_us + Ms(max_ms);
    while (now_us < end) {
      Step();
      if (done(*this)) return true;
    }
    return false;
  }
  bool Latched() const { return latched != DriveWatch::kNone; }
  bool Rolling() const {
    return w.net_ticks > kDriveRollingTicks || -w.net_ticks > kDriveRollingTicks;
  }

  DriveGains gains;
  DriveControl ctl;
  WheelSpeed speed;
  DriveWheel wheel;
  SupervisorState state = SupervisorState::kManualRc;
  RcOut rc;
  CommandOut cmd;
  uint64_t now_us = 0;
  WheelOut w;
  DriveOut out;
  DriveOut prev;
  DriveWatch latched = DriveWatch::kNone;
  uint64_t latch_us = 0;
  int events = 0;
  float event_effort = std::numeric_limits<float>::quiet_NaN();
  float effort_before_event = 0.0f;
  float max_abs_u = 0.0f;
};

bool IsLatched(const DriveRig& r) { return r.Latched(); }

const char* WatchName(DriveWatch w) {
  switch (w) {
    case DriveWatch::kNone:
      return "none";
    case DriveWatch::kNoResponse:
      return "no_response";
    case DriveWatch::kSign:
      return "sign";
    case DriveWatch::kEncoder:
      return "encoder";
    case DriveWatch::kRunDrop:
      return "run_drop";
  }
  return "?";
}

// ---- basic behaviour ---------------------------------------------------------------------------

void test_effort_is_exactly_0_in_every_estop_state_and_arming() {
  for (const SupervisorState s : {SupervisorState::kEstopCentering, SupervisorState::kEstopNeutral,
                                  SupervisorState::kArming}) {
    // Asked for full speed while the loop must not run.
    DriveRig idle;
    idle.state = s;
    idle.rc.throttle = 1.0f;
    idle.cmd.speed_mps = 1.0f;
    for (int i = 0; i < 100; ++i) {
      const DriveOut o = idle.Step();
      CHECK(o.effort == 0.0f);
      CHECK(!o.loop_on);
      CHECK(o.v_ref == 0.0f);
      CHECK(o.report.watch == DriveWatch::kNone);
    }

    // Driving, then the state changes: 0 in the very first tick, no ramp down; every control
    // state cleared.
    DriveRig rig;
    rig.rc.throttle = 0.5f;
    rig.Run(2000);
    CHECK(rig.out.effort > 0.1f);
    CHECK(rig.w.speed_mps > 0.2f);
    rig.state = s;
    for (int i = 0; i < 200; ++i) {
      const DriveOut o = rig.Step();
      CHECK(o.effort == 0.0f);
      CHECK(!o.loop_on);
      CHECK(rig.ctl.integral() == 0.0f);
    }
    CHECK(rig.w.stopped);  // the wheel coasted to a stop
    // Back in MANUAL_RC the ramp starts from 0 again.
    rig.state = SupervisorState::kManualRc;
    const DriveOut o = rig.Step();
    CHECK(o.loop_on);
    CHECK(o.v_ref > 0.0f && o.v_ref <= kStep * 1.0001f);
    CHECK(!rig.Latched());
  }
}

void test_disabled_with_effort_max_0() {
  DriveGains g = DriveLoopGains().drive;
  CHECK(DriveControl::Enabled(g));
  g.effort_max = 0.0f;
  CHECK(!DriveControl::Enabled(g));

  DriveRig rig(g);
  rig.rc.throttle = 1.0f;
  for (int i = 0; i < 300; ++i) {
    const DriveOut o = rig.Step();
    CHECK(o.effort == 0.0f);
    CHECK(!o.loop_on);
  }
  CHECK(rig.wheel.pos_m == 0.0f);

  // The shipped config: the ceiling 0 gives effort_max 0, so the loop never runs (06 §8 stage 5,
  // the bench raises the ceiling).
  CHECK(DriveControl::Enabled(DefaultGains().drive) == (kDriveEffortCeiling > 0.0f));
  CHECK(DefaultGains().drive.effort_max <= kDriveEffortCeiling);
  const mitt::core::DbwLogic logic(mitt::test::Vehicle2Like());  // the firmware's gains
  CHECK(logic.drive_loop_enabled() == (kDriveEffortCeiling > 0.0f));

  // Every other gain must be finite and >= 0, effort_max at most 1.
  const float nan = std::numeric_limits<float>::quiet_NaN();
  DriveGains bad = DriveLoopGains().drive;
  bad.effort_max = 1.5f;
  CHECK(!DriveControl::Enabled(bad));
  bad = DriveLoopGains().drive;
  bad.kff = nan;
  CHECK(!DriveControl::Enabled(bad));
  bad = DriveLoopGains().drive;
  bad.kp_v = -0.1f;
  CHECK(!DriveControl::Enabled(bad));
  bad = DriveLoopGains().drive;
  bad.ki_v = std::numeric_limits<float>::infinity();
  CHECK(!DriveControl::Enabled(bad));
  bad = DriveLoopGains().drive;
  bad.u_static = -0.01f;
  CHECK(!DriveControl::Enabled(bad));
  bad = DriveLoopGains().drive;
  bad.effort_max = 1.0f;
  CHECK(DriveControl::Enabled(bad));
}

void test_manual_rc_target_is_throttle_times_1_m_per_s_capped_1_0_and_0_5() {
  CHECK(kDriveVmaxRc == 1.0f && kDriveVmaxFwd == 1.0f && kDriveVmaxRev == 0.5f);
  struct Case {
    float throttle;
    float v_ref;
  };
  for (const Case c : {Case{0.3f, 0.3f}, Case{0.6f, 0.6f}, Case{1.0f, 1.0f}, Case{-0.4f, -0.4f},
                       Case{-1.0f, -0.5f}}) {
    DriveRig rig;
    rig.cmd.speed_mps = 0.05f;  // AUTONOMOUS's target: not read in MANUAL_RC
    rig.rc.throttle = c.throttle;
    rig.Run(3000);
    CHECK(Near(rig.out.v_ref, c.v_ref, 1e-5f));
    CHECK(rig.out.effort * c.v_ref > 0.0f);
    CHECK(rig.w.speed_mps * c.v_ref > 0.0f);  // the wheel turns that way
    CHECK(!rig.Latched());
  }
}

void test_autonomous_target_is_the_command_speed_capped() {
  struct Case {
    float cmd;
    float v_ref;
  };
  const float nan = std::numeric_limits<float>::quiet_NaN();
  for (const Case c : {Case{0.2f, 0.2f}, Case{0.7f, 0.7f}, Case{3.0f, 1.0f}, Case{-0.3f, -0.3f},
                       Case{-2.0f, -0.5f}, Case{nan, 0.0f}}) {
    DriveRig rig;
    rig.state = SupervisorState::kAutonomous;
    rig.rc.throttle = 1.0f;  // the stick is not read in AUTONOMOUS
    rig.cmd.speed_mps = c.cmd;
    rig.Run(3000);
    CHECK(Near(rig.out.v_ref, c.v_ref, 1e-5f));
    CHECK(rig.out.loop_on);
    CHECK(!rig.Latched());
    if (c.v_ref == 0.0f) {
      CHECK(rig.out.effort == 0.0f);
      CHECK(rig.wheel.pos_m == 0.0f);
    }
  }
}

void test_autonomous_tiny_speed_is_0_and_crp_holds() {
  // Without the deadband a 1e-6 m/s command gave FF = sign(v_ref) x u_static and the wheel crept
  // ~8 cm in 5 s with no latch (config::kDriveCmdDeadbandMps). Below it: CRP, exactly 0.
  CHECK(kDriveCmdDeadbandMps == mitt::config::kRcStickDeadband * kDriveVmaxRc);
  for (const float s : {1e-6f, -1e-6f, 1e-4f, 0.01f, -0.01f, 0.049f, -0.049f}) {
    DriveRig rig;
    rig.state = SupervisorState::kAutonomous;
    rig.cmd.speed_mps = s;
    for (int i = 0; i < 1000; ++i) {  // ~5 s
      const DriveOut o = rig.Step();
      CHECK(o.loop_on);
      CHECK(o.v_ref == 0.0f);
      CHECK(o.effort == 0.0f);
    }
    CHECK(rig.wheel.pos_m == 0.0f);
    CHECK(!rig.Latched());
  }
  // A command that falls into the deadband while driving: the ramp down, then CRP.
  DriveRig rig;
  rig.state = SupervisorState::kAutonomous;
  rig.cmd.speed_mps = 0.4f;
  rig.Run(3000);
  CHECK(rig.w.speed_mps > 0.2f);
  rig.cmd.speed_mps = 0.01f;
  CHECK(rig.RunUntil([](const DriveRig& r) { return r.out.v_ref == 0.0f && r.w.stopped; }, 3000));
  rig.Run(100);  // the last millimetres of the coast
  const float settled = rig.wheel.pos_m;
  for (int i = 0; i < 400; ++i) CHECK(rig.Step().effort == 0.0f);
  CHECK(rig.wheel.pos_m == settled);
  CHECK(!rig.Latched());
  // At the deadband the command is a target, the same smallest one as the stick just outside
  // its 5 % deadband in MANUAL_RC.
  for (const float s : {kDriveCmdDeadbandMps, -kDriveCmdDeadbandMps}) {
    DriveRig at;
    at.state = SupervisorState::kAutonomous;
    at.cmd.speed_mps = s;
    at.Run(1000);
    CHECK(Near(at.out.v_ref, s, 1e-6f));
    CHECK(at.out.effort * s > 0.0f);
    DriveRig stick;
    stick.rc.throttle = s / kDriveVmaxRc;
    stick.Run(1000);
    CHECK(Near(stick.out.v_ref, at.out.v_ref, 1e-6f));
  }
}

void test_v_ref_ramps_at_a_max_and_restarts_from_0_on_a_sign_change() {
  // Wheels held (blocked) so that REV takes no part: only the ramp moves v_ref. Each phase stays
  // under the 1 s of watch 1.
  DriveRig rig;
  rig.wheel.blocked = true;
  rig.rc.throttle = 1.0f;
  float last = 0.0f;
  for (int i = 1; i <= 80; ++i) {
    const DriveOut o = rig.Step();
    CHECK(Near(o.v_ref, static_cast<float>(i) * kStep, 1e-5f));
    CHECK(fabsf(o.v_ref - last) <= kStep * 1.0001f);
    last = o.v_ref;
  }
  // The target turns over: v_ref goes down to exactly 0, never past it in one tick, then on.
  rig.rc.throttle = -1.0f;
  bool hit_zero = false;
  bool negative = false;
  for (int i = 0; i < 160; ++i) {
    const DriveOut o = rig.Step();
    CHECK(fabsf(o.v_ref - last) <= kStep * 1.0001f);
    if (!hit_zero) {
      CHECK(o.v_ref >= 0.0f);  // positive until it has been exactly 0
      if (o.v_ref == 0.0f) hit_zero = true;
    } else if (o.v_ref < 0.0f) {
      if (!negative) CHECK(o.v_ref >= -kStep * 1.0001f);  // from 0
      negative = true;
    }
    last = o.v_ref;
  }
  CHECK(hit_zero);
  CHECK(negative);
  CHECK(last < -0.1f);
  CHECK(!rig.Latched());
}

// ---- direction changes -------------------------------------------------------------------------

void test_reverse_command_while_rolling_holds_v_ref_at_0_and_u_has_no_step() {
  // 04 §7 "전진 중 후진 명령: u가 계단처럼 튀지 않고 v_ref가 0부터 오름".
  DriveRig rig;
  rig.rc.throttle = 0.6f;
  rig.Run(3000);
  CHECK(rig.w.speed_mps > 0.35f);
  CHECK(rig.Rolling());

  rig.rc.throttle = -1.0f;
  DriveOut o = rig.Step();
  CHECK(o.v_ref == 0.0f);  // REV: held at 0 at once
  CHECK(o.effort >= 0.0f);
  bool released = false;
  float first_ref = 0.0f;
  float first_neg_u = 0.0f;
  float last_ref = 0.0f;
  for (int i = 0; i < 1000; ++i) {
    o = rig.Step();
    if (rig.w.net_ticks > kDriveRollingTicks) {
      CHECK(o.v_ref == 0.0f);   // REV while it still rolls forward
      CHECK(o.effort >= 0.0f);  // DIR: never effort against the rolling wheel
    }
    if (!released && o.v_ref != 0.0f) {
      released = true;
      first_ref = o.v_ref;
    } else if (released) {
      CHECK(fabsf(o.v_ref - last_ref) <= kStep * 1.0001f);
    }
    if (first_neg_u == 0.0f && o.effort < 0.0f) first_neg_u = o.effort;
    last_ref = o.v_ref;
  }
  CHECK(released);
  CHECK(first_ref < 0.0f && first_ref >= -kStep * 1.0001f);  // from 0, at a_max
  // The first reverse effort is the small start effort, not a step to effort_max.
  CHECK(first_neg_u < 0.0f);
  CHECK(-first_neg_u <= kDriveNoRespEffort + kDriveFirstMoveDelta + 1e-6f);
  CHECK(Near(o.v_ref, -0.5f, 1e-5f));
  CHECK(rig.w.speed_mps < -0.3f);
  CHECK(!rig.Latched());
}

void test_dir_blocks_effort_against_the_rolling_direction() {
  // The wheel pushed forward at 0.6 m/s (downhill, by hand) while the target is 0.1 m/s forward:
  // P alone (kp 1.0) asks for braking, which a one-quadrant drive must not give (DIR, 04 §7).
  DriveRig rig(WithKp(DriveLoopGains().drive, 1.0f, 0.2f));
  rig.wheel.forced_speed = 0.6f;
  rig.state = SupervisorState::kEstopNeutral;  // WheelSpeed fills its window first
  rig.Run(400);
  CHECK(rig.Rolling());
  rig.state = SupervisorState::kManualRc;
  rig.rc.throttle = 0.1f;
  for (int i = 0; i < 300; ++i) {
    const DriveOut o = rig.Step();
    CHECK(o.loop_on);
    CHECK(o.effort == 0.0f);            // FF + P < 0 against the rolling wheel -> 0
    CHECK(rig.ctl.integral() == 0.0f);  // DIR ticks do not integrate
  }
  CHECK(Near(rig.out.v_ref, 0.1f, 1e-5f));  // the ramp itself is not held (no REV: same sign)
  CHECK(!rig.Latched());

  // Rolling backward with a forward target: REV holds v_ref at 0, and P (+) is blocked too.
  DriveRig back(WithKp(DriveLoopGains().drive, 1.0f, 0.2f));
  back.wheel.forced_speed = -0.4f;
  back.state = SupervisorState::kEstopNeutral;
  back.Run(400);
  back.state = SupervisorState::kManualRc;
  back.rc.throttle = 0.5f;
  for (int i = 0; i < 300; ++i) {
    const DriveOut o = back.Step();
    CHECK(o.v_ref == 0.0f);
    CHECK(o.effort == 0.0f);
  }
  CHECK(!back.Latched());
}

// ---- CRP, the integral, the first-move cap -----------------------------------------------------

void test_crp_gives_exactly_0_with_target_0_and_stopped() {
  // At rest with the stick centred: exactly 0 (06-bench-test.md 5a "no creep"), the loop on.
  DriveRig rig;
  for (int i = 0; i < 200; ++i) {
    const DriveOut o = rig.Step();
    CHECK(o.loop_on);
    CHECK(o.effort == 0.0f);
    CHECK(o.v_ref == 0.0f);
  }
  // After a drive: once v_ref is 0 and the wheel stopped, exactly 0 again, whatever the integral
  // and P were.
  rig.rc.throttle = 0.4f;
  rig.Run(2000);
  rig.rc.throttle = 0.0f;
  CHECK(rig.RunUntil([](const DriveRig& r) { return r.out.v_ref == 0.0f && r.w.stopped; }, 3000));
  const float pos = rig.wheel.pos_m;
  rig.Run(100);  // the wheel coasts its last millimetres
  const float settled = rig.wheel.pos_m;
  for (int i = 0; i < 200; ++i) {
    const DriveOut o = rig.Step();
    CHECK(o.effort == 0.0f);
  }
  CHECK(rig.wheel.pos_m == settled);
  CHECK(settled - pos < 2.0f * kMetersPerTick);
  // A slow creep (by hand, 1 tick in 0.6 s) is still "stopped": CRP keeps u at exactly 0.
  rig.wheel.forced_speed = 0.03f;
  for (int i = 0; i < 400; ++i) {
    const DriveOut o = rig.Step();
    CHECK(rig.w.stopped);
    CHECK(o.effort == 0.0f);
  }
  CHECK(!rig.Latched());
}

void test_integral_resets_at_v_ref_0_and_on_sign_change_and_freezes_when_clamped() {
  // Clamped at effort_max (v_ref 1.0, the wheel tops out at ~0.44 m/s): frozen.
  {
    DriveRig rig;
    rig.rc.throttle = 1.0f;
    int clamped = 0;
    for (int i = 0; i < 800; ++i) {
      const float before = rig.ctl.integral();
      const DriveOut o = rig.Step();
      if (fabsf(o.effort) >= rig.gains.effort_max) {
        CHECK(rig.ctl.integral() == before);
        ++clamped;
      }
      CHECK(fabsf(rig.ctl.integral()) <= kDriveIntegralMax);
    }
    CHECK(clamped > 300);
    // v_ref back to 0: cleared in that tick, so releasing the throttle always slows the car.
    rig.rc.throttle = 0.0f;
    CHECK(rig.RunUntil([](const DriveRig& r) { return r.out.v_ref == 0.0f; }, 3000));
    CHECK(rig.ctl.integral() == 0.0f);
    CHECK(!rig.Latched());
  }
  // The sign change (wheels held so that REV takes no part): cleared as v_ref passes 0, and the
  // new sign starts from there.
  {
    DriveRig rig;
    rig.wheel.blocked = true;
    rig.rc.throttle = 0.2f;
    rig.Run(400);
    CHECK(rig.ctl.integral() > 0.0f);
    rig.rc.throttle = -0.2f;
    CHECK(rig.RunUntil([](const DriveRig& r) { return r.out.v_ref == 0.0f; }, 1000));
    CHECK(rig.ctl.integral() == 0.0f);
    const DriveOut o = rig.Step();
    CHECK(o.v_ref < 0.0f);
    CHECK(rig.ctl.integral() <= 0.0f);
    CHECK(rig.ctl.integral() >= -rig.gains.ki_v * 0.2f * kDt);
    CHECK(!rig.Latched());
  }
  // The cap: a large error that nothing clamps (the wheel pushed slower than v_ref, ki 5).
  {
    DriveGains g = WithKp(DriveLoopGains().drive, 0.2f, 5.0f);
    g.effort_max = 1.0f;
    DriveRig rig(g);
    rig.wheel.forced_speed = 0.2f;
    rig.rc.throttle = 0.5f;
    for (int i = 0; i < 400; ++i) {
      rig.Step();
      CHECK(fabsf(rig.ctl.integral()) <= kDriveIntegralMax);
    }
    CHECK(Near(rig.ctl.integral(), kDriveIntegralMax, 1e-6f));
    CHECK(rig.out.effort < g.effort_max);  // not clamped: the integral cap held it
    CHECK(!rig.Latched());
  }
}

void test_first_move_cap_holds_until_2_ticks_toward_u() {
  // kp 1.0, ki 0, v_ref 0.1: unclamped u = FF 0.15 + P 0.1 = 0.25 with the wheel at rest, the
  // cap max(0.15 + 0.05, 0.15 + 0.05) = 0.20. The wheel is held and moved by hand a tick at a
  // time; the whole test stays under the 1 s of watch 1.
  const DriveGains g = WithKp(DriveLoopGains().drive, 1.0f, 0.0f);
  DriveRig rig(g);
  rig.wheel.blocked = true;
  rig.rc.throttle = 0.1f;
  for (int i = 0; i < 63; ++i) {  // ~300 ms
    const DriveOut o = rig.Step();
    CHECK(fabsf(o.effort) <= FirstMoveCap(g, o.v_ref) + 1e-6f);
  }
  CHECK(Near(rig.out.v_ref, 0.1f, 1e-5f));
  CHECK(Near(rig.out.effort, 0.20f, 1e-5f));  // capped

  // One tick toward u: still capped once the tick has left the window.
  rig.wheel.pos_m = 1.5f * kMetersPerTick;
  rig.Run(240);
  CHECK(rig.w.drive_ticks == 1);
  CHECK(Near(rig.out.effort, 0.20f, 1e-5f));

  // The second tick toward u lifts it: once that tick has left the window, u = 0.25.
  rig.wheel.pos_m = 2.5f * kMetersPerTick;
  rig.Run(240);
  CHECK(rig.w.drive_ticks == 2);
  CHECK(rig.w.speed_mps == 0.0f);
  CHECK(Near(rig.out.effort, 0.25f, 1e-5f));
  CHECK(!rig.Latched());
}

// ---- must latch --------------------------------------------------------------------------------

void test_dead_encoder_latches_no_response_after_1_s_also_at_small_v_ref() {
  // Both channels gone: the wheel turns, the count does not.
  for (const float throttle : {0.5f, 0.1f, 0.05f, -0.3f}) {
    DriveRig rig;
    rig.wheel.encoder_dead = true;
    rig.rc.throttle = throttle;
    uint64_t first_push_us = 0;  // the first tick that gave |u| >= u_noresp
    while (!rig.Latched() && rig.now_us < Ms(8000)) {
      const DriveOut o = rig.Step();
      if (first_push_us == 0 && fabsf(o.effort) >= kDriveNoRespEffort) first_push_us = rig.now_us;
      // The cap never lifts (no tick at all): effort never climbs to effort_max at a small v_ref.
      CHECK(fabsf(o.effort) <= FirstMoveCap(rig.gains, o.v_ref) + 1e-6f);
    }
    CHECK(rig.latched == DriveWatch::kNoResponse);
    CHECK(first_push_us != 0);
    // 1 s of it, timed from the next tick (the watch looks at the previous tick's u).
    CHECK(rig.latch_us - first_push_us >= Ms(kDriveNoRespMs));
    CHECK(rig.latch_us - first_push_us <= Ms(kDriveNoRespMs) + 2u * kTickUs);
    if (fabsf(throttle) < 0.2f) {
      CHECK(rig.max_abs_u <= kDriveNoRespEffort + kDriveFirstMoveDelta + 1e-6f);
    }
  }
}

void test_reversed_motor_latches_at_the_start_polarity_check() {
  for (const float throttle : {0.5f, -0.5f}) {
    DriveRig rig;
    rig.wheel.motor_reversed = true;
    rig.Run(300);  // CRP for longer than 200 ms: the start is checked
    CHECK(!rig.Latched());
    rig.rc.throttle = throttle;
    CHECK(rig.RunUntil(IsLatched, 2000));
    CHECK(rig.latched == DriveWatch::kSign);
    CHECK(abs(rig.w.drive_ticks) <= 3);  // the first 2 ticks (+1 in the same tick)
    CHECK(fabsf(rig.wheel.pos_m) < 0.08f);
  }
}

void test_reversed_encoder_latches_at_the_start_polarity_check() {
  for (const float throttle : {0.5f, -0.5f}) {
    DriveRig rig;
    rig.wheel.encoder_reversed = true;
    rig.Run(300);
    rig.rc.throttle = throttle;
    CHECK(rig.RunUntil(IsLatched, 2000));
    CHECK(rig.latched == DriveWatch::kSign);
    CHECK(abs(rig.w.drive_ticks) <= 3);
    CHECK(fabsf(rig.wheel.pos_m) < 0.08f);
  }
}

void test_reversed_motor_without_the_start_check_latches_by_the_opposite_count() {
  // The throttle up from the first loop tick (CRP shorter than 200 ms: no start check). The wrong
  // way never lifts the first-move cap, REV and DIR neither count nor clear the opposite count,
  // so the cycles add up past M (the v3 draft's positive feedback, 04 §7). A reversed encoder
  // goes the same way.
  for (const bool motor : {true, false}) {
    for (const float throttle : {0.5f, 1.0f, -0.5f}) {
      DriveRig rig;
      rig.wheel.motor_reversed = motor;
      rig.wheel.encoder_reversed = !motor;
      rig.rc.throttle = throttle;
      while (!rig.Latched() && rig.now_us < Ms(6000)) {
        const DriveOut o = rig.Step();
        CHECK(fabsf(o.effort) <= FirstMoveCap(rig.gains, o.v_ref) + 1e-6f);
      }
      CHECK(rig.latched == DriveWatch::kSign);
      CHECK(fabsf(rig.wheel.pos_m) < 0.3f);
      if (rig.latched != DriveWatch::kSign) {
        printf("    motor %d throttle %.1f: %s at %.3f s\n", motor, throttle,
               WatchName(rig.latched), static_cast<double>(rig.latch_us) * 1e-6);
      }
    }
  }
}

void test_reversed_encoder_with_the_throttle_released_latches() {
  // 04 §7 "모터 배선 반대 × 엔코더 부호 반대 × 스로틀 유지·놓음: 모두 래치". The push is short,
  // then the throttle goes back to the centre: the start check stays on while v_ref ramps down.
  for (const bool motor : {false, true}) {
    for (const uint32_t push_ms : {250u, 500u, 1000u}) {
      DriveRig rig;
      rig.wheel.encoder_reversed = !motor;
      rig.wheel.motor_reversed = motor;
      rig.Run(300);
      rig.rc.throttle = 0.5f;
      rig.RunUntil(IsLatched, push_ms);
      rig.rc.throttle = 0.0f;
      rig.RunUntil(IsLatched, 3000);
      CHECK(rig.latched == DriveWatch::kSign);
      CHECK(fabsf(rig.wheel.pos_m) < 0.1f);
    }
  }
  // Pushed within 200 ms of the loop start (no start check) and released before the count
  // reaches M: then nothing latches, but nothing runs away either. Released, v_ref goes to 0,
  // DIR blocks P against the (wrongly) measured direction, the wheel stops and CRP gives 0.
  for (const bool motor : {false, true}) {
    DriveRig rig;
    rig.wheel.encoder_reversed = !motor;
    rig.wheel.motor_reversed = motor;
    rig.rc.throttle = 0.5f;
    rig.Run(300);
    rig.rc.throttle = 0.0f;
    rig.Run(1500);
    if (!rig.Latched()) {
      CHECK(rig.w.stopped);
      CHECK(rig.wheel.v == 0.0f);
      CHECK(rig.out.effort == 0.0f);
    }
    CHECK(fabsf(rig.wheel.pos_m) < 0.1f);
  }
}

void test_not_stopping_within_t_stop_after_target_0_latches() {
  // 07-manual-drive.md §7.3 "does not decelerate when throttle returns to zero": the wheel keeps
  // turning at 0.3 m/s (downhill, a stuck driver) after the throttle is released.
  DriveRig rig;
  rig.rc.throttle = 0.4f;
  rig.Run(2000);
  rig.rc.throttle = 0.0f;
  rig.wheel.forced_speed = 0.3f;
  rig.Step();
  const uint64_t release_us = rig.now_us;
  CHECK(rig.RunUntil(IsLatched, kDriveStopTimeoutMs + 500));
  CHECK(rig.latched == DriveWatch::kSign);
  CHECK(rig.latch_us - release_us >= Ms(kDriveStopTimeoutMs));
  CHECK(rig.latch_us - release_us <= Ms(kDriveStopTimeoutMs) + kTickUs);
  // Until then nothing pushed: v_ref ramped down and DIR kept u from braking (or driving).
  CHECK(rig.prev.effort == 0.0f);
}

void test_stuck_channel_high_or_low_latches_also_at_small_v_ref() {
  // The other channel's edges count +1, -1, ...: net motion <= 1, the cap never lifts, so watch
  // 1 (or 3) latches whatever v_ref is.
  for (const Stuck stuck : {Stuck::kAHigh, Stuck::kALow, Stuck::kBHigh, Stuck::kBLow}) {
    for (const float throttle : {1.0f, 0.3f, 0.05f, -0.3f}) {
      DriveRig rig;
      rig.wheel.stuck = stuck;
      rig.rc.throttle = throttle;
      // watch 1's time plus the PI windup to u_noresp at the smallest v_ref (was a flat 6 s with
      // the 2 s watch 1)
      CHECK(rig.RunUntil(IsLatched, kDriveNoRespMs + 4000));
      CHECK(rig.latched == DriveWatch::kNoResponse || rig.latched == DriveWatch::kEncoder);
      CHECK(rig.max_abs_u <= rig.gains.effort_max + 1e-6f);
      CHECK(abs(rig.w.drive_ticks) <= 1);
    }
  }
  // Turning fast (pushed at 1.0 m/s), watch 3 sees the direction changes long before watch 1: a window of effort, then the latch.
  for (const Stuck stuck : {Stuck::kAHigh, Stuck::kBLow}) {
    DriveRig rig;
    rig.wheel.stuck = stuck;
    rig.wheel.forced_speed = 1.0f;
    rig.rc.throttle = 0.3f;
    CHECK(rig.RunUntil(IsLatched, 2000));
    CHECK(rig.latched == DriveWatch::kEncoder);
    CHECK(rig.latch_us < Ms(kDriveNoRespMs));
  }
}

void test_encoder_lost_at_0_4_and_1_0_m_per_s_holds_effort_and_latches_after_0_3_s() {
  // 04 §7 watch 4: after the previous window moved >= K_run ticks, the current one is stopped
  // while u still pushes that way: u held, 0.3 s, latch. Until the window has drained (~130 ms
  // at 0.4 m/s, ~180 ms at 1.0 m/s) the speed estimate falls, so u still grows by up to
  // kp_v x the lost speed (+ a little I): +0.04 at 0.4 m/s, +0.17 at 1.0 m/s with kp_v 0.2.
  // From the hold on it does not grow, and it never reaches effort_max (the 1 s of PI windup to
  // effort_max that watch 4 is there for, 04 §7).
  // DIFFERS FROM 04 §7 "PC 테스트에 넣을 것" ("effort가 오르지 않고 0.3 s 뒤 래치"): the code
  // follows 04's detection (net motion in the window), which cannot see the loss before the
  // window drains, so this test allows the rise above, bounded by kp_v x v + 0.03, instead of
  // none. Open for the team: change the 04 §7 test sentence to "no rise after the hold starts,
  // at most kp_v x v + 0.03 before it", or keep kp_v <= 0.1, or start the hold earlier from the
  // tick interval (a change to WheelSpeed and watch 4).
  for (const float v : {0.4f, 1.0f}) {
    DriveRig rig(FastGains());
    rig.rc.throttle = v;  // v_max_rc 1.0 m/s
    rig.Run(4000);
    CHECK(Near(rig.w.speed_mps, v, 0.1f));
    const float u_loss = fabsf(rig.out.effort);
    rig.wheel.encoder_dead = true;
    const uint64_t loss_us = rig.now_us;
    uint64_t hold_us = 0;
    float hold_u = 0.0f;
    float max_u = 0.0f;
    while (!rig.Latched() && rig.now_us < Ms(8000)) {
      const DriveOut o = rig.Step();
      max_u = std::max(max_u, fabsf(o.effort));
      if (hold_us == 0 && rig.ctl.run_hold()) {
        hold_us = rig.now_us;
        hold_u = fabsf(o.effort);
      }
      if (hold_us != 0 && !rig.Latched()) CHECK(fabsf(o.effort) <= hold_u + 1e-6f);
    }
    CHECK(rig.latched == DriveWatch::kRunDrop);
    CHECK(hold_us != 0);
    CHECK(rig.latch_us - hold_us >= Ms(kDriveRunDropMs));
    CHECK(rig.latch_us - hold_us <= Ms(kDriveRunDropMs) + kTickUs);
    CHECK(max_u <= u_loss + rig.gains.kp_v * v + 0.03f);
    CHECK(max_u < rig.gains.effort_max);
    if (v <= 0.4f) CHECK(max_u <= u_loss + 0.10f);
    CHECK(rig.latch_us - loss_us <= Ms(kDriveRunDropMs + 200u));  // + the window drain
  }
  // A wall (the wheel held at once) is the same shape: held, then latched.
  DriveRig wall(FastGains());
  wall.rc.throttle = 0.4f;
  wall.Run(4000);
  wall.wheel.blocked = true;
  CHECK(wall.RunUntil(IsLatched, 2000));
  CHECK(wall.latched == DriveWatch::kRunDrop);
}

// ---- must not latch ----------------------------------------------------------------------------

void test_flickering_channel_while_stopped_does_not_latch() {
  // At rest on a magnet boundary, one channel flickers every tick: +1, -1, ... (04 §7 watch 3:
  // the effort condition keeps it quiet).
  DriveRig rig;
  rig.Run(300);
  for (int i = 0; i < 1000; ++i) {
    rig.wheel.pos_m = (i % 2 == 0 ? 1.001f : 0.999f) * kMetersPerTick;
    const DriveOut o = rig.Step();
    CHECK(o.effort == 0.0f);
    CHECK(rig.w.stopped);
  }
  CHECK(rig.w.dir_changes > mitt::config::kDriveDirChanges);
  CHECK(!rig.Latched());
}

void test_full_speed_reversal_and_hard_stop_do_not_latch() {
  for (const DriveGains& g : {DriveLoopGains().drive, FastGains()}) {
    DriveRig rig(g);
    rig.Run(300);
    for (const float throttle : {1.0f, -1.0f, 1.0f, 0.0f, -1.0f, 0.0f}) {
      rig.rc.throttle = throttle;
      rig.Run(4000);
      CHECK(!rig.Latched());
    }
    // An E-stop at full speed: the wheel coasts to a stop, the loop starts again from zero.
    rig.rc.throttle = 1.0f;
    rig.Run(4000);
    rig.state = SupervisorState::kEstopNeutral;
    rig.Run(1500);
    rig.state = SupervisorState::kManualRc;
    rig.rc.throttle = 0.0f;
    rig.Run(500);
    rig.rc.throttle = -1.0f;
    rig.Run(3000);
    CHECK(rig.w.speed_mps < -0.3f);
    CHECK(!rig.Latched());
    if (rig.Latched()) {
      printf("    effort_max %.2f: %s at %.3f s\n", static_cast<double>(g.effort_max),
             WatchName(rig.latched), static_cast<double>(rig.latch_us) * 1e-6);
    }
  }
}

void test_fast_forward_back_repeats_do_not_latch() {
  // The stick flicked forward and back (N = 1 included, 04 §7).
  for (const DriveGains& g : {DriveLoopGains().drive, FastGains()}) {
    for (const uint32_t half_ms : {50u, 150u, 300u, 600u, 1200u}) {
      DriveRig rig(g);
      rig.Run(300);
      for (int i = 0; i < 12000 / static_cast<int>(half_ms) / 2; ++i) {
        rig.rc.throttle = 1.0f;
        rig.Run(half_ms);
        rig.rc.throttle = -1.0f;
        rig.Run(half_ms);
      }
      rig.rc.throttle = 0.0f;
      rig.Run(3000);
      CHECK(!rig.Latched());
      CHECK(rig.out.effort == 0.0f);
      if (rig.Latched()) {
        printf("    effort_max %.2f, %u ms: %s at %.3f s\n", static_cast<double>(g.effort_max),
               half_ms, WatchName(rig.latched), static_cast<double>(rig.latch_us) * 1e-6);
      }
    }
  }
}

void test_releasing_the_throttle_stops_without_a_latch() {
  for (const float throttle : {0.3f, 0.5f, 1.0f, -0.5f, -1.0f}) {
    DriveRig rig;
    rig.Run(300);  // the start is checked, and passes
    rig.rc.throttle = throttle;
    rig.Run(3000);
    CHECK(fabsf(rig.w.speed_mps) > 0.2f);
    rig.rc.throttle = 0.0f;
    const uint64_t release_us = rig.now_us;
    CHECK(rig.RunUntil([](const DriveRig& r) { return r.out.v_ref == 0.0f && r.w.stopped; },
                       kDriveStopTimeoutMs));
    CHECK(rig.now_us - release_us < Ms(kDriveStopTimeoutMs));
    rig.Run(200);
    for (int i = 0; i < 200; ++i) CHECK(rig.Step().effort == 0.0f);
    CHECK(!rig.Latched());
  }
  // A reversed encoder fixed by kDriveTicksSign -1 (04 §7 "방향 규약") is a normal wheel.
  DriveRig fixed(DriveLoopGains().drive, -1);
  fixed.wheel.encoder_reversed = true;
  fixed.Run(300);
  fixed.rc.throttle = 0.5f;
  fixed.Run(3000);
  CHECK(fixed.w.speed_mps > 0.2f);
  CHECK(fixed.wheel.pos_m > 0.5f);
  fixed.rc.throttle = 0.0f;
  fixed.Run(3000);
  CHECK(fixed.w.stopped);
  CHECK(!fixed.Latched());
}

void test_watch_event_tick_has_zero_effort() {
  // Whatever the watch, the tick that reports it gives exactly 0 (04 §3: ESTOP from the next).
  for (int c = 0; c < 4; ++c) {
    DriveRig rig(FastGains());
    DriveWatch expected = DriveWatch::kNone;
    switch (c) {
      case 0:  // (1) a dead encoder
        rig.wheel.encoder_dead = true;
        rig.rc.throttle = 0.5f;
        expected = DriveWatch::kNoResponse;
        break;
      case 1:  // (2) a reversed motor, the start check
        rig.wheel.motor_reversed = true;
        rig.Run(300);
        rig.rc.throttle = 0.5f;
        expected = DriveWatch::kSign;
        break;
      case 2:  // (3) a stuck channel at speed
        rig.wheel.stuck = Stuck::kALow;
        rig.wheel.forced_speed = 1.0f;
        rig.rc.throttle = 0.3f;
        expected = DriveWatch::kEncoder;
        break;
      default:  // (4) the encoder lost at speed
        rig.rc.throttle = 0.6f;
        rig.Run(3000);
        rig.wheel.encoder_dead = true;
        expected = DriveWatch::kRunDrop;
        break;
    }
    CHECK(rig.RunUntil(IsLatched, 5000));
    CHECK(rig.latched == expected);
    CHECK(rig.event_effort == 0.0f);
    CHECK(rig.effort_before_event != 0.0f);
    CHECK(rig.events == 1);  // reported once; the rig's ESTOP stops the loop
    rig.Run(100);
    CHECK(rig.events == 1);
    CHECK(rig.out.effort == 0.0f);
  }
}

}  // namespace

int main() {
  RUN_TEST(test_effort_is_exactly_0_in_every_estop_state_and_arming);
  RUN_TEST(test_disabled_with_effort_max_0);
  RUN_TEST(test_manual_rc_target_is_throttle_times_1_m_per_s_capped_1_0_and_0_5);
  RUN_TEST(test_autonomous_target_is_the_command_speed_capped);
  RUN_TEST(test_autonomous_tiny_speed_is_0_and_crp_holds);
  RUN_TEST(test_v_ref_ramps_at_a_max_and_restarts_from_0_on_a_sign_change);
  RUN_TEST(test_reverse_command_while_rolling_holds_v_ref_at_0_and_u_has_no_step);
  RUN_TEST(test_dir_blocks_effort_against_the_rolling_direction);
  RUN_TEST(test_crp_gives_exactly_0_with_target_0_and_stopped);
  RUN_TEST(test_integral_resets_at_v_ref_0_and_on_sign_change_and_freezes_when_clamped);
  RUN_TEST(test_first_move_cap_holds_until_2_ticks_toward_u);
  RUN_TEST(test_dead_encoder_latches_no_response_after_1_s_also_at_small_v_ref);
  RUN_TEST(test_reversed_motor_latches_at_the_start_polarity_check);
  RUN_TEST(test_reversed_encoder_latches_at_the_start_polarity_check);
  RUN_TEST(test_reversed_motor_without_the_start_check_latches_by_the_opposite_count);
  RUN_TEST(test_reversed_encoder_with_the_throttle_released_latches);
  RUN_TEST(test_not_stopping_within_t_stop_after_target_0_latches);
  RUN_TEST(test_stuck_channel_high_or_low_latches_also_at_small_v_ref);
  RUN_TEST(test_encoder_lost_at_0_4_and_1_0_m_per_s_holds_effort_and_latches_after_0_3_s);
  RUN_TEST(test_flickering_channel_while_stopped_does_not_latch);
  RUN_TEST(test_full_speed_reversal_and_hard_stop_do_not_latch);
  RUN_TEST(test_fast_forward_back_repeats_do_not_latch);
  RUN_TEST(test_releasing_the_throttle_stops_without_a_latch);
  RUN_TEST(test_watch_event_tick_has_zero_effort);
  return TestSummary("test_drive");
}
