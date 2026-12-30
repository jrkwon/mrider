// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// SteerControl (04 §6): the steering position loop, with the limits, the stall rule and the
// runaway checks applied to its output. The structure is closedloop steer_loop_core.h SteerLoop
// (02d6dad, PC-tested on a simulated motor, not yet closed on the bench); the numbers are
// config/mitt_config.h §6 and the gains core/control/gains.h.
//
// The loop runs in MANUAL_RC, AUTONOMOUS and ESTOP-CENTERING, with angle_ok and a calibrated
// geometry, and only when Enabled(): a used steering sensor (config::kSteerSensorUsed) and gains
// with 0 < effort_max <= 1. Anywhere else it is off: effort exactly 0, every control state
// cleared (ResetControlState), setpoint = the measured angle (04 §5.2 NEUTRAL, §9.4). So after an
// arm the loop starts with target = the current angle (ARMING is off, 04 §5.1).
//
// One tick, in the order of 04 §6 (angles in rad, + = left, theta = the measured angle):
//   1. target: MANUAL_RC -CH1 x K1 (stick right = CH1 > 1500 = target -, 04 §4.2; K1 = the
//      smaller target limit, SteerGeometry::stick_scale_deg); AUTONOMOUS the command; CENTERING 0.
//   2. clamp to +-0.3927 rad (DbwCommand.msg), then to the target limits (end - 1.5 deg).
//   3. FAULT_AT_LIMIT (a): the target was clipped and theta is within 1 deg of that limit; off
//      when it is not clipped on that side any more or theta is more than 1.5 deg inside it.
//   4. setpoint = target rate-limited to 1 rad/s (R1); e = setpoint - theta.
//   5. deadband: |e| <= 0.5 deg -> u = 0 and the integral frozen; control again above 0.75 deg.
//   6. friction feed-forward + PID: FF = sign(e) x u_static (the team's addition: the steering
//      starts at 0.12-0.15 and stops at 0.08-0.11 on vehicle 2, so P alone stalls short or moves
//      in jerks), P = kp e, D = -kd x the MEASURED rate (20 Hz low-pass), I = ki int e dt clamped
//      to +-0.2, frozen while saturated (closedloop rule, FF included), at a limit or in a stall;
//      u clamped to +-effort_max.
//   7. LIM (b): theta at or past LIM (end - 1 deg) and u outward -> u = 0, integral 0,
//      FAULT_AT_LIMIT; off when theta is more than 0.5 deg inside LIM. (a) going off and (b)
//      coming on in the same tick leave the bit on.
//   8. stall: |u| >= 0.5 effort_max and |e| > 2 deg while theta moves less than 0.5 deg in
//      0.5 s. Then outward effort 0, inward |u| <= u_stall_in (0.15), integral 0, both 0 when
//      |theta| < 0.5 deg, FAULT_STALL. Released by events only: (1) an outward stall when the
//      target comes to the centre side of theta, (2) the error turns (the command reversed),
//      (3) an inward stall after 0.5 deg toward the centre under inward effort, or |e| <= 2 deg.
//      Motion while the effort is 0 (elastic return) is not counted. No retry.
//   9. runaway (1): from the first time the setpoint moved more than 0.5 deg since the loop
//      started, the first motion of 0.5 deg toward u passes (for the rest of this arm), 1 deg
//      against u is a runaway. A change of the sign of u (0 included) measures again from there.
//      A hand push moves theta, not the setpoint, so it never starts the check.
//      runaway (2): theta outside a runaway line (end - 0.5 deg) for 300 ms.
//      A runaway event gives u = 0 in this tick; the Supervisor latches it from the next tick.
//  10. CENTERING only: `centered` after 150 ms within 1 deg; `centering_stuck` when the effort
//      is not 0 and theta moved no more than 0.5 deg in 0.5 s.
// effort + = theta up = left (04 §6): there is no sign constant; the wiring is fixed instead.
//
// Latch row of 06 §4.4: "steering runaway" is owned by the Supervisor; SteerControl only reports
// the event (SteerReport::runaway) and holds no latch, so ResetControlState() cannot clear one.

#pragma once

#include <stdint.h>

#include "core/calibration/steer_geometry.h"
#include "core/control/filters.h"
#include "core/control/gains.h"
#include "core/input/angle_check.h"
#include "core/input/command_freshness.h"
#include "core/input/rc_input.h"
#include "core/types.h"

namespace mitt::core {

// What the Supervisor reads in the NEXT tick (FromLastTick, 06 §5.3).
struct SteerReport {
  bool runaway = false;          // a runaway event this tick (check 1 or 2); u was 0 in it
  bool at_limit = false;         // FAULT_AT_LIMIT: (a) or (b) on
  bool stall = false;            // FAULT_STALL (steering)
  bool centered = false;         // CENTERING only: |theta| <= 1 deg for 150 ms
  bool centering_stuck = false;  // CENTERING only: effort, but no more than 0.5 deg in 0.5 s
};

struct SteerOut {
  float effort = 0.0f;        // + = theta up = left (04 §6); before the OutputArbiter's ceiling
  bool loop_on = false;       // the loop ran this tick
  float setpoint_rad = 0.0f;  // the target after the clamps and the rate limit; the measured
                              // angle while the loop is off (DbwStatus.steering_setpoint, 04 §9.4)
  SteerReport report;
};

class SteerControl {
 public:
  SteerControl(const SteerGains& gains, bool sensor_used)
      : gains_(gains), enabled_(Enabled(gains, sensor_used)) {}

  // The loop can run at all: a used steering sensor, finite gains, kp, ki, kd >= 0,
  // 0 < effort_max <= 1 and 0 <= u_static < effort_max. The shipped config (sensor unused,
  // ceiling 0) gives false.
  static bool Enabled(const SteerGains& gains, bool sensor_used);
  bool enabled() const { return enabled_; }

  // One tick, step 4. cmd: CommandFreshness's result; its steering angle is the target in
  // AUTONOMOUS only (the Supervisor leaves AUTONOMOUS in step 3 of the tick it goes stale).
  SteerOut Update(SupervisorState state, const AngleOut& angle, const RcOut& rc,
                  const CommandOut& cmd, const SteerGeometry& geometry, uint32_t dt_us,
                  uint64_t now_us);

  // Integral, filter, setpoint start, deadband, AT_LIMIT, stall, runaway checks 1 and 2,
  // centering timers (06 §4.2). Holds no latch (06 §4.4).
  void ResetControlState() { s_ = LoopState{}; }

  float integral() const { return s_.integral; }           // the I term (tests; diagnostics later)
  float measured_rate() const { return s_.rate.value(); }  // D-term filter, rad/s (tests)

 private:
  enum class Runaway1 : uint8_t { kWaiting, kChecking, kPassed };

  // Everything ResetControlState() clears, in one place so that nothing is missed.
  struct LoopState {
    bool running = false;  // the loop ran in the previous tick
    float sp_rad = 0.0f;   // rate-limited setpoint
    float prev_theta_rad = 0.0f;
    float prev_u = 0.0f;  // the effort given in the previous tick
    LowPass rate;         // measured rate, rad/s
    float integral = 0.0f;
    bool in_deadband = false;
    int8_t at_limit_a = 0;  // (a) on: +1 left, -1 right, 0 off
    int8_t at_limit_b = 0;  // (b) on: +1 left, -1 right, 0 off
    // Stall watch: a reference angle and when it was taken; moving 0.5 deg takes a new one.
    bool stall_watch = false;
    float stall_watch_dir = 0.0f;
    float stall_watch_theta_rad = 0.0f;
    uint64_t stall_watch_since_us = 0;
    bool stall = false;
    float stall_dir = 0.0f;     // sign of u when the stall began
    bool stall_inward = false;  // u pointed toward the centre when it began
    float center_dir = 0.0f;    // -sign(theta) when it began
    float inward_rad = 0.0f;    // motion toward the centre under inward effort since then
    Runaway1 rw1 = Runaway1::kWaiting;
    float rw1_sp0_rad = 0.0f;    // the setpoint when the loop started
    float rw1_theta_rad = 0.0f;  // theta when the current measurement started
    float rw1_sign = 0.0f;       // sign of u during it
    bool rw2_outside = false;
    uint64_t rw2_since_us = 0;
    bool centered_run = false;
    uint64_t centered_since_us = 0;
    bool stuck_ref = false;
    float stuck_theta_rad = 0.0f;
    uint64_t stuck_since_us = 0;
  };

  const SteerGains gains_;
  const bool enabled_;
  LoopState s_;
};

}  // namespace mitt::core
