// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "hal/pwm_out.h"

#include <Arduino.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/tick_data.h"

namespace mitt::hal {

// The value quoted in the header and in 04 §8.1, checked while the frame is 50 Hz at 15 bit.
static_assert(config::kPwmFrameHz != 50 || config::kPwmResolutionBits != 15 ||
                  PwmOut::kNeutralDuty == 2458,
              "neutral duty at 50 Hz / 15 bit must be 2458 counts");
static_assert(PulseDutyCounts(config::kPulseMaxUs) < (1u << config::kPwmResolutionBits),
              "the longest pulse must fit the PWM resolution");

uint32_t PwmOut::Duty(const core::Pulse& p) {
  if (p.neutral) return kNeutralDuty;
  // Defensive only: OutputArbiter clamps already (04 §8.1). A value outside the range here (or
  // NaN, which fails both tests) is a bug upstream, and the safe answer is neutral.
  if (!(p.us >= config::kPulseMinUs && p.us <= config::kPulseMaxUs)) return kNeutralDuty;
  return PulseDutyCounts(p.us);
}

void PwmOut::BeginNeutral(bool mirror_steer) {
  mirror_steer_ = mirror_steer;
  analogWriteResolution(config::kPwmResolutionBits);
  // Pins 2 and 3 share FlexPWM4 submodule 2, so one call sets both; set each pin anyway, as
  // Stage 0 did, so this does not depend on that sharing.
  analogWriteFrequency(config::kPinPwmSteer, static_cast<float>(config::kPwmFrameHz));
  analogWriteFrequency(config::kPinPwmDrive, static_cast<float>(config::kPwmFrameHz));
  analogWrite(config::kPinPwmSteer, kNeutralDuty);
  analogWrite(config::kPinPwmDrive, kNeutralDuty);
  // Weak drive, slow edges (config kPwmPadDse): the core's reset-value pad couples the edges into
  // Wire1 (the BNO085). analogWrite() sets the pin mux only, never this pad register, so the
  // setting stays for every later Write().
  constexpr uint32_t kPad = IOMUXC_PAD_DSE(config::kPwmPadDse) | IOMUXC_PAD_SPEED(config::kPwmPadSpeed);
  *portControlRegister(config::kPinPwmSteer) = kPad;
  *portControlRegister(config::kPinPwmDrive) = kPad;
}

void PwmOut::Write(const core::Pulse& steer, const core::Pulse& drive) {
  // analogWrite() loads a new width at the start of the next PWM period (04 §8.2); writing the
  // same width again changes nothing on the pin.
  // The steering pulse is mirrored around neutral on a car whose longer pulse turns RIGHT
  // (BeginNeutral's mirror_steer): 1000-2000 us maps onto itself, neutral stays neutral.
  core::Pulse s = steer;
  if (mirror_steer_ && !s.neutral) s.us = 2.0f * config::kPulseNeutralUs - s.us;
  analogWrite(config::kPinPwmSteer, Duty(s));
  analogWrite(config::kPinPwmDrive, Duty(drive));
}

}  // namespace mitt::hal
