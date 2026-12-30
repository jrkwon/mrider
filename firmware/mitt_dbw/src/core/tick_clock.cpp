// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/tick_clock.h"

#include <stdint.h>

#include "config/mitt_config.h"

namespace mitt::core {
namespace {

uint32_t ClampDt(uint64_t dt_us) {
  if (dt_us < config::kDtMinUs) return config::kDtMinUs;
  if (dt_us > config::kDtMaxUs) return config::kDtMaxUs;
  return static_cast<uint32_t>(dt_us);
}

}  // namespace

uint64_t TickClock::Now(uint32_t micros32) {
  // Distance forward modulo 2^32. Less than half the range = time went forward (possibly across
  // the wrap); more = it stepped back, which is kept out so the 64-bit time never decreases.
  const uint32_t forward = micros32 - last32_;
  if (forward < 0x80000000u) {
    if (micros32 < last32_) high_ += uint64_t{1} << 32;  // crossed the 32-bit wrap
    last32_ = micros32;
  }
  return high_ + last32_;
}

bool TickClock::Due(uint64_t now_us) {
  if (now_us < next_us_) return false;
  if (now_us - next_us_ >= config::kTickUs) {
    // Late by a whole period or more: at least one tick was lost. Run this one only and restart
    // the schedule from now (no burst).
    ++overruns_;
    next_us_ = now_us + config::kTickUs;
  } else {
    next_us_ += config::kTickUs;  // phase-locked: jitter does not add up
  }
  dt_us_ = has_last_tick_ ? ClampDt(now_us - last_tick_us_) : config::kTickUs;
  last_tick_us_ = now_us;
  has_last_tick_ = true;
  return true;
}

void TickClock::Restart(uint64_t now_us) {
  next_us_ = now_us + config::kTickUs;
  has_last_tick_ = false;  // the gap before now was not a control period
}

uint32_t TickClock::RemainingUs(uint64_t now_us) const {
  if (now_us >= next_us_) return 0;
  const uint64_t remaining = next_us_ - now_us;
  return remaining > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(remaining);
}

void TickClock::RecordLoop(uint64_t loop_us) {
  const uint32_t us = loop_us > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(loop_us);
  if (us > loop_max_us_) loop_max_us_ = us;
}

}  // namespace mitt::core
