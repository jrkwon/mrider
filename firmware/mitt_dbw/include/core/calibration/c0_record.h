// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// C0Record: the steering zero as stored in EEPROM (04 §2 step 5, §4.1), and its check.
// The format is the Stage 0 one, unchanged (06 §8), so stage 2 reads the c0 that Stage 0 firmware
// saved:
//   address config::kC0RecordAddress: { uint32 magic = "MDZ0", uint16 c0, uint16 check = ~c0 }
// What changed: a missing or corrupt record is "not calibrated" (angle_ok false, 04 §2), where
// Stage 0 fell back to c0 = 2048 and ran on an arbitrary centre.
// hal::C0Store moves the bytes; the format and the check live here, PC-tested.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <optional>

namespace mitt::core {

// Byte layout of Stage 0 src/calibration.cpp `Record`: no padding, little-endian on the Teensy.
struct C0Record {
  uint32_t magic;
  uint16_t c0;
  uint16_t check;  // ~c0, so a half-written record is rejected
};
static_assert(sizeof(C0Record) == 8, "C0Record must keep the Stage 0 size");
static_assert(offsetof(C0Record, c0) == 4 && offsetof(C0Record, check) == 6,
              "C0Record must keep the Stage 0 layout");

// The record for a zero; c0 must be < config::kAs5600Counts.
C0Record MakeC0Record(uint16_t c0);

// The stored zero, or nullopt when the record is missing or corrupt (wrong magic, check that is
// not ~c0, c0 outside 0..4095): "not calibrated".
std::optional<uint16_t> ParseC0Record(const C0Record& record);

}  // namespace mitt::core
