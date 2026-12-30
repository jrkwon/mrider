// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "hal/c0_store.h"

#include <EEPROM.h>  // only in this file
#include <stdint.h>

#include <optional>

#include "config/mitt_config.h"
#include "core/calibration/c0_record.h"

namespace mitt::hal {

std::optional<uint16_t> C0Store::Load() const {
  core::C0Record record{};
  EEPROM.get(config::kC0RecordAddress, record);  // a read: no flash write, interrupts stay on
  return core::ParseC0Record(record);
}

bool C0Store::Save(uint16_t c0) {
  if (c0 >= config::kAs5600Counts) return false;  // MakeC0Record() takes 12-bit values only
  const core::C0Record record = core::MakeC0Record(c0);
  // put() updates byte by byte and skips the bytes that already hold their value, as Stage 0
  // SaveC0() did; every byte it does write is a flash program with interrupts off (header).
  EEPROM.put(config::kC0RecordAddress, record);
  core::C0Record back{};
  EEPROM.get(config::kC0RecordAddress, back);  // read back from flash
  return back.magic == record.magic && back.c0 == record.c0 && back.check == record.check;
}

}  // namespace mitt::hal
