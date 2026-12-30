// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/input/estop_sense.h"

#include <stdint.h>

#include "config/mitt_config.h"
#include "core/types.h"

namespace mitt::core {
namespace {

constexpr uint64_t Ms(uint32_t ms) { return uint64_t{ms} * 1000u; }

}  // namespace

void EstopSense::Begin(bool pin_high) {
  started_ = false;
  high_run_ = false;
  phase_ = pin_high ? EstopPhase::kHoldoff : EstopPhase::kPressed;
}

EstopOut EstopSense::Update(bool pin_high, uint64_t now_us) {
  if (!started_) {
    started_ = true;
    holdoff_since_us_ = now_us;  // a boot HOLDOFF counts from the first tick
  }

  if (!pin_high) {
    // LOW: PRESSED at once, from any phase; a LOW in HOLDOFF starts the hold-off over.
    phase_ = EstopPhase::kPressed;
    high_run_ = false;
  } else {
    switch (phase_) {
      case EstopPhase::kPressed:
        if (!high_run_) {
          high_run_ = true;
          high_since_us_ = now_us;
        }
        if (now_us - high_since_us_ >= Ms(config::kEstopHighDebounceMs)) {
          phase_ = EstopPhase::kHoldoff;
          holdoff_since_us_ = now_us;
        }
        break;
      case EstopPhase::kHoldoff:
        if (now_us - holdoff_since_us_ >= Ms(config::kEstopHoldoffMs)) {
          phase_ = EstopPhase::kReleased;
        }
        break;
      case EstopPhase::kReleased:
        break;
    }
  }

  EstopOut out;
  out.phase = phase_;
  return out;
}

}  // namespace mitt::core
