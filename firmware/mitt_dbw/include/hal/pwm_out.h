// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// PwmOut: the two servo pulse lines to the signal MUX (04 §2 step 2, §8.1).
//   pin 2 steering -> MUX M1 -> MDDS30 RC1,  pin 3 drive -> MUX M2 -> MDDS30 RC2.
// Both pins are FlexPWM4 submodule 2 (A and B), so they share one frame rate.
// A neutral pulse is written as the duty constant kNeutralDuty, never computed from an effort
// (04 §8.1): the MDDS30 learns its stop point from it, so it must be the same count every time.

#pragma once

#include <stdint.h>

#include "config/mitt_config.h"
#include "core/tick_data.h"

namespace mitt::hal {

// Duty count of a pulse of `us` microseconds at kPwmFrameHz and kPwmResolutionBits, rounded.
// Defined for 0 <= us <= one frame.
constexpr uint32_t PulseDutyCounts(double us) {
  return static_cast<uint32_t>(
      us * config::kPwmFrameHz * (1u << config::kPwmResolutionBits) / 1.0e6 + 0.5);
}

class PwmOut {
 public:
  // 1500 us at 50 Hz and 15 bit: 2457.6 -> 2458 counts, ~1500.2 us on the pin (04 §8.1).
  static constexpr uint32_t kNeutralDuty = PulseDutyCounts(config::kPulseNeutralUs);

  // Boot step 2 (04 §2): resolution, frame rate, both lines at the neutral constant, then the
  // pads at weak drive and slow edges (config kPwmPadDse, kPwmPadSpeed). mirror_steer: the
  // vehicle's longer steering pulse turns RIGHT (vehicle_config.h kSteerPulseSign -1), so Write()
  // mirrors the steering pulse around neutral and + effort still turns left.
  void BeginNeutral(bool mirror_steer);

  // Tick step 6, after the relay gate (04 §3). The caller (core::OutputArbiter, 04 §8.1) keeps
  // every non-neutral pulse in kPulseMinUs..kPulseMaxUs.
  void Write(const core::Pulse& steer, const core::Pulse& drive);

 private:
  static uint32_t Duty(const core::Pulse& p);

  bool mirror_steer_ = false;
};

}  // namespace mitt::hal
