// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// SteerGeometry (04 §4.1, §6): everything that follows from c0 and the vehicle constants, from one
// pure function. DbwLogic::ApplyC0() calls it at boot and on every zero, so a re-zero moves the
// end angles, the target limits, LIM, the runaway lines and the AngleCheck range with the real
// ends, and a board that booted without c0 gets them with its first zero (04 §4.1).
// The MANUAL_RC stick scale follows the K1 default (04 §6, §11 K1): the smaller target limit, so
// full stick gives the same angle both ways, as bench closed_loop_check does.
//
// Angles are in degrees, + = left (calibration.md §1.2): theta = k * wrap(raw - c0).

#pragma once

#include <stdint.h>

#include <optional>

#include "core/types.h"

namespace mitt::core {

inline constexpr float kRadPerDeg = 3.14159265358979f / 180.0f;

// A difference of raw values wrapped into -2048..2047 (one 12-bit turn), so a c0 near the 0/4095
// seam does not make a 360 deg jump (Stage 0 calib::RawToRad).
int32_t WrapCounts(int32_t counts);

struct SteerGeometry {
  float k_deg_per_count = 0.0f;  // always set, also without c0 (differences need no c0)
  bool has_c0 = false;
  uint16_t c0 = 0;
  // Calibrated: c0 present and theta_L > 0 > theta_R. A centre outside the travel can only come
  // from wrong vehicle constants or a c0 saved before the magnet moved, so it is "not calibrated"
  // like a missing c0, and nothing below is used.
  bool valid = false;
  float theta_left_deg = 0.0f;   // theta_L = k (c_L - c0), the left end (> 0)
  float theta_right_deg = 0.0f;  // theta_R = k (c_R - c0), the right end (< 0)
  // The lines of 04 §6, inside each end by the config insets.
  float target_left_deg = 0.0f;  // target limit: end - 1.5 deg
  float target_right_deg = 0.0f;
  float lim_left_deg = 0.0f;  // LIM line: end - 1 deg
  float lim_right_deg = 0.0f;
  float runaway_left_deg = 0.0f;  // runaway line: end - 0.5 deg
  float runaway_right_deg = 0.0f;
  // MANUAL_RC stick scale K1: the angle of full stick, min(target_left, -target_right) (> 0);
  // 0 while not calibrated (04 §6, §11 K1 default).
  float stick_scale_deg = 0.0f;
  // AngleCheck plausible range (04 §4.1): theta_R - 3 deg ... theta_L + 3 deg.
  float check_min_deg = 0.0f;
  float check_max_deg = 0.0f;
};

SteerGeometry ComputeSteerGeometry(const VehicleParams& vehicle, std::optional<uint16_t> c0);

// theta [deg] of a raw value. Meaningful only when g.has_c0.
float RawToDeg(const SteerGeometry& g, uint16_t raw);

// Angle [deg] of a raw difference (wrapped first). Needs no c0.
float CountsToDeg(const SteerGeometry& g, int32_t counts);

}  // namespace mitt::core
