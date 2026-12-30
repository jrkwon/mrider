// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/control/drive_control.h"

#include <math.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/control/filters.h"
#include "core/control/gains.h"
#include "core/input/command_freshness.h"
#include "core/input/rc_input.h"
#include "core/input/wheel_speed.h"
#include "core/types.h"

namespace mitt::core {
namespace {

// The real dt (04 §3.1), already clamped to 4-50 ms by TickClock; clamped again here only so that
// a caller passing 0 cannot stall the ramp or the integral.
float DtSeconds(uint32_t dt_us) {
  if (dt_us < config::kDtMinUs) dt_us = config::kDtMinUs;
  if (dt_us > config::kDtMaxUs) dt_us = config::kDtMaxUs;
  return static_cast<float>(dt_us) * 1e-6f;
}

constexpr uint64_t Us(uint32_t ms) { return uint64_t{ms} * 1000u; }

// Two's-complement difference of two counts, right across the int32 wrap (as WheelSpeed).
int32_t TicksBetween(int32_t from, int32_t to) {
  return static_cast<int32_t>(static_cast<uint32_t>(to) - static_cast<uint32_t>(from));
}

int64_t Abs64(int32_t x) { return x < 0 ? -int64_t{x} : int64_t{x}; }

}  // namespace

bool DriveControl::Enabled(const DriveGains& g) {
  return isfinite(g.kff) && isfinite(g.u_static) && isfinite(g.kp_v) && isfinite(g.ki_v) &&
         isfinite(g.effort_max) && g.kff >= 0.0f && g.u_static >= 0.0f && g.kp_v >= 0.0f &&
         g.ki_v >= 0.0f && g.effort_max > 0.0f && g.effort_max <= 1.0f;
}

DriveOut DriveControl::Update(SupervisorState state, const WheelOut& wheel, const RcOut& rc,
                              const CommandOut& cmd, uint32_t dt_us, uint64_t now_us) {
  // The ticks since the previous tick (watch 2), followed in every state so that the first loop
  // tick after an arm sees only its own motion.
  const int32_t delta = have_ticks_ ? TicksBetween(last_ticks_, wheel.drive_ticks) : 0;
  last_ticks_ = wheel.drive_ticks;
  have_ticks_ = true;

  const bool loop_state =
      state == SupervisorState::kManualRc || state == SupervisorState::kAutonomous;
  if (!enabled_ || !loop_state) {
    // Every ESTOP sub-state and ARMING: exactly 0 at once, no ramp down (04 §5.2, §7).
    ResetControlState();
    return DriveOut{};
  }

  LoopState& s = s_;
  const float dt = DtSeconds(dt_us);
  const float effort_max = gains_.effort_max;

  // 1. Target, capped (constants, never parameters: 04 §7).
  float target =
      state == SupervisorState::kManualRc ? rc.throttle * config::kDriveVmaxRc : cmd.speed_mps;
  if (!isfinite(target)) target = 0.0f;  // the mailbox holds finite values only (04 §4.4)
  // A command too small to mean "drive" is 0, or FF's u_static would creep the car past CRP
  // (config::kDriveCmdDeadbandMps). The stick has its own deadband in RcInput (04 §4.2).
  if (state == SupervisorState::kAutonomous && fabsf(target) < config::kDriveCmdDeadbandMps) {
    target = 0.0f;
  }
  target = Clamp(target, -config::kDriveVmaxRev, config::kDriveVmaxFwd);

  // 2. Still rolling, and which way (N ticks in the window).
  const bool rolling = Abs64(wheel.net_ticks) > config::kDriveRollingTicks;
  const float roll_dir = rolling ? (wheel.net_ticks > 0 ? 1.0f : -1.0f) : 0.0f;

  // 3. REV, then the ramp.
  if (rolling && SignOf(target) == -roll_dir) {
    s.v_ref = 0.0f;  // held at 0 until the wheel stops; then from 0 at a_max
  } else {
    const float step = config::kDriveAccelMax * dt;
    if (s.v_ref != 0.0f && SignOf(target) != SignOf(s.v_ref)) {
      s.v_ref = MoveToward(s.v_ref, 0.0f, step);  // to 0 first, never through it in one tick
    } else {
      s.v_ref = MoveToward(s.v_ref, target, step);
    }
  }

  // 4. Integral reset at v_ref 0 and on a sign change.
  if (s.v_ref == 0.0f || SignOf(s.v_ref) != SignOf(s.v_ref_prev)) s.integral = 0.0f;

  // 5. First-move cap: on until 2 ticks of net motion toward u (= toward v_ref).
  if (s.v_ref_prev == 0.0f && s.v_ref != 0.0f) {
    s.first_move = true;
    s.fm_origin = wheel.drive_ticks;
    s.fm_dir = SignOf(s.v_ref);
  }
  if (s.v_ref == 0.0f) {
    s.first_move = false;
  } else if (s.first_move &&
             static_cast<float>(TicksBetween(s.fm_origin, wheel.drive_ticks)) * s.fm_dir >=
                 static_cast<float>(config::kDriveFirstMoveTicks)) {
    s.first_move = false;  // motion the wrong way never lifts it
  }

  // 6. Feed-forward + PI, the clamp, the first-move cap.
  const float e = s.v_ref - wheel.speed_mps;
  const float ff = gains_.kff * s.v_ref + SignOf(s.v_ref) * gains_.u_static;
  float u = ff + gains_.kp_v * e + s.integral;
  bool clamped = false;
  if (fabsf(u) > effort_max) {
    u = SignOf(u) * effort_max;
    clamped = true;
  }
  if (s.first_move) {
    const float a = fabsf(ff) + config::kDriveFirstMoveMargin;
    const float b = config::kDriveNoRespEffort + config::kDriveFirstMoveDelta;
    const float cap = a > b ? a : b;
    if (fabsf(u) > cap) {
      u = SignOf(u) * cap;
      clamped = true;
    }
  }

  // 7. DIR: never against the rolling wheel.
  bool dir_blocked = false;
  if (rolling && SignOf(u) == -roll_dir) {
    u = 0.0f;
    dir_blocked = true;
  }

  // 8. CRP: v_ref 0 and stopped -> exactly 0, the watches start over.
  const bool crp = s.v_ref == 0.0f && wheel.stopped;
  if (crp) {
    u = 0.0f;
    s.noresp_timing = false;
    s.held_timing = false;
    s.run_hold = false;
    s.stop_timing = false;
    s.opposite = 0;
    s.sp_check = false;
    if (!s.crp_timing) {
      s.crp_timing = true;
      s.crp_since_us = now_us;
    }
  } else if (s.crp_prev) {
    // The start after CRP: check its polarity if CRP lasted long enough that the wheel was at
    // rest, not just passing through 0 (04 §7 watch 2).
    if (s.crp_timing && now_us - s.crp_since_us >= Us(config::kDriveStartPolarityMs) &&
        s.v_ref != 0.0f) {
      s.sp_check = true;
      s.sp_origin = wheel.drive_ticks;
      s.sp_dir = SignOf(s.v_ref);
    }
    s.crp_timing = false;
  }

  // 9. The watches, on the effort given in the previous tick.
  DriveWatch event = DriveWatch::kNone;
  bool held = false;
  if (!crp) {
    const float u_prev = s.u_prev;
    const float a_prev = fabsf(u_prev);
    // "Pushing": an effort at least u_static. DIR's 0 is not one (neither counted nor cleared).
    const bool pushing = a_prev > 0.0f && a_prev >= gains_.u_static;
    bool w1 = false;
    bool w2 = false;
    bool w3 = false;
    bool w4 = false;

    // (1) No response: effort >= u_noresp, no motion, 1 s.
    if (a_prev >= config::kDriveNoRespEffort && wheel.stopped) {
      if (!s.noresp_timing) {
        s.noresp_timing = true;
        s.noresp_since_us = now_us;
      }
      w1 = now_us - s.noresp_since_us >= Us(config::kDriveNoRespMs);
    } else {
      s.noresp_timing = false;
    }

    // (2a) Ticks against u.
    if (pushing && delta != 0) {
      if ((delta > 0 ? 1.0f : -1.0f) == -SignOf(u_prev)) {
        const int64_t n = s.opposite + Abs64(delta);  // saturates just past M: no overflow
        s.opposite =
            static_cast<int32_t>(n > config::kDriveSignTicks + 1 ? config::kDriveSignTicks + 1 : n);
      } else {
        s.opposite = 0;
      }
    }
    if (s.opposite > config::kDriveSignTicks) w2 = true;
    // (2b) Start polarity: the first 2 ticks of a start after CRP. The motion is judged before
    // v_ref = 0 ends the check: 2 ticks the wrong way are also net > N, so REV zeroes v_ref in
    // the very tick that shows them.
    if (s.sp_check) {
      const float moved = static_cast<float>(TicksBetween(s.sp_origin, wheel.drive_ticks)) *
                          s.sp_dir;  // + = toward the start's direction
      if (moved <= -static_cast<float>(config::kDriveFirstMoveTicks)) {
        w2 = true;
      } else if (moved >= static_cast<float>(config::kDriveFirstMoveTicks) || s.v_ref == 0.0f) {
        s.sp_check = false;
      }
    }
    // (2c) Not stopped within T_stop of the target going to 0.
    if (wheel.stopped || target != 0.0f) {
      s.stop_timing = false;
    } else if (s.target_prev != 0.0f && !s.stop_timing) {
      s.stop_timing = true;
      s.stop_since_us = now_us;
    }
    if (s.stop_timing && now_us - s.stop_since_us >= Us(config::kDriveStopTimeoutMs)) w2 = true;

    // (3) A stuck channel: effort held for a window, direction changes, no net motion.
    if (pushing) {
      if (!s.held_timing) {
        s.held_timing = true;
        s.held_since_us = now_us;
      }
    } else {
      s.held_timing = false;
    }
    if (s.held_timing && now_us - s.held_since_us >= Us(config::kDriveWindowMs) &&
        wheel.dir_changes > config::kDriveDirChanges && wheel.stopped) {
      w3 = true;
    }

    // (4) Running, then suddenly no motion while u still pushes that way: hold u, 0.3 s.
    const float prev_dir =
        wheel.prev_net_ticks > 0 ? 1.0f : (wheel.prev_net_ticks < 0 ? -1.0f : 0.0f);
    if (!s.run_hold) {
      if (Abs64(wheel.prev_net_ticks) >= config::kDriveRunTicks && wheel.stopped && pushing &&
          SignOf(u_prev) == prev_dir) {
        s.run_hold = true;
        s.run_hold_u = a_prev;
        s.run_hold_dir = prev_dir;
        s.run_hold_since_us = now_us;
      }
    } else if (!wheel.stopped || !pushing || SignOf(u_prev) != s.run_hold_dir) {
      s.run_hold = false;  // it moves again, or the effort dropped or turned
    }
    if (s.run_hold) {
      held = true;  // the integral stays frozen for the whole hold (04 §7 "적분을 멈춘다")
      if (SignOf(u) == s.run_hold_dir && fabsf(u) > s.run_hold_u) {
        u = s.run_hold_dir * s.run_hold_u;  // no more than at the moment it stopped
      }
      if (now_us - s.run_hold_since_us >= Us(config::kDriveRunDropMs)) w4 = true;
    }

    if (w1) {
      event = DriveWatch::kNoResponse;
    } else if (w2) {
      event = DriveWatch::kSign;
    } else if (w3) {
      event = DriveWatch::kEncoder;
    } else if (w4) {
      event = DriveWatch::kRunDrop;
    }
    if (event != DriveWatch::kNone) u = 0.0f;  // this tick; ESTOP from the next (04 §3)
  }

  // 10. The integral, used from the next tick: only when nothing above overrode u.
  if (gains_.ki_v <= 0.0f) {
    s.integral = 0.0f;
  } else if (!clamped && !dir_blocked && !crp && !held && event == DriveWatch::kNone &&
             s.v_ref != 0.0f) {
    s.integral = Clamp(s.integral + gains_.ki_v * e * dt, -config::kDriveIntegralMax,
                       config::kDriveIntegralMax);
  }

  // 11.
  s.target_prev = target;
  s.v_ref_prev = s.v_ref;
  s.u_prev = u;
  s.crp_prev = crp;
  DriveOut out;
  out.effort = u;
  out.v_ref = s.v_ref;
  out.loop_on = true;
  out.report.watch = event;
  return out;
}

}  // namespace mitt::core
