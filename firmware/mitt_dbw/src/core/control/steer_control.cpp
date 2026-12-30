// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/control/steer_control.h"

#include <math.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/calibration/steer_geometry.h"
#include "core/control/filters.h"
#include "core/control/gains.h"
#include "core/input/angle_check.h"
#include "core/input/command_freshness.h"
#include "core/input/rc_input.h"
#include "core/types.h"

namespace mitt::core {
namespace {

constexpr float kRad = kRadPerDeg;  // the config angles are in degrees

// The real dt (04 §3.1), already clamped to 4-50 ms by TickClock; clamped again here only so that
// a caller passing 0 cannot divide by zero.
float DtSeconds(uint32_t dt_us) {
  if (dt_us < config::kDtMinUs) dt_us = config::kDtMinUs;
  if (dt_us > config::kDtMaxUs) dt_us = config::kDtMaxUs;
  return static_cast<float>(dt_us) * 1e-6f;
}

constexpr uint64_t Us(uint32_t ms) { return uint64_t{ms} * 1000u; }

}  // namespace

bool SteerControl::Enabled(const SteerGains& g, bool sensor_used) {
  return sensor_used && isfinite(g.kp) && isfinite(g.ki) && isfinite(g.kd) &&
         isfinite(g.effort_max) && isfinite(g.u_static) && g.kp >= 0.0f && g.ki >= 0.0f &&
         g.kd >= 0.0f && g.effort_max > 0.0f && g.effort_max <= 1.0f && g.u_static >= 0.0f &&
         g.u_static < g.effort_max;
}

SteerOut SteerControl::Update(SupervisorState state, const AngleOut& angle, const RcOut& rc,
                              const CommandOut& cmd, const SteerGeometry& geometry, uint32_t dt_us,
                              uint64_t now_us) {
  const bool loop_state = state == SupervisorState::kManualRc ||
                          state == SupervisorState::kAutonomous ||
                          state == SupervisorState::kEstopCentering;
  if (!enabled_ || !loop_state || !angle.ok || !geometry.valid) {
    // NEUTRAL, ARMING, a bad angle: effort exactly 0, every control state cleared (04 §5.2).
    ResetControlState();
    SteerOut off;
    off.setpoint_rad = angle.angle_rad;
    return off;
  }

  LoopState& s = s_;
  const float theta = angle.angle_rad;
  const float dt = DtSeconds(dt_us);
  if (!s.running) {  // first tick of the loop: start from where the wheel is (04 §5.1 ARMING)
    s.running = true;
    s.sp_rad = theta;
    s.prev_theta_rad = theta;
    s.rate.Reset(0.0f);
    s.rw1_sp0_rad = theta;
  }
  const float dtheta = theta - s.prev_theta_rad;

  // 1. Target.
  float target = 0.0f;  // ESTOP-CENTERING
  if (state == SupervisorState::kManualRc) {
    target = -rc.steer * geometry.stick_scale_deg * kRad;  // CH1 right (+) = target - (04 §4.2)
  } else if (state == SupervisorState::kAutonomous) {
    target = cmd.steering_angle_rad;
  }
  // The mailbox holds finite values only (04 §4.4); a NaN must still not reach the state.
  if (!isfinite(target)) target = s.sp_rad;

  // 2. Clamps: the contract, then the target limits.
  target = Clamp(target, -config::kSteerContractRad, config::kSteerContractRad);
  const float target_left = geometry.target_left_deg * kRad;
  const float target_right = geometry.target_right_deg * kRad;
  int8_t clip = 0;
  if (target > target_left) {
    target = target_left;
    clip = 1;
  } else if (target < target_right) {
    target = target_right;
    clip = -1;
  }

  // 3. FAULT_AT_LIMIT (a), L1 of 04 §6.
  const bool a_on = (clip > 0 && theta >= target_left - config::kAtLimitOnDeg * kRad) ||
                    (clip < 0 && theta <= target_right + config::kAtLimitOnDeg * kRad);
  if (a_on) {
    s.at_limit_a = clip;
  } else if (s.at_limit_a != 0) {
    const bool inside = s.at_limit_a > 0 ? theta < target_left - config::kAtLimitOffDeg * kRad
                                         : theta > target_right + config::kAtLimitOffDeg * kRad;
    if (clip != s.at_limit_a || inside) s.at_limit_a = 0;
  }

  // 4. Rate limit (R1) and the error.
  s.sp_rad = MoveToward(s.sp_rad, target, config::kSteerRateRadPerS * dt);
  const float e = s.sp_rad - theta;
  // The D term uses the measured rate, so a setpoint step gives no kick.
  const float rate = s.rate.Update(dtheta / dt, dt, config::kSteerDFilterHz);

  // 5. Deadband with hysteresis.
  if (s.in_deadband) {
    if (fabsf(e) > (config::kSteerDeadbandDeg + config::kSteerDeadbandHystDeg) * kRad) {
      s.in_deadband = false;
    }
  } else if (fabsf(e) <= config::kSteerDeadbandDeg * kRad) {
    s.in_deadband = true;
  }

  // 6. Friction feed-forward + PID (the integral frozen in the deadband).
  const float effort_max = gains_.effort_max;
  float u = 0.0f;
  if (!s.in_deadband) {
    const float ff = SignOf(e) * gains_.u_static;
    const float p = gains_.kp * e;
    const float d = -gains_.kd * rate;
    const float unsat = ff + p + s.integral + d;
    // closedloop anti-windup: saturated in the direction e pushes.
    const bool saturated = fabsf(unsat) >= effort_max && SignOf(unsat) == SignOf(e);
    if (gains_.ki > 0.0f && !saturated && s.at_limit_a == 0 && s.at_limit_b == 0 && !s.stall) {
      s.integral = Clamp(s.integral + gains_.ki * e * dt, -config::kSteerIntegralMax,
                         config::kSteerIntegralMax);
    }
    if (gains_.ki <= 0.0f) s.integral = 0.0f;
    u = Clamp(ff + p + s.integral + d, -effort_max, effort_max);
  }

  // 7. LIM (b): no outward effort at or past LIM (overshoot, an outside force).
  const float lim_left = geometry.lim_left_deg * kRad;
  const float lim_right = geometry.lim_right_deg * kRad;
  if ((theta >= lim_left && u > 0.0f) || (theta <= lim_right && u < 0.0f)) {
    u = 0.0f;
    s.integral = 0.0f;
    s.at_limit_b = theta >= lim_left ? 1 : -1;
  } else if (s.at_limit_b != 0) {
    const bool inside = s.at_limit_b > 0 ? theta < lim_left - config::kAtLimitLimOffDeg * kRad
                                         : theta > lim_right + config::kAtLimitLimOffDeg * kRad;
    if (inside) s.at_limit_b = 0;
  }

  // 8. Stall: detect, release (not in the tick it began), restrict.
  if (!s.stall) {
    const bool candidate = fabsf(u) >= config::kSteerStallEffortFrac * effort_max &&
                           fabsf(e) > config::kSteerStallErrorDeg * kRad;
    if (!candidate) {
      s.stall_watch = false;
    } else if (!s.stall_watch || SignOf(u) != s.stall_watch_dir) {
      s.stall_watch = true;
      s.stall_watch_dir = SignOf(u);
      s.stall_watch_theta_rad = theta;
      s.stall_watch_since_us = now_us;
    } else if (fabsf(theta - s.stall_watch_theta_rad) >= config::kSteerStallMoveDeg * kRad) {
      s.stall_watch_theta_rad = theta;  // it moves: measure again from here
      s.stall_watch_since_us = now_us;
    } else if (now_us - s.stall_watch_since_us >= Us(config::kSteerStallMs)) {
      s.stall = true;
      s.stall_dir = s.stall_watch_dir;
      s.stall_inward = s.stall_watch_dir * theta < 0.0f;
      s.center_dir = -SignOf(theta);
      s.inward_rad = 0.0f;
      s.integral = 0.0f;
    }
  } else {
    // (2) the error turned: the command reversed.
    bool release = SignOf(e) != 0.0f && SignOf(e) != s.stall_dir;
    // (1) outward stall: the target is now on the centre side of theta.
    if (!s.stall_inward && e * SignOf(theta) < 0.0f) release = true;
    // (3) inward stall: 0.5 deg toward the centre while the effort given was toward it, or the
    // error within 2 deg. Motion under effort 0 (elastic return) does not count.
    if (s.stall_inward) {
      if (s.prev_u * s.center_dir > 0.0f) {
        s.inward_rad += dtheta * s.center_dir;
        if (s.inward_rad < 0.0f) s.inward_rad = 0.0f;
      } else {
        s.inward_rad = 0.0f;
      }
      if (s.inward_rad >= config::kSteerStallReleaseDeg * kRad ||
          fabsf(e) <= config::kSteerStallErrorDeg * kRad) {
        release = true;
      }
    }
    if (release) {
      s.stall = false;
      s.stall_watch = false;
    }
  }
  if (s.stall) {  // no retry: outward stays 0 until a release event
    s.integral = 0.0f;
    if (fabsf(theta) < config::kSteerStallCenterDeg * kRad) {
      u = 0.0f;
    } else if (SignOf(u) == SignOf(theta)) {
      u = 0.0f;  // away from the centre
    } else {
      const float cap = config::kSteerStallInwardEffort < effort_max
                            ? config::kSteerStallInwardEffort
                            : effort_max;
      u = Clamp(u, -cap, cap);
    }
  }

  // 9. Runaway (1): first-motion polarity once the setpoint has moved.
  bool runaway = false;
  switch (s.rw1) {
    case Runaway1::kWaiting:
      if (fabsf(s.sp_rad - s.rw1_sp0_rad) > config::kRunawayStartDeg * kRad) {
        s.rw1 = Runaway1::kChecking;
        s.rw1_theta_rad = theta;
        s.rw1_sign = SignOf(u);
      }
      break;
    case Runaway1::kChecking:
      if (s.rw1_sign != 0.0f) {
        const float moved = (theta - s.rw1_theta_rad) * s.rw1_sign;  // + = toward u
        if (moved >= config::kRunawayPassDeg * kRad) {
          s.rw1 = Runaway1::kPassed;  // for the rest of this arm
        } else if (moved <= -config::kRunawayLatchDeg * kRad) {
          runaway = true;
        }
      }
      if (s.rw1 == Runaway1::kChecking && SignOf(u) != s.rw1_sign) {
        s.rw1_sign = SignOf(u);  // u turned (or went to 0): measure again from here
        s.rw1_theta_rad = theta;
      }
      break;
    case Runaway1::kPassed:
      break;
  }
  // Runaway (2): outside a runaway line for 300 ms while the loop runs. Do not weaken it: with
  // reversed wiring at a stop, check 1 may see no motion (the stop holds the wheel) and the stall
  // rule keeps pushing "inward" at u_stall_in, so this is the only check that is sure to catch it.
  // The cost: a loop that starts at a stop must leave the line within 300 ms (Supervisor arm).
  if (theta > geometry.runaway_left_deg * kRad || theta < geometry.runaway_right_deg * kRad) {
    if (!s.rw2_outside) {
      s.rw2_outside = true;
      s.rw2_since_us = now_us;
    }
    if (now_us - s.rw2_since_us >= Us(config::kSteerRunawayHoldMs)) runaway = true;
  } else {
    s.rw2_outside = false;
  }
  if (runaway) u = 0.0f;  // this tick; the Supervisor goes to ESTOP-NEUTRAL in the next

  // 10. CENTERING reports, read by the Supervisor in the next tick (04 §5.2).
  SteerReport report;
  if (state == SupervisorState::kEstopCentering) {
    if (fabsf(theta) <= config::kCenteringTolDeg * kRad) {
      if (!s.centered_run) {
        s.centered_run = true;
        s.centered_since_us = now_us;
      }
      report.centered = now_us - s.centered_since_us >= Us(config::kCenteringHoldMs);
    } else {
      s.centered_run = false;
    }
    if (u != 0.0f) {
      if (!s.stuck_ref || fabsf(theta - s.stuck_theta_rad) > config::kCenteringStuckDeg * kRad) {
        s.stuck_ref = true;  // it moved: measure again from here
        s.stuck_theta_rad = theta;
        s.stuck_since_us = now_us;
      }
      report.centering_stuck = now_us - s.stuck_since_us >= Us(config::kCenteringStuckMs);
    } else {
      s.stuck_ref = false;
    }
  } else {
    s.centered_run = false;
    s.stuck_ref = false;
  }
  report.runaway = runaway;
  report.at_limit = s.at_limit_a != 0 || s.at_limit_b != 0;
  report.stall = s.stall;

  s.prev_u = u;
  s.prev_theta_rad = theta;
  SteerOut out;
  out.effort = u;
  out.loop_on = true;
  out.setpoint_rad = s.sp_rad;
  out.report = report;
  return out;
}

}  // namespace mitt::core
