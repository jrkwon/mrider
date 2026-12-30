// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// SteerPot: the steering angle from a single-turn potentiometer on pin 18 (A4), the team's
// replacement for the AS5600 (team [POLICY] 2026-12-19, config::SteerSensor::kPot; the fallback
// of docs/design/dbw.md §6). Wiring, as bench pot_check: pot VCC -> STRP 3.3 V, GND -> STRP GND,
// OUT -> STRS SDA -> pin 18, with R2 (the 4.7 kOhm SDA pull-up) cut on the signal board. The pot
// shares the 3.3 V rail the ADC uses as its reference, so the reading is a ratio and rail drift
// cancels.
//   - Begin(): pin 18 INPUT_DISABLE (no digital input and no pad keeper biasing the wiper), the
//     ADC at 12 bits without hardware averaging. The ADC settings are global; nothing else in this
//     firmware reads an analog pin.
//   - Read(): config::kPotReadsPerSample reads, judged by core::PotSampleFromReads. The same
//     core::AngleSample as hal::As5600::Read(), so the tick and every decision after it do not
//     depend on the sensor.
// It never touches Wire. app::Firmware starts either this or the AS5600's I2cBus, never both:
// Wire.begin() would take pin 18 as SDA and drive it against the wiper.

#pragma once

#include "core/tick_data.h"

namespace mitt::hal {

class SteerPot {
 public:
  void Begin();  // boot step 3 (04 §2)

  // Tick step 1 (04 §3).
  core::AngleSample Read();
};

}  // namespace mitt::hal
