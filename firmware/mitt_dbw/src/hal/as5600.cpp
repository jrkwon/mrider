// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "hal/as5600.h"

#include <stdint.h>

#include "config/mitt_config.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "hal/i2c_bus.h"

namespace mitt::hal {
namespace {

// The part's own protocol (ams AS5600 datasheet, register map), the same values as Stage 0
// src/hal.cpp and bench as5600_check. Reads auto-increment the address pointer, so 3 bytes from
// STATUS are STATUS, RAW ANGLE high, RAW ANGLE low.
constexpr uint8_t kRegStatus = 0x0B;
constexpr uint8_t kReadBytes = 3;
constexpr uint8_t kStatusMd = 0x20;     // magnet detected
constexpr uint8_t kStatusMl = 0x10;     // magnet too weak
constexpr uint8_t kStatusMh = 0x08;     // magnet too strong
constexpr uint8_t kRawHighMask = 0x0F;  // RAW ANGLE is 12 bits: 0..4095

}  // namespace

core::AngleSample As5600::Read() {
  uint8_t b[kReadBytes] = {0, 0, 0};
  core::AngleSample s;
  s.status = bus_.ReadRegister(config::kAs5600Address, kRegStatus, b, kReadBytes);
  s.read_us = bus_.last_took_us();
  if (s.status == core::I2cStatus::kOk) {
    // The Stage 0 meaning of a good magnet: detected, neither too weak nor too strong.
    s.magnet_ok = (b[0] & kStatusMd) != 0 && (b[0] & (kStatusMl | kStatusMh)) == 0;
    s.raw = static_cast<uint16_t>(((b[1] & kRawHighMask) << 8) | b[2]);
  }
  return s;
}

}  // namespace mitt::hal
