// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/input/command_freshness.h"

#include <math.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/tick_data.h"

namespace mitt::core {
namespace {

constexpr uint64_t kStaleUs = uint64_t{config::kCommandStaleMs} * 1000u;

}  // namespace

bool CommandMailbox::Offer(float steering_angle, float speed) {
  if (!isfinite(steering_angle) || !isfinite(speed)) {
    ++rejects_;
    return false;
  }
  sample_.steering_angle = steering_angle;
  sample_.speed = speed;
  sample_.seq = NextCommandSeq(sample_.seq);  // never 0: 0 means "none since boot"
  return true;
}

CommandOut CommandFreshness::Update(const CommandSample& sample, uint64_t now_us) {
  if (sample.seq != last_seq_) {
    last_seq_ = sample.seq;
    if (sample.seq != 0) {  // the callback never gives 0, so only the boot value has it
      received_ = true;
      last_new_us_ = now_us;
    }
  }
  CommandOut out;
  out.fresh = received_ && now_us - last_new_us_ < kStaleUs;
  out.stale = !out.fresh;
  out.steering_angle_rad = sample.steering_angle;
  out.speed_mps = sample.speed;
  return out;
}

}  // namespace mitt::core
