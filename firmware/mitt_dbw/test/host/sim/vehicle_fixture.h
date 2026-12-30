// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Vehicle values for the PC tests (06 §3): test inputs, not configuration. The firmware's values
// are in config/vehicle_config.h, which the tests never include (it needs MITT_VEHICLE).
// Header only, like the rest of test/host/sim/.

#pragma once

#include <math.h>
#include <stdint.h>

#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::test {

// The zero used by most tests: the middle of the 12-bit range.
inline constexpr uint16_t kC0 = 2048;

// Shaped like vehicle 2 (left end ~ +15.6 deg, right end ~ -20.5 deg at c0 = 2048), k = 360/4096.
inline core::VehicleParams Vehicle2Like() {
  core::VehicleParams v;
  v.k_deg_per_count = 360.0f / 4096.0f;
  v.raw_left = 2225;
  v.raw_right = 1815;
  v.meters_per_tick = 0.643f / 36.0f;
  v.drive_ticks_sign = 1;
  return v;
}

// Vehicle 2 with the steering pot (config/vehicle_config.h, 2026-12-20): k = 35.98 deg / 486
// counts, the raw value grows toward the left lock. A c0 in 3224..3708 is calibrated.
inline constexpr uint16_t kPotC0 = 3499;  // straight ahead by the placeholder end angles
inline core::VehicleParams Vehicle2Pot() {
  core::VehicleParams v = Vehicle2Like();
  v.k_deg_per_count = (15.52f - (-20.46f)) / (3709 - 3223);
  v.raw_left = 3709;
  v.raw_right = 3223;
  return v;
}

// The magnet turned the other way: k < 0, so c_L < c_R; theta_L is still > 0.
inline core::VehicleParams NegativeK() {
  core::VehicleParams v = Vehicle2Like();
  v.k_deg_per_count = -360.0f / 4096.0f;
  v.raw_left = 1871;   // 2048 - 177
  v.raw_right = 2281;  // 2048 + 233
  return v;
}

// The raw value of an angle [deg] for vehicle v zeroed at c0, rounded, wrapped into 0..4095.
inline uint16_t RawForDeg(const core::VehicleParams& v, uint16_t c0, float deg) {
  const long counts = lroundf(deg / v.k_deg_per_count);
  return static_cast<uint16_t>(((static_cast<long>(c0) + counts) % 4096 + 4096) % 4096);
}

// One AS5600 sample: I2C OK, magnet OK.
inline core::AngleSample Good(uint16_t raw) {
  core::AngleSample s;
  s.status = core::I2cStatus::kOk;
  s.magnet_ok = true;
  s.raw = raw;
  s.read_us = 600;
  return s;
}

// I2C OK, magnet status bad (MD = 0, or ML / MH set): the raw value is noise.
inline core::AngleSample NoMagnet(uint16_t raw) {
  core::AngleSample s = Good(raw);
  s.magnet_ok = false;
  return s;
}

// A failed read.
inline core::AngleSample Failed(core::I2cStatus status, uint32_t read_us = 300) {
  core::AngleSample s;
  s.status = status;
  s.read_us = read_us;
  return s;
}

}  // namespace mitt::test
