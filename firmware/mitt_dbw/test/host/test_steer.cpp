// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// SteerControl and the gains (04 §6, 06 §7 test_steer): on a simulated steering motor
// (sim/steer_motor.h, the closedloop Plant) or with the angle set by hand.
//   - the loop runs only in MANUAL_RC, AUTONOMOUS and CENTERING, with angle_ok, a calibration and
//     Enabled() gains; elsewhere effort 0 and setpoint = angle
//   - targets: stick right = target - scaled to the smaller target limit (K1), the contract clamp,
//     the target limits, CENTERING 0, the 1 rad/s rate limit
//   - the deadband with hysteresis, D on the measured rate, the integral clamp and freeze, the
//     10 deg step of dbw.md §12
//   - the friction feed-forward sign(e) x u_static: outside the deadband only, its limits in
//     Enabled(), and a small step that P alone stalls short of on a high-friction motor
//   - FAULT_AT_LIMIT (a) and (b), LIM, the stall rule with elastic return, its release events
//   - runaway (1) with reversed wiring, hand pushes, a sign change of u; runaway (2) after 300 ms
//   - the CENTERING reports; the default gains under the ceilings
// Geometry: Vehicle2Like() zeroed at kC0, theta_L = +15.557 deg, theta_R = -20.479 deg (target
// limits +14.057 / -18.979, LIM +14.557 / -19.479, runaway lines +15.057 / -19.979).
//   ./test/host/run_host_tests.sh

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include <limits>

#include "check.h"
#include "config/mitt_config.h"
#include "core/calibration/steer_geometry.h"
#include "core/control/gains.h"
#include "core/control/steer_control.h"
#include "core/dbw_logic.h"
#include "core/input/angle_check.h"
#include "core/input/rc_input.h"
#include "core/types.h"
#include "sim/gains_fixture.h"
#include "sim/steer_motor.h"
#include "sim/vehicle_fixture.h"

namespace {

using mitt::config::kTickUs;
using mitt::core::AngleOut;
using mitt::core::ComputeSteerGeometry;
using mitt::core::DefaultGains;
using mitt::core::kRadPerDeg;
using mitt::core::RcOut;
using mitt::core::SteerControl;
using mitt::core::SteerGains;
using mitt::core::SteerGeometry;
using mitt::core::SteerOut;
using mitt::core::SupervisorState;
using mitt::core::VehicleParams;
using mitt::test::BenchSteerGains;
using mitt::test::kC0;
using mitt::test::SteerLoopGains;
using mitt::test::SteerMotor;
using mitt::test::Vehicle2Like;

constexpr float kDeg = kRadPerDeg;

bool Near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

SteerGains Gains(float kp, float ki, float kd, float effort_max) {
  SteerGains g;
  g.kp = kp;
  g.ki = ki;
  g.kd = kd;
  g.effort_max = effort_max;
  return g;
}

// A SteerControl driven tick by tick. The angle is the motor's; with motor_on false the motor does
// not move except by Set()/Nudge() (an angle set by hand).
struct SteerRig {
  explicit SteerRig(const SteerGains& g = SteerLoopGains().steer, bool sensor_used = true,
                    const VehicleParams& v = Vehicle2Like())
      : ctl(g, sensor_used), geometry(ComputeSteerGeometry(v, kC0)) {
    motor.left_end_deg = geometry.theta_left_deg;
    motor.right_end_deg = geometry.theta_right_deg;
    rc.ok = true;
    rc.lost = false;
  }

  SteerOut Step(uint32_t dt_us = kTickUs) {
    now_us += dt_us;
    AngleOut a;
    a.ok = angle_ok;
    a.angle_rad = motor.deg * kDeg;
    mitt::core::CommandOut cmd;
    cmd.fresh = true;
    cmd.stale = false;
    cmd.steering_angle_rad = command_deg * kDeg;
    out = ctl.Update(state, a, rc, cmd, geometry, dt_us, now_us);
    if (motor_on) motor.Step(out.effort, static_cast<float>(dt_us) * 1e-6f);
    return out;
  }
  SteerOut Run(uint32_t ms) {
    const uint64_t end = now_us + uint64_t{ms} * 1000u;
    while (now_us < end) Step();
    return out;
  }
  template <typename Pred>
  bool RunUntil(Pred done, uint32_t max_ms) {
    const uint64_t end = now_us + uint64_t{max_ms} * 1000u;
    while (now_us < end) {
      Step();
      if (done(*this)) return true;
    }
    return false;
  }
  // The stick position (CH1, -1..+1) that asks for `deg` in MANUAL_RC: target = -CH1 x K1.
  void StickFor(float deg) { rc.steer = -deg / geometry.stick_scale_deg; }
  float setpoint_deg() const { return out.setpoint_rad / kDeg; }

  SteerControl ctl;
  SteerGeometry geometry;
  SteerMotor motor;
  bool motor_on = true;
  SupervisorState state = SupervisorState::kManualRc;
  RcOut rc;
  float command_deg = 0.0f;  // AUTONOMOUS target
  bool angle_ok = true;
  uint64_t now_us = 0;
  SteerOut out;
};

bool Stalled(const SteerRig& r) { return r.out.report.stall; }
bool Runaway(const SteerRig& r) { return r.out.report.runaway; }

// ---- when the loop runs ------------------------------------------------------------------------

void test_loop_is_off_in_neutral_and_arming_with_setpoint_at_the_angle() {
  SteerRig rig;
  rig.motor_on = false;
  rig.motor.Set(5.0f);
  rig.rc.steer = 1.0f;  // a stick far off centre: no effect while off
  for (const SupervisorState s : {SupervisorState::kEstopNeutral, SupervisorState::kArming}) {
    rig.state = s;
    for (int i = 0; i < 20; ++i) {
      const SteerOut o = rig.Step();
      CHECK(o.effort == 0.0f);
      CHECK(!o.loop_on);
      CHECK(o.setpoint_rad == 5.0f * kDeg);
      CHECK(!o.report.at_limit && !o.report.stall && !o.report.runaway);
    }
  }
  rig.state = SupervisorState::kManualRc;  // a bad angle or no calibration: off too
  rig.angle_ok = false;
  CHECK(!rig.Step().loop_on);
  CHECK(rig.out.effort == 0.0f);
  rig.angle_ok = true;
  rig.geometry.valid = false;
  CHECK(!rig.Step().loop_on);
  rig.geometry = ComputeSteerGeometry(Vehicle2Like(), kC0);
  CHECK(rig.Step().loop_on);
  // The loop starts at the angle (04 §5.1), one rate-limited step toward the stick's target.
  CHECK(Near(rig.out.setpoint_rad, 5.0f * kDeg - kTickUs * 1e-6f, 1e-6f));
  rig.Run(100);
  CHECK(rig.out.effort < 0.0f);  // stick right: toward the right
}

void test_disabled_without_the_sensor_or_with_effort_max_0() {
  CHECK(SteerControl::Enabled(SteerLoopGains().steer, true));
  CHECK(!SteerControl::Enabled(SteerLoopGains().steer, false));  // kSteerSensorUsed false
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  CHECK(!SteerControl::Enabled(Gains(3.0f, 0.0f, 0.05f, 0.0f), true));  // ceiling 0
  CHECK(!SteerControl::Enabled(Gains(3.0f, 0.0f, 0.05f, 1.5f), true));
  CHECK(!SteerControl::Enabled(Gains(-1.0f, 0.0f, 0.0f, 0.3f), true));
  CHECK(!SteerControl::Enabled(Gains(1.0f, 0.0f, -0.1f, 0.3f), true));
  CHECK(!SteerControl::Enabled(Gains(1.0f, nan, 0.0f, 0.3f), true));
  CHECK(!SteerControl::Enabled(Gains(1.0f, 0.0f, inf, 0.3f), true));
  CHECK(!SteerControl::Enabled(Gains(1.0f, 0.0f, 0.0f, nan), true));
  CHECK(SteerControl::Enabled(Gains(0.0f, 0.0f, 0.0f, 1.0f), true));
  CHECK(!SteerControl::Enabled(mitt::test::NoLoopGains().steer, true));

  SteerRig no_sensor(SteerLoopGains().steer, /*sensor_used=*/false);
  SteerRig no_effort(Gains(3.0f, 0.0f, 0.05f, 0.0f));
  for (SteerRig* rig : {&no_sensor, &no_effort}) {
    CHECK(!rig->ctl.enabled());
    rig->motor.Set(3.0f);
    rig->rc.steer = 1.0f;
    for (int i = 0; i < 100; ++i) {
      const SteerOut o = rig->Step();
      CHECK(o.effort == 0.0f);
      CHECK(!o.loop_on);
      CHECK(o.setpoint_rad == rig->motor.deg * kDeg);
    }
    rig->state = SupervisorState::kEstopCentering;
    CHECK(rig->Step().effort == 0.0f);
  }
}

// ---- targets -----------------------------------------------------------------------------------

void test_manual_rc_stick_right_is_a_negative_target_scaled_to_the_smaller_limit() {
  SteerRig rig;
  const float k1 = rig.geometry.stick_scale_deg;
  CHECK(Near(k1, rig.geometry.target_left_deg, 1e-5f));  // the left limit is the smaller one
  CHECK(Near(k1, 14.0566f, 1e-3f));
  rig.rc.steer = 1.0f;  // CH1 2000 us: full right
  rig.Run(1000);
  CHECK(Near(rig.setpoint_deg(), -k1, 1e-3f));  // not -18.98: symmetric
  CHECK(Near(rig.motor.deg, -k1, 1.0f));
  rig.rc.steer = -1.0f;  // full left
  rig.Run(1000);
  CHECK(Near(rig.setpoint_deg(), k1, 1e-3f));
  rig.rc.steer = 0.5f;  // half right
  rig.Run(1000);
  CHECK(Near(rig.setpoint_deg(), -0.5f * k1, 1e-3f));
  CHECK(Near(rig.motor.deg, -0.5f * k1, 1.0f));
}

void test_autonomous_target_is_clamped_to_the_contract_then_the_target_limits() {
  VehicleParams wide = Vehicle2Like();  // ends at +-35.2 deg: only the contract clamps
  wide.raw_left = kC0 + 400;
  wide.raw_right = kC0 - 400;
  SteerRig w(SteerLoopGains().steer, true, wide);
  w.motor_on = false;
  w.state = SupervisorState::kAutonomous;
  w.command_deg = 40.0f;
  w.Run(1000);
  CHECK(Near(w.out.setpoint_rad, mitt::config::kSteerContractRad, 1e-5f));
  w.command_deg = -40.0f;
  w.Run(1500);
  CHECK(Near(w.out.setpoint_rad, -mitt::config::kSteerContractRad, 1e-5f));

  SteerRig rig;  // vehicle 2: the target limits are inside the contract
  rig.motor_on = false;
  rig.state = SupervisorState::kAutonomous;
  rig.command_deg = 40.0f;
  rig.Run(1000);
  CHECK(Near(rig.setpoint_deg(), rig.geometry.target_left_deg, 1e-3f));
  rig.command_deg = -40.0f;
  rig.Run(1000);
  CHECK(Near(rig.setpoint_deg(), rig.geometry.target_right_deg, 1e-3f));
  rig.command_deg = -10.0f;
  rig.Run(1000);
  CHECK(Near(rig.setpoint_deg(), -10.0f, 1e-3f));
}

void test_centering_target_is_zero() {
  SteerRig rig;
  rig.state = SupervisorState::kEstopCentering;
  rig.rc.steer = 1.0f;     // the stick does not count in CENTERING
  rig.command_deg = 8.0f;  // nor does a command
  rig.motor.Set(10.0f);
  rig.Run(1000);
  CHECK(rig.out.setpoint_rad == 0.0f);
  CHECK(fabsf(rig.motor.deg) <= 1.0f);
}

void test_target_rate_is_limited_to_1_rad_per_s() {
  SteerRig rig;
  rig.motor_on = false;
  rig.state = SupervisorState::kAutonomous;
  rig.command_deg = 10.0f;
  const float step = mitt::config::kSteerRateRadPerS * kTickUs * 1e-6f;  // 0.0048 rad
  float prev = 0.0f;
  int ticks = 0;
  while (rig.Step().setpoint_rad < 10.0f * kDeg - 1e-6f && ticks < 100) {
    CHECK(rig.out.setpoint_rad - prev <= step + 1e-6f);
    prev = rig.out.setpoint_rad;
    ++ticks;
  }
  CHECK(Near(rig.out.setpoint_rad, 10.0f * kDeg, 1e-6f));
  CHECK(ticks == 36);      // 10 deg = 0.1745 rad: 36.4 steps of 0.0048 rad (175 ms, 04 §6)
  rig.command_deg = 0.0f;  // the real dt: a 10 ms tick steps 0.01 rad
  rig.Step(10000);
  CHECK(Near(rig.out.setpoint_rad, 10.0f * kDeg - 0.01f, 1e-6f));
}

// ---- the PID -----------------------------------------------------------------------------------

void test_deadband_gives_zero_effort_and_resumes_above_0_75_deg() {
  SteerRig rig(Gains(3.0f, 0.0f, 0.0f, 0.35f));  // P only: u = kp e outside the deadband
  rig.motor_on = false;
  rig.rc.steer = 0.0f;  // target 0
  CHECK(rig.Step().effort == 0.0f);
  struct Row {
    float theta_deg;
    bool effort;
  };
  // |e| = |theta|: 0.6 and 0.7 stay in, 0.8 leaves, 0.6 stays out, 0.5 enters again.
  const Row rows[] = {{-0.6f, false}, {-0.7f, false}, {-0.8f, true},
                      {-0.6f, true},  {-0.51f, true}, {-0.5f, false}};
  for (const Row& r : rows) {
    rig.motor.Set(r.theta_deg);
    const SteerOut o = rig.Step();
    CHECK((o.effort != 0.0f) == r.effort);
    if (r.effort) CHECK(Near(o.effort, 3.0f * (-r.theta_deg) * kDeg, 1e-5f));
  }
}

void test_d_term_uses_the_measured_rate_not_the_setpoint() {
  // kp 0: u is the D term alone. A setpoint step gives no kick ...
  SteerRig step(Gains(0.0f, 0.0f, 0.5f, 1.0f));
  step.motor_on = false;
  step.state = SupervisorState::kAutonomous;
  step.command_deg = 10.0f;
  for (int i = 0; i < 100; ++i) CHECK(step.Step().effort == 0.0f);
  CHECK(Near(step.setpoint_deg(), 10.0f, 1e-3f));
  // ... and a moving wheel does: u = -kd x the measured rate (10 deg/s) after the 20 Hz filter.
  SteerRig move(Gains(0.0f, 0.0f, 0.5f, 1.0f));
  move.motor_on = false;
  move.rc.steer = 0.0f;
  move.Step();
  for (int i = 0; i < 42; ++i) {  // 200 ms at 10 deg/s: 2 deg, out of the deadband
    move.motor.Set(move.motor.deg + 10.0f * kTickUs * 1e-6f);
    move.Step();
  }
  CHECK(Near(move.out.effort, -0.5f * 10.0f * kDeg, 0.003f));
}

void test_integral_is_clamped_to_0_2_and_frozen_while_saturated() {
  // Not saturated (effort_max 1): the integral grows to 0.2 and stays there.
  SteerRig clamp(Gains(0.1f, 5.0f, 0.0f, 1.0f));
  clamp.motor_on = false;
  clamp.state = SupervisorState::kAutonomous;
  clamp.command_deg = 5.0f;
  clamp.Run(1000);
  CHECK(Near(clamp.ctl.integral(), mitt::config::kSteerIntegralMax, 1e-6f));
  CHECK(Near(clamp.out.effort, 0.1f * 5.0f * kDeg + 0.2f, 1e-4f));
  // Saturated (P alone beyond effort_max 0.2, a slow motor): frozen near 0, not wound up.
  SteerRig sat(Gains(3.0f, 5.0f, 0.0f, 0.2f));
  sat.motor.gain_deg_s = 20.0f;
  sat.state = SupervisorState::kAutonomous;
  sat.command_deg = 12.0f;
  sat.Run(1000);
  CHECK(sat.out.effort == 0.2f);
  CHECK(!sat.out.report.stall);  // it moves, slowly
  CHECK(fabsf(sat.ctl.integral()) < 0.02f);
}

void test_10_deg_step_rise_400_ms_overshoot_15_percent_steady_1_deg() {
  // dbw.md §12 / 04-firmware.md §4.4: 90 % rise <= 400 ms, overshoot <= 15 %, steady <= 1.0 deg.
  // The closedloop test gains (kp 3) met it without a target rate limit. Behind R1 (1 rad/s) the
  // wheel trails the setpoint by kp-limited error, and on this motor kp 3 gives 336 / 422 ms; kp 5
  // gives ~255 ms with a few % overshoot. A little I removes the offset the motor's deadband
  // leaves (the closedloop test: "P alone leaves an offset; I removes it"). Bench values: MS14.
  SteerGains g = SteerLoopGains().steer;
  g.kp = 5.0f;
  g.ki = 2.0f;
  SteerRig rig(g);
  rig.state = SupervisorState::kAutonomous;
  rig.Run(500);
  for (const float to : {10.0f, 0.0f}) {
    const float from = rig.motor.deg;
    rig.command_deg = to;
    float rise_ms = -1.0f;
    float peak_over = 0.0f;
    float steady_max = 0.0f;
    for (int i = 1; i * kTickUs <= 2000000u; ++i) {
      rig.Step();
      const float t_ms = i * kTickUs / 1000.0f;
      const float progress = (rig.motor.deg - from) / (to - from);
      if (rise_ms < 0.0f && progress >= 0.9f) rise_ms = t_ms;
      if (progress - 1.0f > peak_over) peak_over = progress - 1.0f;
      if (t_ms >= 1500.0f) steady_max = fmaxf(steady_max, fabsf(rig.motor.deg - to));
    }
    printf("    step %.0f -> %.0f deg: rise %.0f ms, overshoot %.1f %%, steady %.2f deg\n", from,
           to, rise_ms, 100.0f * peak_over, steady_max);
    CHECK(rise_ms > 0.0f && rise_ms <= 400.0f);
    CHECK(peak_over <= 0.15f);
    CHECK(steady_max <= 1.0f);
    CHECK(!rig.out.report.runaway && !rig.out.report.stall);
  }
}

void test_friction_feed_forward_adds_sign_e_times_u_static_outside_the_deadband() {
  SteerGains g = Gains(3.0f, 0.0f, 0.0f, 0.35f);
  g.u_static = 0.12f;
  SteerRig rig(g);
  rig.motor_on = false;
  rig.rc.steer = 0.0f;  // target 0: e = -theta
  CHECK(rig.Step().effort == 0.0f);
  struct Row {
    float theta_deg;
    bool effort;
  };
  // The deadband rows of the P-only test: the feed-forward follows the same in/out pattern.
  const Row rows[] = {{-0.6f, false}, {-0.8f, true}, {-0.6f, true}, {-0.5f, false},
                      {0.8f, true},   {0.6f, true},  {0.5f, false}};
  for (const Row& r : rows) {
    rig.motor.Set(r.theta_deg);
    const SteerOut o = rig.Step();
    CHECK((o.effort != 0.0f) == r.effort);
    if (r.effort) {
      const float sign = r.theta_deg < 0.0f ? 1.0f : -1.0f;
      CHECK(Near(o.effort, sign * 0.12f + 3.0f * (-r.theta_deg) * kDeg, 1e-5f));
    }
  }
}

void test_friction_feed_forward_outside_its_range_disables_the_loop() {
  SteerGains g = Gains(4.0f, 0.0f, 0.15f, 0.30f);
  g.u_static = 0.12f;
  CHECK(SteerControl::Enabled(g, true));
  g.u_static = -0.01f;
  CHECK(!SteerControl::Enabled(g, true));
  g.u_static = 0.30f;  // no room left for P and D under effort_max
  CHECK(!SteerControl::Enabled(g, true));
  g.u_static = std::numeric_limits<float>::quiet_NaN();
  CHECK(!SteerControl::Enabled(g, true));
}

void test_friction_feed_forward_reaches_a_small_step_p_and_d_alone_stall_short_of() {
  // A motor that needs 0.12 to move (vehicle 2: 0.12-0.15 to start) and the tuned kp 4, kd 0.15:
  // without the feed-forward kp e falls under 0.12 at 1.7 deg of error, so a 2 deg step barely
  // moves; with u_static 0.12 it ends inside the deadband (0.5 deg, 0.75 with the hysteresis).
  for (const float u_static : {0.0f, 0.12f}) {
    SteerGains g = Gains(4.0f, 0.0f, 0.15f, 0.30f);
    g.u_static = u_static;
    SteerRig rig(g);
    rig.motor.deadband = 0.12f;
    rig.state = SupervisorState::kAutonomous;
    rig.Run(300);
    for (const float to : {2.0f, -2.0f}) {  // 0 -> +2 -> -2
      rig.command_deg = to;
      rig.Run(1500);
      const float err = fabsf(rig.motor.deg - to);
      printf("    u_static %.2f, step to %+.0f deg: error %.2f deg\n", u_static, to, err);
      CHECK(u_static > 0.0f ? err <= 0.75f : err > 1.0f);
      CHECK(!rig.out.report.runaway && !rig.out.report.stall);
    }
  }
}

// ---- limits ------------------------------------------------------------------------------------

void test_clipped_target_near_the_end_sets_at_limit_a_and_clears_with_hysteresis() {
  SteerRig rig;
  rig.motor_on = false;
  rig.state = SupervisorState::kAutonomous;
  rig.command_deg = 20.0f;  // clipped to +14.057
  struct Row {
    float theta_deg;
    bool at_limit;
  };
  // On within 1 deg of the target limit (>= 13.057), off more than 1.5 deg inside (< 12.557).
  const Row rows[] = {{12.0f, false}, {13.2f, true},  {12.7f, true}, {12.6f, true},
                      {12.5f, false}, {12.9f, false}, {13.1f, true}};
  for (const Row& r : rows) {
    rig.motor.Set(r.theta_deg);
    rig.Run(50);
    CHECK(rig.out.report.at_limit == r.at_limit);
  }
  rig.command_deg = 10.0f;  // not clipped any more: off at once, wherever theta is
  CHECK(!rig.Step().report.at_limit);

  SteerRig right;  // the right side, clipped to -18.979
  right.motor_on = false;
  right.state = SupervisorState::kAutonomous;
  right.command_deg = -30.0f;
  right.motor.Set(-17.5f);
  CHECK(!right.Run(50).report.at_limit);
  right.motor.Set(-18.2f);
  CHECK(right.Run(50).report.at_limit);
  right.motor.Set(-17.0f);  // 1.98 deg inside
  CHECK(!right.Run(50).report.at_limit);
}

void test_lim_blocks_outward_effort_only_zeroes_the_integral_and_sets_at_limit_b() {
  // An integral built up below LIM pushes outward once theta is past it (an overshoot).
  SteerRig rig(Gains(0.5f, 5.0f, 0.0f, 1.0f));
  rig.motor_on = false;
  rig.state = SupervisorState::kAutonomous;
  rig.command_deg = 14.0f;  // just inside the target limit: not clipped
  rig.motor.Set(10.0f);
  rig.Run(1000);
  CHECK(Near(rig.ctl.integral(), 0.2f, 1e-6f));
  CHECK(!rig.out.report.at_limit);
  rig.motor.Set(14.7f);  // past LIM (+14.557)
  SteerOut o = rig.Step();
  CHECK(o.effort == 0.0f);  // P + I would be +0.19: outward
  CHECK(rig.ctl.integral() == 0.0f);
  CHECK(o.report.at_limit);
  o = rig.Step();
  CHECK(o.effort < 0.0f);  // inward effort passes
  CHECK(o.report.at_limit);
  rig.motor.Set(14.2f);  // 0.36 deg inside LIM: still on
  CHECK(rig.Step().report.at_limit);
  rig.motor.Set(14.0f);  // 0.56 deg inside: off
  CHECK(!rig.Step().report.at_limit);

  SteerRig right(Gains(0.5f, 5.0f, 0.0f, 1.0f));
  right.motor_on = false;
  right.state = SupervisorState::kAutonomous;
  right.command_deg = -18.9f;
  right.motor.Set(-15.0f);
  right.Run(1000);
  right.motor.Set(-19.6f);  // past LIM (-19.479)
  o = right.Step();
  CHECK(o.effort == 0.0f);
  CHECK(o.report.at_limit);
}

void test_lim_on_and_a_off_in_the_same_tick_keeps_at_limit_on() {
  SteerRig rig(Gains(0.5f, 5.0f, 0.0f, 1.0f));
  rig.motor_on = false;
  rig.state = SupervisorState::kAutonomous;
  rig.command_deg = 20.0f;  // clipped
  rig.motor.Set(10.0f);
  rig.Run(1000);  // the integral builds up while (a) is off
  rig.motor.Set(13.5f);
  CHECK(rig.Step().report.at_limit);  // (a)
  rig.command_deg = 10.0f;            // (a) goes off ...
  rig.motor.Set(14.7f);               // ... and LIM blocks the integral's outward push
  const SteerOut o = rig.Step();
  CHECK(o.effort == 0.0f);
  CHECK(o.report.at_limit);
}

// ---- stall -------------------------------------------------------------------------------------

void test_stall_after_0_5_s_cuts_outward_effort_and_caps_inward_at_0_15() {
  SteerRig out;  // pushing outward into an obstacle at +8 deg
  out.motor.obstacle_deg = 8.0f;
  out.state = SupervisorState::kAutonomous;
  out.command_deg = 12.0f;
  CHECK(out.RunUntil([](const SteerRig& r) { return r.motor.deg >= 8.0f; }, 1000));
  const uint64_t pinned_us = out.now_us;
  CHECK(out.out.effort > 0.0f);
  CHECK(out.RunUntil(Stalled, 1000));
  const uint64_t after_us = out.now_us - pinned_us;
  CHECK(after_us >= 500000u && after_us <= 500000u + 2 * kTickUs);
  CHECK(out.out.effort == 0.0f);  // outward
  for (int i = 0; i < 200; ++i) {
    CHECK(out.Step().effort == 0.0f);
    CHECK(out.out.report.stall);
  }

  SteerRig in;  // pushing toward the centre, held
  in.motor.Set(10.0f);
  in.motor.blocked = true;
  in.state = SupervisorState::kAutonomous;
  in.command_deg = 0.0f;
  CHECK(in.RunUntil(Stalled, 1000));
  for (int i = 0; i < 200; ++i) {
    CHECK(Near(in.Step().effort, -mitt::config::kSteerStallInwardEffort, 1e-6f));
    CHECK(in.out.report.stall);
    CHECK(in.ctl.integral() == 0.0f);
  }
}

void test_short_push_released_within_0_5_s_returns_without_stall() {
  SteerRig rig;
  rig.state = SupervisorState::kAutonomous;
  rig.command_deg = 5.0f;
  rig.Run(1000);
  rig.motor.Nudge(-6.0f);  // a hand pushes the arm to -1 deg and holds it ...
  rig.motor.blocked = true;
  bool stalled = false;
  for (int i = 0; i < 83; ++i) stalled |= rig.Step().report.stall;  // ... for 0.4 s
  rig.motor.blocked = false;
  for (int i = 0; i < 200; ++i) stalled |= rig.Step().report.stall;
  CHECK(!stalled);
  CHECK(Near(rig.motor.deg, 5.0f, 1.0f));
  CHECK(!rig.out.report.runaway);
}

void test_stall_with_elastic_return_never_raises_outward_effort_again() {
  SteerRig rig;
  rig.motor.obstacle_deg = 6.0f;
  rig.motor.spring_deg = 1.5f;  // the linkage gives 1.5 deg under push, then springs back
  rig.state = SupervisorState::kAutonomous;
  rig.command_deg = 12.0f;
  float pushed_deg = 0.0f;  // the angle the loop saw in the tick the stall began
  bool stalled = false;
  for (int i = 0; i < 420 && !stalled; ++i) {
    pushed_deg = rig.motor.deg;
    stalled = rig.Step().report.stall;
  }
  CHECK(stalled);
  CHECK(pushed_deg > 7.0f);  // 6 deg + the give
  float max_effort = 0.0f;
  for (int i = 0; i < 625; ++i) {  // 3 s
    max_effort = fmaxf(max_effort, rig.Step().effort);
    CHECK(rig.out.report.stall);
  }
  CHECK(max_effort == 0.0f);
  CHECK(rig.motor.deg < pushed_deg - 1.0f);  // it sprang back, and that was no release
}

void test_stall_releases_on_target_toward_centre_or_command_reversal() {
  // (1) outward stall at the +8 deg obstacle; the target moves to the centre side of theta.
  SteerRig out;
  out.motor.obstacle_deg = 8.0f;
  out.state = SupervisorState::kAutonomous;
  out.command_deg = 12.0f;
  CHECK(out.RunUntil(Stalled, 2000));
  out.Run(1000);
  CHECK(Stalled(out));  // nothing changed: no release, no retry
  out.command_deg = 6.0f;
  CHECK(out.RunUntil([](const SteerRig& r) { return !r.out.report.stall; }, 300));
  out.Run(500);
  CHECK(Near(out.motor.deg, 6.0f, 1.0f));

  // (2) inward stall (held at +10 deg, target 0); the command reverses to the left.
  SteerRig in;
  in.motor.Set(10.0f);
  in.motor.blocked = true;
  in.state = SupervisorState::kAutonomous;
  in.command_deg = 0.0f;
  CHECK(in.RunUntil(Stalled, 1000));
  in.Run(1000);
  CHECK(Stalled(in));
  in.command_deg = 14.0f;
  CHECK(in.RunUntil([](const SteerRig& r) { return !r.out.report.stall; }, 300));
  in.Run(100);
  CHECK(in.out.effort > 0.0f);  // the new command's direction
}

void test_inward_stall_releases_on_0_5_deg_inward_under_effort_or_error_within_2_deg() {
  SteerRig moved;  // the hold lets go: u_stall_in moves it 0.5 deg toward the centre
  moved.motor.Set(10.0f);
  moved.motor.blocked = true;
  moved.state = SupervisorState::kAutonomous;
  moved.command_deg = 0.0f;
  CHECK(moved.RunUntil(Stalled, 1000));
  moved.Run(500);
  CHECK(Stalled(moved));
  moved.motor.blocked = false;
  const float from_deg = moved.motor.deg;
  CHECK(moved.RunUntil([](const SteerRig& r) { return !r.out.report.stall; }, 200));
  CHECK(from_deg - moved.motor.deg >= 0.5f);
  CHECK(from_deg - moved.motor.deg < 1.5f);

  SteerRig near;  // still held; the target comes within 2 deg of theta
  near.motor.Set(10.0f);
  near.motor.blocked = true;
  near.state = SupervisorState::kAutonomous;
  near.command_deg = 0.0f;
  CHECK(near.RunUntil(Stalled, 1000));
  near.command_deg = 8.5f;
  bool released = false;
  for (int i = 0; i < 100 && !released; ++i) {
    near.Step();
    released = !near.out.report.stall;
    if (!released) CHECK(near.setpoint_deg() < 8.0f + 1e-3f);  // |e| > 2 deg until then
  }
  CHECK(released);
  CHECK(near.setpoint_deg() >= 8.0f - 1e-3f);
}

void test_stall_near_centre_gives_zero_effort_both_ways() {
  SteerRig rig;
  rig.motor.Set(0.3f);
  rig.motor.blocked = true;
  rig.state = SupervisorState::kAutonomous;
  rig.command_deg = -10.0f;
  CHECK(rig.RunUntil(Stalled, 1000));
  for (int i = 0; i < 100; ++i) CHECK(rig.Step().effort == 0.0f);
  rig.command_deg = 10.0f;  // released, then stalled the other way
  CHECK(rig.RunUntil([](const SteerRig& r) { return !r.out.report.stall; }, 500));
  CHECK(rig.RunUntil(Stalled, 1500));
  for (int i = 0; i < 100; ++i) CHECK(rig.Step().effort == 0.0f);
}

// ---- runaway -----------------------------------------------------------------------------------

// Arms with the stick centred (the setpoint stays), then asks for full right. True if a runaway
// was reported within 1 s; the event tick must have effort 0.
bool ReversedRunsAway(SteerRig& rig) {
  rig.motor.reversed = true;
  rig.rc.steer = 0.0f;
  rig.Run(200);
  CHECK(!Runaway(rig));
  const float from_deg = rig.motor.deg;
  rig.rc.steer = 1.0f;
  const bool latched = rig.RunUntil(Runaway, 1000);
  CHECK(rig.out.effort == 0.0f);
  const float moved = rig.motor.deg - from_deg;  // left, against the effort
  CHECK(moved >= 1.0f && moved < 2.5f);          // check 1, well before the end
  CHECK(rig.motor.deg < rig.geometry.runaway_left_deg);
  return latched;
}

void test_runaway_1_latches_reversed_wiring_with_bench_gains_and_small_friction() {
  SteerRig rig(BenchSteerGains().steer);  // kp 1.0/rad, effort_max 0.30
  rig.motor.deadband = 0.02f;
  CHECK(ReversedRunsAway(rig));
}

void test_runaway_1_latches_reversed_wiring_with_effort_max_0_2() {
  SteerGains g = SteerLoopGains().steer;
  g.effort_max = 0.2f;
  SteerRig rig(g);
  CHECK(ReversedRunsAway(rig));
}

void test_runaway_1_passes_normal_wiring_then_ignores_hand_pushes() {
  SteerRig rig(BenchSteerGains().steer);
  rig.motor.deadband = 0.02f;
  rig.StickFor(-5.0f);
  rig.Run(1500);
  CHECK(rig.motor.deg < -3.0f);
  bool runaway = Runaway(rig);
  // 04 §6: push, stop, push more, let go -- after check 1 has passed.
  for (int i = 0; i < 12; ++i) {
    rig.motor.Nudge(0.25f);
    runaway |= rig.Step().report.runaway;
  }
  rig.motor.blocked = true;
  for (int i = 0; i < 40; ++i) runaway |= rig.Step().report.runaway;
  rig.motor.blocked = false;
  for (int i = 0; i < 8; ++i) {
    rig.motor.Nudge(0.25f);
    runaway |= rig.Step().report.runaway;
  }
  rig.motor.blocked = true;
  for (int i = 0; i < 40; ++i) runaway |= rig.Step().report.runaway;
  rig.motor.blocked = false;
  for (int i = 0; i < 300; ++i) runaway |= rig.Step().report.runaway;
  CHECK(!runaway);
  CHECK(Near(rig.motor.deg, -5.0f, 2.0f));
}

void test_runaway_1_does_not_start_on_a_hand_push_before_a_target_change() {
  SteerRig rig(BenchSteerGains().steer);
  rig.motor.deadband = 0.02f;
  rig.rc.steer = 0.0f;  // the setpoint stays where the loop started
  rig.Run(200);
  bool runaway = false;
  for (int i = 0; i < 16; ++i) {  // a hand pushes 4 deg left, against the loop's effort
    rig.motor.Nudge(0.25f);
    runaway |= rig.Step().report.runaway;
  }
  CHECK(rig.out.effort < 0.0f);
  rig.motor.blocked = true;
  for (int i = 0; i < 40; ++i) runaway |= rig.Step().report.runaway;
  rig.motor.blocked = false;
  for (int i = 0; i < 300; ++i) runaway |= rig.Step().report.runaway;
  CHECK(!runaway);
  rig.StickFor(-5.0f);  // a target change starts it, and normal wiring passes
  for (int i = 0; i < 300; ++i) runaway |= rig.Step().report.runaway;
  CHECK(!runaway);
}

void test_runaway_1_remeasures_when_u_changes_sign() {
  SteerRig rig(Gains(3.0f, 0.0f, 0.0f, 0.35f));
  rig.motor_on = false;  // theta by hand
  rig.state = SupervisorState::kAutonomous;
  rig.command_deg = 5.0f;  // starts check 1 with u > 0
  bool runaway = Runaway(rig);
  for (int i = 0; i < 40; ++i) runaway |= rig.Step().report.runaway;
  rig.motor.Set(-0.8f);  // 0.8 deg against u: not yet 1 deg
  for (int i = 0; i < 10; ++i) runaway |= rig.Step().report.runaway;
  CHECK(!runaway);
  rig.command_deg = -5.0f;  // u turns negative: measured again from -0.8 deg
  for (int i = 0; i < 60; ++i) runaway |= rig.Step().report.runaway;
  CHECK(rig.out.effort < 0.0f);
  rig.motor.Set(-1.5f);  // 0.7 deg toward u: passes (1.5 deg against the first u)
  for (int i = 0; i < 10; ++i) runaway |= rig.Step().report.runaway;
  rig.motor.Set(1.0f);  // passed: motion against u no longer counts
  for (int i = 0; i < 10; ++i) runaway |= rig.Step().report.runaway;
  CHECK(!runaway);
}

void test_runaway_2_latches_after_300_ms_outside_the_runaway_line_not_before() {
  SteerRig rig;
  rig.motor_on = false;
  rig.motor.Set(15.3f);  // outside the left runaway line (+15.057)
  rig.rc.steer = 0.0f;
  rig.Step();
  const uint64_t t0 = rig.now_us;
  bool before = rig.out.report.runaway;
  while (rig.now_us - t0 < 300000u - kTickUs) before |= rig.Step().report.runaway;
  CHECK(!before);
  rig.Step();
  CHECK(rig.now_us - t0 >= 300000u);
  CHECK(rig.out.report.runaway);

  SteerRig back;  // one tick inside starts the 300 ms over
  back.motor_on = false;
  back.motor.Set(-20.1f);  // outside the right line (-19.979)
  bool runaway = false;
  for (int i = 0; i < 42; ++i) runaway |= back.Step().report.runaway;  // ~200 ms
  back.motor.Set(-19.9f);
  runaway |= back.Step().report.runaway;
  back.motor.Set(-20.1f);
  for (int i = 0; i < 42; ++i) runaway |= back.Step().report.runaway;
  CHECK(!runaway);
  CHECK(back.RunUntil(Runaway, 200));
}

void test_runaway_event_tick_has_zero_effort() {
  SteerRig rig;
  rig.motor_on = false;
  rig.motor.Set(15.3f);
  rig.rc.steer = 0.0f;
  SteerOut prev = rig.Step();
  while (!rig.Step().report.runaway && rig.now_us < 1000000u) prev = rig.out;
  CHECK(rig.out.report.runaway);
  CHECK(prev.effort < 0.0f);  // the loop was pushing back toward the centre
  CHECK(rig.out.effort == 0.0f);
}

// ---- CENTERING reports and the gains ------------------------------------------------------------

void test_centering_reports_centered_after_150_ms_within_1_deg() {
  SteerRig rig;
  rig.motor_on = false;
  rig.motor.Set(0.8f);
  rig.Run(300);
  CHECK(!rig.out.report.centered);  // MANUAL_RC: never reported
  rig.state = SupervisorState::kEstopCentering;
  rig.Step();
  const uint64_t t0 = rig.now_us;
  bool early = rig.out.report.centered;
  while (rig.now_us - t0 < 150000u - kTickUs) early |= rig.Step().report.centered;
  CHECK(!early);
  rig.Step();
  CHECK(rig.now_us - t0 >= 150000u);
  CHECK(rig.out.report.centered);
  rig.motor.Set(1.2f);  // out of 1 deg: over
  CHECK(!rig.Step().report.centered);
  rig.motor.Set(-0.9f);
  CHECK(!rig.Run(100).report.centered);
  CHECK(rig.Run(60).report.centered);
}

void test_centering_reports_stuck_when_effort_moves_under_0_5_deg_in_0_5_s() {
  SteerRig held;  // no drive power, or held: effort but no motion
  held.motor.Set(10.0f);
  held.motor.blocked = true;
  held.state = SupervisorState::kEstopCentering;
  CHECK(held.RunUntil([](const SteerRig& r) { return r.out.effort != 0.0f; }, 100));
  const uint64_t t0 = held.now_us;
  bool early = held.out.report.centering_stuck;
  while (held.now_us - t0 < 500000u - kTickUs) early |= held.Step().report.centering_stuck;
  CHECK(!early);
  held.Step();
  CHECK(held.out.report.centering_stuck);

  SteerRig free;  // it moves: never stuck, and centered in the end
  free.motor.Set(10.0f);
  free.state = SupervisorState::kEstopCentering;
  bool stuck = false;
  bool centered = false;
  for (int i = 0; i < 313 && !centered; ++i) {  // 1.5 s
    free.Step();
    stuck |= free.out.report.centering_stuck;
    centered = free.out.report.centered;
  }
  CHECK(!stuck);
  CHECK(centered);
}

void test_default_gains_never_exceed_the_ceilings() {
  const SteerGains g = DefaultGains().steer;
  CHECK(g.kp == mitt::config::kSteerKpDefault);
  CHECK(g.ki == mitt::config::kSteerKiDefault);
  CHECK(g.kd == mitt::config::kSteerKdDefault);
  CHECK(g.u_static == mitt::config::kSteerUStaticDefault);
  CHECK(g.effort_max <= mitt::config::kSteerEffortCeiling);
  CHECK(g.effort_max <= mitt::config::kSteerEffortMaxDefault);
  CHECK(g.effort_max ==
        fminf(mitt::config::kSteerEffortMaxDefault, mitt::config::kSteerEffortCeiling));
  // A ceiling of 0 (not measured) leaves the loop disabled; an unused sensor always does.
  CHECK(SteerControl::Enabled(g, true) == (mitt::config::kSteerEffortCeiling > 0.0f));
  CHECK(!SteerControl::Enabled(g, false));
  mitt::core::DbwLogic logic(Vehicle2Like());  // the firmware's gains
  CHECK(logic.steer_loop_enabled() == (mitt::config::kSteerEffortCeiling > 0.0f));
}

}  // namespace

int main() {
  RUN_TEST(test_loop_is_off_in_neutral_and_arming_with_setpoint_at_the_angle);
  RUN_TEST(test_disabled_without_the_sensor_or_with_effort_max_0);
  RUN_TEST(test_manual_rc_stick_right_is_a_negative_target_scaled_to_the_smaller_limit);
  RUN_TEST(test_autonomous_target_is_clamped_to_the_contract_then_the_target_limits);
  RUN_TEST(test_centering_target_is_zero);
  RUN_TEST(test_target_rate_is_limited_to_1_rad_per_s);
  RUN_TEST(test_deadband_gives_zero_effort_and_resumes_above_0_75_deg);
  RUN_TEST(test_d_term_uses_the_measured_rate_not_the_setpoint);
  RUN_TEST(test_integral_is_clamped_to_0_2_and_frozen_while_saturated);
  RUN_TEST(test_10_deg_step_rise_400_ms_overshoot_15_percent_steady_1_deg);
  RUN_TEST(test_friction_feed_forward_adds_sign_e_times_u_static_outside_the_deadband);
  RUN_TEST(test_friction_feed_forward_outside_its_range_disables_the_loop);
  RUN_TEST(test_friction_feed_forward_reaches_a_small_step_p_and_d_alone_stall_short_of);
  RUN_TEST(test_clipped_target_near_the_end_sets_at_limit_a_and_clears_with_hysteresis);
  RUN_TEST(test_lim_blocks_outward_effort_only_zeroes_the_integral_and_sets_at_limit_b);
  RUN_TEST(test_lim_on_and_a_off_in_the_same_tick_keeps_at_limit_on);
  RUN_TEST(test_stall_after_0_5_s_cuts_outward_effort_and_caps_inward_at_0_15);
  RUN_TEST(test_short_push_released_within_0_5_s_returns_without_stall);
  RUN_TEST(test_stall_with_elastic_return_never_raises_outward_effort_again);
  RUN_TEST(test_stall_releases_on_target_toward_centre_or_command_reversal);
  RUN_TEST(test_inward_stall_releases_on_0_5_deg_inward_under_effort_or_error_within_2_deg);
  RUN_TEST(test_stall_near_centre_gives_zero_effort_both_ways);
  RUN_TEST(test_runaway_1_latches_reversed_wiring_with_bench_gains_and_small_friction);
  RUN_TEST(test_runaway_1_latches_reversed_wiring_with_effort_max_0_2);
  RUN_TEST(test_runaway_1_passes_normal_wiring_then_ignores_hand_pushes);
  RUN_TEST(test_runaway_1_does_not_start_on_a_hand_push_before_a_target_change);
  RUN_TEST(test_runaway_1_remeasures_when_u_changes_sign);
  RUN_TEST(test_runaway_2_latches_after_300_ms_outside_the_runaway_line_not_before);
  RUN_TEST(test_runaway_event_tick_has_zero_effort);
  RUN_TEST(test_centering_reports_centered_after_150_ms_within_1_deg);
  RUN_TEST(test_centering_reports_stuck_when_effort_moves_under_0_5_deg_in_0_5_s);
  RUN_TEST(test_default_gains_never_exceed_the_ceilings);
  return TestSummary("test_steer");
}
