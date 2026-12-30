// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/input/pot_sample.h"

#include <stdint.h>

#include <algorithm>

#include "config/mitt_config.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {
namespace {

// The averaged reads after sorting: [kFirst, kEnd).
constexpr uint32_t kFirst = config::kPotTrimEach;
constexpr uint32_t kEnd = config::kPotReadsPerSample - config::kPotTrimEach;
constexpr uint32_t kAveraged = kEnd - kFirst;

}  // namespace

AngleSample PotSampleFromReads(PotReads& reads, uint32_t read_us) {
  std::sort(reads.begin(), reads.end());
  uint32_t sum = 0;
  for (uint32_t i = kFirst; i < kEnd; ++i) sum += reads[i];

  AngleSample s;
  s.status = I2cStatus::kOk;  // an ADC read cannot fail the way a bus transaction can
  s.read_us = read_us;
  s.raw = static_cast<uint16_t>((sum + kAveraged / 2) / kAveraged);  // rounded
  const bool off_rails = s.raw > config::kPotRailMarginCounts &&
                         s.raw < config::kPotAdcMax - config::kPotRailMarginCounts;
  const bool steady = reads[kEnd - 1] - reads[kFirst] <= config::kPotSpreadMaxCounts;
  s.magnet_ok = off_rails && steady;  // "sensor OK" for the pot (core/input/pot_sample.h)
  return s;
}

}  // namespace mitt::core
