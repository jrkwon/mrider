// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// A crude drive wheel with its quadrature encoder for the PC tests (04 §7 "PC 테스트에 넣을 것").
// Effort beyond the static friction is a SPEED command (gain_mps at full effort) with a first-order
// lag; below it the wheel coasts down at coast_decel. The encoder is a x4 quadrature decoder fed
// one Gray step at a time, so the faults of §7 come out as the hardware would give them:
//   - motor_reversed: the motor leads crossed (+ effort drives backward);
//   - encoder_reversed: the count runs the other way (A and B swapped);
//   - encoder_dead: both channels gone, the count stands still;
//   - stuck: one channel held HIGH or LOW: the other channel's edges count +1, -1, +1 ... (net
//     motion <= 1 whatever the wheel does);
//   - blocked: the wheel held (a wall); forced_speed: moved by hand or downhill at that speed.
// Distances in m, speeds in m/s, + = forward. Not the car: enough to catch sign, latch and windup
// mistakes before the wheels-up bench test. Header only, like the rest of test/host/sim/.

#pragma once

#include <math.h>
#include <stdint.h>

#include <optional>

namespace mitt::test {

struct DriveWheel {
  enum class Stuck : uint8_t { kNone, kAHigh, kALow, kBHigh, kBLow };

  float pos_m = 0.0f;
  float v = 0.0f;            // m/s
  float gain_mps = 2.0f;     // speed per unit of effort beyond u_static
  float u_static = 0.08f;    // static friction: below it no drive
  float tau_s = 0.15f;       // drive lag
  float coast_decel = 1.5f;  // m/s^2 without drive
  float meters_per_tick = 0.643f / 36.0f;
  bool motor_reversed = false;
  bool encoder_reversed = false;
  bool encoder_dead = false;
  Stuck stuck = Stuck::kNone;
  bool blocked = false;
  std::optional<float> forced_speed;

  // One tick with `effort` on the motor for dt_s.
  void Step(float effort, float dt_s) {
    const float u = motor_reversed ? -effort : effort;
    if (forced_speed) {
      v = *forced_speed;
    } else if (blocked) {
      v = 0.0f;
    } else if (fabsf(u) > u_static) {
      const float target = (u > 0.0f ? 1.0f : -1.0f) * gain_mps * (fabsf(u) - u_static);
      v += (target - v) * dt_s / tau_s;
    } else {
      const float dv = coast_decel * dt_s;
      v = fabsf(v) <= dv ? 0.0f : v - (v > 0.0f ? dv : -dv);
    }
    pos_m += v * dt_s;
  }

  // The x4 count as the QDC would read it now (raw, before kDriveTicksSign).
  int32_t Count() {
    const int32_t c = static_cast<int32_t>(floorf(pos_m / meters_per_tick));
    if (!started_) {
      started_ = true;
      true_c_ = c;
      state_ = Observed(c);
    }
    // One Gray step at a time, as the decoder sees the channels.
    while (true_c_ != c) {
      true_c_ += c > true_c_ ? 1 : -1;
      const int s = Observed(true_c_);
      if (!encoder_dead) {
        const int d = ((s - state_) % 4 + 4) % 4;  // 1 = forward step, 3 = back, 0 = no edge
        if (d == 1) ++count_;
        if (d == 3) --count_;
        state_ = s;
      }
    }
    return encoder_reversed ? -count_ : count_;
  }

 private:
  // Gray state 0..3 of (A, B) = 00, 10, 11, 01 for the true count c, with a stuck channel held.
  int Observed(int32_t c) const {
    const int g = static_cast<int>(((c % 4) + 4) % 4);
    int a = (g == 1 || g == 2) ? 1 : 0;
    int b = (g == 2 || g == 3) ? 1 : 0;
    if (stuck == Stuck::kAHigh) a = 1;
    if (stuck == Stuck::kALow) a = 0;
    if (stuck == Stuck::kBHigh) b = 1;
    if (stuck == Stuck::kBLow) b = 0;
    static constexpr int kState[2][2] = {{0, 3}, {1, 2}};  // [a][b]
    return kState[a][b];
  }

  bool started_ = false;
  int32_t true_c_ = 0;
  int state_ = 0;
  int32_t count_ = 0;
};

}  // namespace mitt::test
