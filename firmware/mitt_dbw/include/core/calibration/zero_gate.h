// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// ZeroGate (04 §9.2): may the zero service save this raw value as c0? The zero is taken with the
// steering motor and the stock ECU unpowered (calibration.md §1.1 step 1 "steering motor
// unpowered (freewheel)").
//
// Decide() accepts only if, checked in this order (the first failing one is the reason):
//   1. E-stop sense PRESSED (gate LOW alone could be STOCK with the parent remote steering)
//   2. the Supervisor in ESTOP-NEUTRAL
//   3. the relay gate LOW
//   4. the steering sensor gives a reading now (AS5600: I2C OK, magnet OK; pot: sensor OK)
//   5. the raw value stable for 0.5 s within the counts of 0.2 deg (through |k|). Raw values, so
//      a first zero without c0 can be judged too.
//   6. when the angle reference latch is set: the end check passes.
// End check: while PRESSED the raw extremes reached by turning the steering by hand are kept,
// since the last magnet, range or rate fault (AngleCheck); both must lie within 0.5 deg of the
// vehicle constants c_L and c_R. It is computed whether or not the latch is set;
// ApplyC0(c0, end_check_ok = true) clears the latch with it (06 §4.4).
// kStoreFailed is the app's: the EEPROM write or the read-back after it failed.
//
// Readings where 04 leaves the detail open (the stricter side):
//   - The stability window counts only while PRESSED and starts over on entering it, so the
//     value judged is the one with the motor unpowered (the press itself may move the wheel).
//   - The window is anchored at its first reading; a reading more than 0.2 deg (max - min) from
//     the others starts it over at that reading. Any sample that is not a reading starts it over.
//   - Differences are wrapped (-2048..2047), so a value near the 0/4095 seam is judged right.
//   - The ends are kept relative to the middle of c_L and c_R, wrapped the same way; the left end
//     is the extreme on c_L's side. They start over on entering PRESSED.
//   - They also start over at every magnet, range or rate fault (AngleCheck's value faults, the
//     ones that can set the angle reference latch). Such a fault may mean the magnet turned on
//     the shaft (04 §4.1), and ends read before it say nothing about where c_L and c_R read now;
//     04 §9.2 says only "while PRESSED", so this is the stricter reading. A faulty sample is not
//     an end. A failed read alone (04 §12 X24) keeps them, as it opens no latch episode either.
// The 04 §4.1 note "a re-zero that moves c0 by more than 0.5 deg: do the end check too" is an
// instruction to the person zeroing; it is not a rejection here (04 §9.2 lists the conditions).

#pragma once

#include <stdint.h>

#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {

enum class ZeroReject : uint8_t {
  kNone = 0,
  kNotPressed,       // E-stop sense is not PRESSED
  kNotEstopNeutral,  // the Supervisor is not in ESTOP-NEUTRAL
  kGateNotLow,       // the relay gate is not LOW
  kNoReading,        // no steering sensor reading now (AS5600: I2C or magnet; pot: rail, spread)
  kNotStable,        // not 0.5 s within 0.2 deg yet
  kEndCheckFailed,   // the reference latch is set and the ends are not within 0.5 deg
  kStoreFailed,      // EEPROM write or read-back failed (set by app::Firmware)
};

// A short reason for the service reply (std_srvs/Trigger message), < 80 characters.
const char* ToText(ZeroReject reason);

struct ZeroDecision {
  bool ok = false;
  ZeroReject reason = ZeroReject::kNone;
  uint16_t raw = 0;           // the c0 to save: the latest reading (valid when ok)
  bool end_check_ok = false;  // both ends within 0.5 deg of c_L and c_R
};

class ZeroGate {
 public:
  // Stores the vehicle constants only (06 §1 rule 7).
  explicit ZeroGate(const VehicleParams& vehicle) : vehicle_(vehicle) {}

  // Every tick, after AngleCheck and EstopSense: the AS5600 sample of the tick (Skipped() when
  // not read) and whether AngleCheck found a magnet, range or rate fault in it
  // (AngleOut::value_fault).
  void Update(const AngleSample& sample, EstopPhase phase, bool value_fault, uint64_t now_us);

  // At a zero request, between ticks.
  ZeroDecision Decide(EstopPhase phase, bool estop_neutral, bool gate_low,
                      bool reference_latched) const;

  bool stable() const { return stable_; }
  bool end_check_ok() const;

 private:
  bool OutsideDeg(int32_t spread_counts, float limit_deg) const;

  const VehicleParams vehicle_;

  bool was_pressed_ = false;

  bool has_reading_ = false;  // the last sample was a reading
  uint16_t raw_ = 0;          // that reading

  bool window_ = false;  // a stability window is open
  uint16_t anchor_raw_ = 0;
  int32_t min_counts_ = 0;  // wrap(raw - anchor) extremes in the window
  int32_t max_counts_ = 0;
  uint64_t window_start_us_ = 0;
  bool stable_ = false;

  bool has_ends_ = false;  // a reading while PRESSED
  int32_t min_end_ = 0;    // wrap(raw - c_mid) extremes while PRESSED
  int32_t max_end_ = 0;
};

}  // namespace mitt::core
