// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/calibration/steer_geometry.h"

#include <stdint.h>

#include <optional>

#include "config/mitt_config.h"
#include "core/types.h"

namespace mitt::core {

int32_t WrapCounts(int32_t counts) {
  constexpr int32_t kTurn = config::kAs5600Counts;
  int32_t d = counts % kTurn;  // -4095..4095
  if (d < -kTurn / 2) d += kTurn;
  if (d >= kTurn / 2) d -= kTurn;
  return d;
}

float CountsToDeg(const SteerGeometry& g, int32_t counts) {
  return g.k_deg_per_count * static_cast<float>(WrapCounts(counts));
}

float RawToDeg(const SteerGeometry& g, uint16_t raw) {
  return CountsToDeg(g, static_cast<int32_t>(raw) - static_cast<int32_t>(g.c0));
}

SteerGeometry ComputeSteerGeometry(const VehicleParams& vehicle, std::optional<uint16_t> c0) {
  SteerGeometry g;
  g.k_deg_per_count = vehicle.k_deg_per_count;
  if (!c0.has_value()) return g;  // no zero yet: not calibrated (04 §2)
  g.has_c0 = true;
  g.c0 = *c0;
  g.theta_left_deg = RawToDeg(g, vehicle.raw_left);
  g.theta_right_deg = RawToDeg(g, vehicle.raw_right);
  g.valid = g.theta_left_deg > 0.0f && g.theta_right_deg < 0.0f;

  // Every line lies inside its end: below theta_L on the left, above theta_R on the right.
  g.target_left_deg = g.theta_left_deg - config::kSteerTargetInsetDeg;
  g.target_right_deg = g.theta_right_deg + config::kSteerTargetInsetDeg;
  g.lim_left_deg = g.theta_left_deg - config::kSteerLimInsetDeg;
  g.lim_right_deg = g.theta_right_deg + config::kSteerLimInsetDeg;
  g.runaway_left_deg = g.theta_left_deg - config::kSteerRunawayInsetDeg;
  g.runaway_right_deg = g.theta_right_deg + config::kSteerRunawayInsetDeg;
  if (g.valid) {
    const float left = g.target_left_deg;
    const float right = -g.target_right_deg;
    const float scale = left < right ? left : right;
    g.stick_scale_deg = scale > 0.0f ? scale : 0.0f;  // ends within 1.5 deg of 0: no stick at all
  }
  g.check_min_deg = g.theta_right_deg - config::kAngleRangeMarginDeg;
  g.check_max_deg = g.theta_left_deg + config::kAngleRangeMarginDeg;
  return g;
}

}  // namespace mitt::core
