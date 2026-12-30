// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "hal/steer_pot.h"

#include <Arduino.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/input/pot_sample.h"
#include "core/tick_data.h"

namespace mitt::hal {

void SteerPot::Begin() {
  // Teensy 4 pads hold a weak keeper by default; it biases a high-impedance analog source.
  // INPUT_DISABLE turns the digital input and the keeper off (as bench pot_check).
  pinMode(config::kPinSteerPot, INPUT_DISABLE);
  analogReadResolution(config::kPotAdcBits);
  analogReadAveraging(1);  // core::PotSampleFromReads does the filtering
}

core::AngleSample SteerPot::Read() {
  core::PotReads reads;
  const uint32_t t0 = micros();
  for (uint16_t& r : reads) r = static_cast<uint16_t>(analogRead(config::kPinSteerPot));
  return core::PotSampleFromReads(reads, micros() - t0);
}

}  // namespace mitt::hal
