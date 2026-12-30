// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/calibration/zero_gate.h"

#include <math.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/calibration/steer_geometry.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {
namespace {

constexpr uint64_t kStableUs = uint64_t{config::kZeroStableMs} * 1000u;

int32_t Min(int32_t a, int32_t b) { return a < b ? a : b; }
int32_t Max(int32_t a, int32_t b) { return a > b ? a : b; }

// The middle of c_L and c_R, the reference the ends are kept against (any integer; differences
// to it are wrapped).
int32_t MidCounts(const VehicleParams& v) {
  return static_cast<int32_t>(v.raw_right) +
         WrapCounts(static_cast<int32_t>(v.raw_left) - static_cast<int32_t>(v.raw_right)) / 2;
}

}  // namespace

const char* ToText(ZeroReject reason) {
  switch (reason) {
    case ZeroReject::kNone:
      return "accepted";
    case ZeroReject::kNotPressed:
      return "E-stop not pressed: hold it pressed while zeroing";
    case ZeroReject::kNotEstopNeutral:
      return "not in ESTOP-NEUTRAL";
    case ZeroReject::kGateNotLow:
      return "relay gate not LOW";
    case ZeroReject::kNoReading:
      return "no steering sensor reading (AS5600: I2C or magnet; pot: rail or noise)";
    case ZeroReject::kNotStable:
      return "steering not still: 0.5 s within 0.2 deg needed";
    case ZeroReject::kEndCheckFailed:
      return "end check failed: turn to both ends while pressed, or re-measure c_L/c_R";
    case ZeroReject::kStoreFailed:
      return "EEPROM write or read-back failed";
  }
  return "unknown reason";
}

bool ZeroGate::OutsideDeg(int32_t counts, float limit_deg) const {
  return fabsf(vehicle_.k_deg_per_count * static_cast<float>(counts)) > limit_deg;
}

void ZeroGate::Update(const AngleSample& sample, EstopPhase phase, bool value_fault,
                      uint64_t now_us) {
  const bool pressed = phase == EstopPhase::kPressed;
  const bool reading = sample.status == I2cStatus::kOk && sample.magnet_ok;
  if (pressed && !was_pressed_) {  // entering PRESSED: a new window and new ends
    window_ = false;
    has_ends_ = false;
  }
  was_pressed_ = pressed;
  has_reading_ = reading;
  if (reading) raw_ = sample.raw;

  // Stability window: readings while PRESSED only.
  if (!pressed || !reading) {
    window_ = false;
  } else {
    bool restart = !window_;
    if (window_) {
      const int32_t d =
          WrapCounts(static_cast<int32_t>(sample.raw) - static_cast<int32_t>(anchor_raw_));
      const int32_t lo = Min(min_counts_, d);
      const int32_t hi = Max(max_counts_, d);
      if (OutsideDeg(hi - lo, config::kZeroStableDeg)) {
        restart = true;
      } else {
        min_counts_ = lo;
        max_counts_ = hi;
      }
    }
    if (restart) {
      window_ = true;
      anchor_raw_ = sample.raw;
      min_counts_ = 0;
      max_counts_ = 0;
      window_start_us_ = now_us;
    }
  }
  stable_ = window_ && now_us - window_start_us_ >= kStableUs;

  // Ends: the raw extremes while PRESSED, since the last magnet, range or rate fault.
  if (value_fault) {
    has_ends_ = false;
  } else if (pressed && reading) {
    const int32_t d = WrapCounts(static_cast<int32_t>(sample.raw) - MidCounts(vehicle_));
    if (!has_ends_) {
      has_ends_ = true;
      min_end_ = d;
      max_end_ = d;
    } else {
      min_end_ = Min(min_end_, d);
      max_end_ = Max(max_end_, d);
    }
  }
}

bool ZeroGate::end_check_ok() const {
  if (!has_ends_) return false;
  const int32_t mid = MidCounts(vehicle_);
  const int32_t d_left = WrapCounts(static_cast<int32_t>(vehicle_.raw_left) - mid);
  const int32_t d_right = WrapCounts(static_cast<int32_t>(vehicle_.raw_right) - mid);
  // The extreme on each constant's side of the middle (c_L is above it when k > 0).
  const bool left_above = d_left >= d_right;
  const int32_t left_end = left_above ? max_end_ : min_end_;
  const int32_t right_end = left_above ? min_end_ : max_end_;
  return !OutsideDeg(left_end - d_left, config::kZeroEndCheckDeg) &&
         !OutsideDeg(right_end - d_right, config::kZeroEndCheckDeg);
}

ZeroDecision ZeroGate::Decide(EstopPhase phase, bool estop_neutral, bool gate_low,
                              bool reference_latched) const {
  ZeroDecision d;
  d.raw = raw_;
  d.end_check_ok = end_check_ok();
  if (phase != EstopPhase::kPressed) {
    d.reason = ZeroReject::kNotPressed;
  } else if (!estop_neutral) {
    d.reason = ZeroReject::kNotEstopNeutral;
  } else if (!gate_low) {
    d.reason = ZeroReject::kGateNotLow;
  } else if (!has_reading_) {
    d.reason = ZeroReject::kNoReading;
  } else if (!stable_) {
    d.reason = ZeroReject::kNotStable;
  } else if (reference_latched && !d.end_check_ok) {
    d.reason = ZeroReject::kEndCheckFailed;
  }
  d.ok = d.reason == ZeroReject::kNone;
  return d;
}

}  // namespace mitt::core
