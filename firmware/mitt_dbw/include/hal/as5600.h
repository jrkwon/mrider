// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// As5600: the superseded steering angle sensor, kept as an option (docs/design/dbw.md §6.2; the
// default is hal::SteerPot). On Wire (pins 18 and 19, 100 kHz, I2cBus).
//   - One read = STATUS and RAW ANGLE in ONE transaction, 3 bytes from register 0x0B (04 §3.1,
//     ~0.6 ms). Stage 0 read the two registers in two transactions, ~0.85-0.9 ms.
//   - It only reads. Judging the value (magnet, calibration, range, rate, reference) is
//     core::AngleCheck's job (04 §4.1), and whether to read at all (the rest after a stuck bus)
//     is asked first with core::DbwLogic::AngleReadAllowed() (06 §5.2).

#pragma once

#include "core/tick_data.h"
#include "hal/i2c_bus.h"

namespace mitt::hal {

class As5600 {
 public:
  explicit As5600(I2cBus& bus) : bus_(bus) {}  // stores the reference only (06 §1 rule 7)

  // Tick step 1 (04 §3). raw and magnet_ok are meaningful only when status is kOk.
  core::AngleSample Read();

 private:
  I2cBus& bus_;
};

}  // namespace mitt::hal
