// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Small numeric helpers of the controllers (04 §6, §7), header only. Plain C++ without Arduino.

#pragma once

namespace mitt::core {

inline float Clamp(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

// -1, 0 or +1.
inline float SignOf(float x) { return x > 0.0f ? 1.0f : (x < 0.0f ? -1.0f : 0.0f); }

// One step from `from` toward `to`, at most `max_step` (>= 0); lands on `to` when within reach.
inline float MoveToward(float from, float to, float max_step) {
  if (to > from + max_step) return from + max_step;
  if (to < from - max_step) return from - max_step;
  return to;
}

// First-order low-pass, y += a (x - y) with a = dt / (dt + 1 / (2 pi fc)): the D-term filter of
// closedloop steer_loop_core.h (02d6dad), with the real dt of each tick (04 §3.1).
class LowPass {
 public:
  void Reset(float y) { y_ = y; }
  float Update(float x, float dt_s, float fc_hz) {
    constexpr float kTwoPi = 6.28318530717959f;
    const float rc = 1.0f / (kTwoPi * fc_hz);
    const float a = dt_s / (dt_s + rc);
    y_ += a * (x - y_);
    return y_;
  }
  float value() const { return y_; }

 private:
  float y_ = 0.0f;
};

}  // namespace mitt::core
