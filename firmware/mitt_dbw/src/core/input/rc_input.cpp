// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/input/rc_input.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/input/ibus_decoder.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {
namespace {

constexpr uint64_t kLossUs = uint64_t{config::kRcLossMs} * 1000u;

bool InRange(uint16_t us) { return us >= config::kRcChannelMinUs && us <= config::kRcChannelMaxUs; }

SwcPos Classify(uint16_t us) {
  if (us < config::kSwcKillBelowUs) return SwcPos::kKill;
  if (us > config::kSwcAutoAboveUs) return SwcPos::kAuto;
  return SwcPos::kManual;
}

// (value - 1500) / 500, clamped to -1..+1.
float Stick(uint16_t us) {
  const float x = (static_cast<float>(us) - static_cast<float>(config::kRcStickCenterUs)) /
                  static_cast<float>(config::kRcStickHalfRangeUs);
  return x > 1.0f ? 1.0f : (x < -1.0f ? -1.0f : x);
}

bool InDeadband(float x) { return fabsf(x) < config::kRcStickDeadband; }

}  // namespace

void RcInput::ForgetSwc() {
  swc_ = SwcPos::kUnknown;
  candidate_ = SwcPos::kUnknown;
  candidate_frames_ = 0;
}

void RcInput::RequireFreshFrame() {
  decoder_.Reset();
  fresh_needed_ = true;
  ForgetSwc();
}

void RcInput::OnValidFrame(uint16_t steer_us, uint16_t throttle_us, uint16_t layer_b_us,
                           uint16_t mode_us, uint64_t now_us, SwcEvents& events) {
  // A gap of the loss time before this frame is a loss even if no tick ran during it.
  if (!has_frame_ || now_us - last_frame_us_ >= kLossUs) ForgetSwc();
  ++valid_;
  has_frame_ = true;
  last_frame_us_ = now_us;
  fresh_needed_ = false;
  steer_us_ = steer_us;
  throttle_us_ = throttle_us;

  // Layer B: the MUX's thresholds; in the hysteresis band the previous state stays.
  if (layer_b_us > config::kLayerBOnAboveUs) {
    layer_b_ = LayerB::kOn;
  } else if (layer_b_us < config::kLayerBOffBelowUs) {
    layer_b_ = LayerB::kOff;
  }

  // SwC: the same position in kSwcConfirmFrames frames in a row.
  const SwcPos pos = Classify(mode_us);
  if (pos == candidate_) {
    if (candidate_frames_ < config::kSwcConfirmFrames) ++candidate_frames_;
  } else {
    candidate_ = pos;
    candidate_frames_ = 1;
  }
  if (candidate_frames_ >= config::kSwcConfirmFrames && candidate_ != swc_) {
    // The last change of the tick decides its edges; a KILL on the way is kept (see header).
    events.arm = swc_ == SwcPos::kKill && candidate_ == SwcPos::kManual;
    events.autonomous = swc_ == SwcPos::kManual && candidate_ == SwcPos::kAuto;
    if (candidate_ == SwcPos::kKill) events.kill = true;
    swc_ = candidate_;
  }
}

RcOut RcInput::Update(ByteSpan bytes, uint64_t now_us) {
  SwcEvents events;
  const uint32_t valid_before = valid_;
  const size_t n = bytes.data != nullptr ? bytes.size : 0;
  for (size_t i = 0; i < n; ++i) {
    if (!decoder_.Feed(bytes.data[i])) continue;
    const uint16_t steer = decoder_.channel(config::kRcChSteer);
    const uint16_t throttle = decoder_.channel(config::kRcChThrottle);
    const uint16_t layer_b = decoder_.channel(config::kRcChLayerB);
    const uint16_t mode = decoder_.channel(config::kRcChMode);
    if (!InRange(steer) || !InRange(throttle) || !InRange(layer_b) || !InRange(mode)) {
      ++range_bad_;  // a bad frame: ignored
      continue;
    }
    OnValidFrame(steer, throttle, layer_b, mode, now_us, events);
  }

  RcOut out;
  out.layer_b = layer_b_;  // kept through a loss
  // At exactly the loss time the RC is lost (04 "more than 100 ms": the stopped side).
  out.lost = !has_frame_ || now_us - last_frame_us_ >= kLossUs;
  if (out.lost || fresh_needed_) {
    ForgetSwc();
    return out;  // ok false, SwC unknown, no edges, sticks not centered
  }
  out.ok = true;
  out.kill_frame = valid_ != valid_before && swc_ == SwcPos::kKill && candidate_ == SwcPos::kKill;
  if (events.kill) {
    out.swc = SwcPos::kKill;  // a confirmed KILL always reaches the Supervisor, with no edge
  } else {
    out.swc = swc_;
    out.arm_edge = events.arm;
    out.auto_edge = events.autonomous;
  }
  const float steer = Stick(steer_us_);
  const float throttle = Stick(throttle_us_);
  out.sticks_centered = InDeadband(steer) && InDeadband(throttle);
  out.stick_override =
      fabsf(steer) >= config::kRcOverride || fabsf(throttle) >= config::kRcOverride;
  out.steer = InDeadband(steer) ? 0.0f : steer;
  out.throttle = InDeadband(throttle) ? 0.0f : throttle;
  return out;
}

}  // namespace mitt::core
