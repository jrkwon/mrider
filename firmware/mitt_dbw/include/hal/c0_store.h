// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// C0Store: the steering zero c0 in EEPROM (04 §2 step 5, §9.2). It moves the bytes; the record
// format and its check are core/calibration/c0_record, PC-tested. The format is the Stage 0 one
// (06 §8), so the c0 that Stage 0 firmware saved is read as is.
// <EEPROM.h> is included by src/hal/c0_store.cpp only.
//
// Save() writes, and so turns every interrupt off while the flash is programmed (Teensy EEPROM
// emulation, cores/teensy4/eeprom.c: eepromemu_flash_write() and eepromemu_flash_erase_sector()
// disable interrupts and flash_wait() enables them again when the flash is done). Only the zero
// service calls it, and only after core::ZeroGate accepted: E-stop pressed, ESTOP-NEUTRAL, gate
// LOW (04 §9.2). How long (framework-arduinoteensy 1.162.0, Teensy 4.1 = 63 emulation sectors
// of 4 KB in the W25Q64JV flash):
//   - The record is 8 bytes; bytes 0-3 (magic) fall in emulation sector 0, bytes 4-7 (c0, ~c0)
//     in sector 1 (sector = (address / 4) mod 63). EEPROM.put() writes only the bytes that
//     change, so a new zero programs at most 4 two-byte entries, each with interrupts off for
//     one page program: typically ~0.4 ms, at most 3 ms (W25Q64JV datasheet, tPP).
//   - A sector holds 2048 entries. When sector 1 is full, the next byte erases it and rewrites
//     its live bytes (4 here): a sector erase with interrupts off, typically ~45 ms, at most
//     400 ms (W25Q64JV datasheet, tSE). At up to 4 entries per zero that is at most about once
//     in 500 zeros.
//   - The watchdog (WDT3, 250 ms, its own 32 kHz clock) keeps counting meanwhile and is not fed
//     outside tick step 7 (06 §5.2). A typical erase fits; a worst-case one does not, and the
//     watchdog resets the board. That is safe here (04 §9.2): the E-stop is pressed and the gate
//     LOW, and the board boots into ESTOP. A record cut by the reset almost surely fails its
//     check (~c0 no longer matches c0), so the next boot is "not calibrated" (angle_ok false, no
//     arm) and the zero is done again; the service gave no reply, which says the same.
// The consequences for the rest of the firmware (micros() stalls, Serial3 bytes lost, the time
// sync off) are handled by the caller, app::Firmware::OnZeroRequest() (06 §5.5).
//
// Exception to "constructors store values only" (06 §1 rule 7), like QuadEncoder's
// (hal/drive_encoder.h): <EEPROM.h> defines a static EEPROMClass object in every file that
// includes it, and its constructor calls eeprom_initialize(), which scans the 63 flash sectors of
// the EEPROM emulation (framework-arduinoteensy 1.162.0 = teensy@6.0.0, libraries/EEPROM/EEPROM.h
// lines 126 and 206, cores/teensy4/eeprom.c). That runs during static initialisation, before
// setup() and so before the watchdog and the neutral pulses. It only reads flash, so it is
// harmless; a second file that includes <EEPROM.h> would scan again.

#pragma once

#include <stdint.h>

#include <optional>

namespace mitt::hal {

class C0Store {
 public:
  // The stored c0, or nullopt when the record is missing or corrupt: "not calibrated"
  // (angle_ok false), where Stage 0 fell back to 2048 (04 §4.1). A read: interrupts stay on.
  std::optional<uint16_t> Load() const;

  // Writes the record for c0 (Stage 0 format, core::MakeC0Record) and reads it back. False when
  // the write cannot be verified: the record read back differs from the one written, or c0 is
  // not a 12-bit AS5600 value (nothing is written then). Interrupts are off while it writes
  // (see above).
  bool Save(uint16_t c0);
};

}  // namespace mitt::hal
