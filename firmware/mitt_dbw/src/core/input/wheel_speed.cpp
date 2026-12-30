// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/input/wheel_speed.h"

#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"

namespace mitt::core {
namespace {

// Two's-complement arithmetic on the bit pattern, so the sign and the differences stay right
// across the int32 wrap of the hardware counter.
int32_t Wrapping(uint32_t bits) { return static_cast<int32_t>(bits); }

}  // namespace

WheelOut WheelSpeed::Update(int32_t raw_ticks, uint64_t now_us) {
  const int32_t ticks = Wrapping(static_cast<uint32_t>(raw_ticks) *
                                 static_cast<uint32_t>(static_cast<int32_t>(ticks_sign_)));
  ticks_[head_] = ticks;
  times_us_[head_] = now_us;
  const size_t newest = head_;
  head_ = (head_ + 1) % kRing;
  if (count_ < kRing) ++count_;

  // From the newest backwards: the first sample at least one window old, else the oldest.
  const uint64_t window_us = uint64_t{config::kDriveWindowMs} * 1000u;
  size_t ref = newest;
  size_t back = 1;
  for (; back < count_; ++back) {
    ref = (newest + kRing - back) % kRing;
    if (now_us - times_us_[ref] >= window_us) break;
  }
  // The window before: from ref on backwards, the first sample at least one window older than
  // ref, else the oldest (ref itself while nothing older is stored).
  size_t ref2 = ref;
  for (size_t back2 = back + 1; back2 < count_; ++back2) {
    ref2 = (newest + kRing - back2) % kRing;
    if (times_us_[ref] - times_us_[ref2] >= window_us) break;
  }

  WheelOut out;
  out.drive_ticks = ticks;
  out.net_ticks = Wrapping(static_cast<uint32_t>(ticks) - static_cast<uint32_t>(ticks_[ref]));
  const uint64_t span_us = now_us - times_us_[ref];
  if (span_us > 0) {
    out.speed_mps = static_cast<float>(out.net_ticks) * meters_per_tick_ /
                    (static_cast<float>(span_us) * 1.0e-6f);
  }
  const int64_t net = out.net_ticks;  // 64-bit: -INT32_MIN would overflow
  out.stopped = (net < 0 ? -net : net) <= config::kDriveStillTicks;
  out.prev_net_ticks =
      Wrapping(static_cast<uint32_t>(ticks_[ref]) - static_cast<uint32_t>(ticks_[ref2]));

  // Direction changes inside the window, from ref to the newest sample.
  int32_t last_dir = 0;
  for (size_t i = ref; i != newest;) {
    const size_t next = (i + 1) % kRing;
    const int32_t d =
        Wrapping(static_cast<uint32_t>(ticks_[next]) - static_cast<uint32_t>(ticks_[i]));
    const int32_t dir = d > 0 ? 1 : (d < 0 ? -1 : 0);
    if (dir != 0) {
      if (last_dir != 0 && dir != last_dir) ++out.dir_changes;
      last_dir = dir;
    }
    i = next;
  }
  return out;
}

}  // namespace mitt::core
