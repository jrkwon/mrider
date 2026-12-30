// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/link/stamp_clock.h"

#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"

namespace mitt::core {

int64_t StampClock::OffsetAt(uint64_t boot_us) const {
  if (from_ns_ <= target_ns_) return target_ns_;
  const uint64_t elapsed_us = boot_us > from_us_ ? boot_us - from_us_ : 0;
  // kStampOffsetStepUs per kTickUs, in ns; split so that no product can overflow.
  constexpr int64_t kStepNs = int64_t{config::kStampOffsetStepUs} * 1000;
  const int64_t ticks = static_cast<int64_t>(elapsed_us / config::kTickUs);
  const int64_t part_us = static_cast<int64_t>(elapsed_us % config::kTickUs);
  const int64_t gap_ns = from_ns_ - target_ns_;
  if (ticks >= gap_ns / kStepNs + 1) return target_ns_;
  const int64_t slewed_ns = ticks * kStepNs + part_us * kStepNs / config::kTickUs;
  return slewed_ns >= gap_ns ? target_ns_ : from_ns_ - slewed_ns;
}

void StampClock::OnSync(int64_t offset_ns, uint64_t boot_us) {
  const int64_t applied_ns = has_offset_ ? OffsetAt(boot_us) : offset_ns;
  from_ns_ = offset_ns > applied_ns ? offset_ns : applied_ns;  // larger: at once
  from_us_ = boot_us;
  target_ns_ = offset_ns;
  has_offset_ = true;
  synced_ = true;
}

int64_t StampClock::Stamp(StampTopic topic, uint64_t boot_us) {
  int64_t ns = static_cast<int64_t>(boot_us) * 1000 + OffsetAt(boot_us);
  int64_t& last = last_ns_[static_cast<size_t>(topic)];
  if (ns < last) ns = last;  // never earlier than this topic's previous stamp
  last = ns;
  return ns;
}

}  // namespace mitt::core
