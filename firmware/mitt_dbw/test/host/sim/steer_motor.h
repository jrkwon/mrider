// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// A crude steering motor for the PC tests, after the Plant of closedloop
// test_steer_loop_core.cpp (02d6dad): effort is a SPEED command beyond a deadband (the friction),
// with a first-order lag, between two mechanical stops. Enough to catch sign, clamp, windup,
// stall and runaway mistakes before anything moves on the bench; it is not the car.
// Additions: reversed wiring, an obstacle, a blocked (held) output, a hand push, and elastic give
// at a stop: pushing into a stop or an obstacle beyond the deadband bends the linkage by up to
// spring_deg, which comes back when the effort drops below the deadband (04 §6: 0.5-2 deg of
// elastic return). Angles in degrees, + = left. Header only, like the rest of test/host/sim/.

#pragma once

#include <math.h>

#include <optional>

namespace mitt::test {

struct SteerMotor {
  float deg = 0.0f;            // the angle the sensor sees: position + elastic give
  float base_deg = 0.0f;       // the position without the give
  float vel_deg_s = 0.0f;      // of base_deg
  float gain_deg_s = 200.0f;   // deg/s per unit of effort beyond the deadband
  float deadband = 0.05f;      // effort needed to move at all (friction)
  float tau_s = 0.05f;         // motor lag
  float left_end_deg = 15.0f;  // the mechanical stops, theta_L and theta_R
  float right_end_deg = -20.0f;
  bool reversed = false;  // the motor leads crossed: + effort turns it right
  bool blocked = false;   // the output held (a hand on the arm, something jammed): no motion
  std::optional<float> obstacle_deg;  // the wheel cannot pass this angle away from 0
  float spring_deg = 0.0f;            // elastic give at a stop, an obstacle or while blocked

  // One tick with `effort` on the motor for dt_s.
  void Step(float effort, float dt_s) {
    float u = reversed ? -effort : effort;
    float e = 0.0f;
    if (u > deadband) e = u - deadband;
    if (u < -deadband) e = u + deadband;
    const float target = blocked ? 0.0f : gain_deg_s * e;
    vel_deg_s += (target - vel_deg_s) * dt_s / tau_s;
    if (blocked) vel_deg_s = 0.0f;
    base_deg += vel_deg_s * dt_s;
    const float hi = HighStop();
    const float lo = LowStop();
    if (base_deg > hi) {
      base_deg = hi;
      vel_deg_s = 0.0f;
    }
    if (base_deg < lo) {
      base_deg = lo;
      vel_deg_s = 0.0f;
    }
    // The give: pinned (at a stop or held) and pushed into it beyond the deadband.
    float give = 0.0f;
    if (spring_deg > 0.0f && e != 0.0f) {
      const bool pinned = blocked || (e > 0.0f && base_deg >= hi) || (e < 0.0f && base_deg <= lo);
      if (pinned) {
        const float g = fminf(spring_deg, fabsf(e) * 10.0f);
        give = e > 0.0f ? g : -g;
      }
    }
    deg = base_deg + give;
  }

  // A hand moves the wheel by `d` degrees (within the stops).
  void Nudge(float d) {
    base_deg = fminf(fmaxf(base_deg + d, LowStop()), HighStop());
    deg = base_deg;
  }

  // Puts the wheel at `d` degrees, at rest.
  void Set(float d) {
    base_deg = d;
    deg = d;
    vel_deg_s = 0.0f;
  }

 private:
  float HighStop() const {
    return obstacle_deg && *obstacle_deg >= 0.0f ? fminf(left_end_deg, *obstacle_deg)
                                                 : left_end_deg;
  }
  float LowStop() const {
    return obstacle_deg && *obstacle_deg < 0.0f ? fmaxf(right_end_deg, *obstacle_deg)
                                                : right_end_deg;
  }
};

}  // namespace mitt::test
