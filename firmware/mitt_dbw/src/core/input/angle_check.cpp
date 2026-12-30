// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/input/angle_check.h"

#include <math.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/calibration/steer_geometry.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {
namespace {

enum class Fault : uint8_t {
  kNone,
  kRead,           // no value: stuck, NAK, short, skipped
  kValue,          // magnet, range or rate: the reference is checked at recovery
  kNotCalibrated,  // no c0, or a geometry with the centre outside the travel
};

uint16_t AddCounts(uint16_t raw, int32_t counts) {
  constexpr int32_t kTurn = config::kAs5600Counts;
  return static_cast<uint16_t>(((static_cast<int32_t>(raw) + counts) % kTurn + kTurn) % kTurn);
}

}  // namespace

void AngleCheck::Reset(const SteerGeometry& geometry, bool end_check_ok) {
  geometry_ = geometry;
  ok_ = false;
  in_run_ = false;  // the 200 ms start over (04 §4.1)
  if (end_check_ok) {
    latched_ = false;
    episode_open_ = false;
  }
}

bool AngleCheck::WithinRate(uint16_t raw, uint16_t prev_raw, uint32_t dt_us) const {
  const float change_deg =
      fabsf(CountsToDeg(geometry_, static_cast<int32_t>(raw) - static_cast<int32_t>(prev_raw)));
  return change_deg <= config::kAngleMaxRateDegPerS * static_cast<float>(dt_us) * 1.0e-6f;
}

AngleOut AngleCheck::Update(const AngleSample& sample, uint64_t now_us, uint32_t dt_us) {
  if (sample.status == I2cStatus::kBusStuck) {
    // Stock Wire blocks ~15-66 ms per stuck read: do not repeat it every tick (04 §3.2, §4.1).
    rest_until_us_ = now_us + sample.read_us + uint64_t{config::kAngleBusRestMs} * 1000u;
  }
  const bool read = sample.status == I2cStatus::kOk;
  const bool reading = read && sample.magnet_ok;
  const bool continuous = reading && prev_reading_ && WithinRate(sample.raw, prev_raw_, dt_us);

  // 04 §4.1 order: read, magnet, c0, range, rate.
  Fault fault = Fault::kNone;
  if (!read) {
    fault = Fault::kRead;
  } else if (!sample.magnet_ok) {
    fault = Fault::kValue;
  } else if (!geometry_.valid) {
    fault = Fault::kNotCalibrated;
  } else {
    const float theta = RawToDeg(geometry_, sample.raw);
    if (theta < geometry_.check_min_deg || theta > geometry_.check_max_deg) {
      fault = Fault::kValue;  // range
    } else if (prev_reading_ && !continuous) {
      fault = Fault::kValue;  // rate
    }
  }

  // Reference: open an episode at a value fault, then follow continuous motion only.
  if (fault == Fault::kValue && !episode_open_ && has_last_good_) {
    episode_open_ = true;
    ref_raw_ = last_good_raw_;
  }
  if (episode_open_ && continuous) {
    ref_raw_ = AddCounts(ref_raw_, static_cast<int32_t>(sample.raw) - prev_raw_);
  }
  prev_reading_ = reading;
  prev_raw_ = sample.raw;

  if (fault != Fault::kNone) {
    ok_ = false;
    in_run_ = false;  // the 200 ms start over
  } else {
    last_good_raw_ = sample.raw;
    has_last_good_ = true;
    if (!in_run_) {
      in_run_ = true;
      run_start_us_ = now_us;
    }
    if (!ok_ && !latched_ && now_us - run_start_us_ >= uint64_t{config::kAngleRecoverMs} * 1000u) {
      const int32_t moved = static_cast<int32_t>(sample.raw) - static_cast<int32_t>(ref_raw_);
      if (episode_open_ && fabsf(CountsToDeg(geometry_, moved)) > config::kAngleReferenceDeg) {
        latched_ = true;  // the zero may have moved: end-check zero only (04 §4.1, §9.2)
      } else {
        ok_ = true;
      }
      episode_open_ = false;
    }
  }

  AngleOut out;
  out.ok = ok_;
  out.value_fault = fault == Fault::kValue;
  if (reading && geometry_.has_c0) {
    out.angle_rad = RawToDeg(geometry_, sample.raw) * kRadPerDeg;
  } else if (has_last_good_ && geometry_.has_c0) {
    out.angle_rad = RawToDeg(geometry_, last_good_raw_) * kRadPerDeg;
  }
  return out;
}

}  // namespace mitt::core
