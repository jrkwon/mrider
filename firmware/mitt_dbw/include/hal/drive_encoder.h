// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// DriveEncoder: the drive wheel's two Hall latches on QDC channel 1, A = pin 0, B = pin 1, x4
// decoded in hardware (04 §7). No internal pull-ups: the signal board has external 10 k (Stage 0
// src/hal.cpp). Read() returns the raw x4 count; the sign (kDriveTicksSign) and the speed are
// core::WheelSpeed's job.
//
// Exception to "constructors store values only" (06 §1 rule 7): the QuadEncoder member is built
// with the global app::Firmware, before setup(), and its constructor already turns the XBAR1
// clock on, routes pins 0 and 1 to the decoder through XBAR (mux and pad settings) and disables
// the counter's roll-over interrupts (framework-arduinoteensy 1.162.0 = teensy@6.0.0,
// libraries/QuadEncoder/QuadEncoder.cpp lines 73-99). It touches these two input pins only, so
// it is harmless; Begin() configures and starts the decoder.

#pragma once

#include <QuadEncoder.h>
#include <stdint.h>

namespace mitt::hal {

class DriveEncoder {
 public:
  DriveEncoder();  // see the exception above

  void Begin();  // boot step 3 (04 §2): decoder configuration, counting from 0

  // Tick step 1 (04 §3): the x4 count since Begin(); wraps as a 32-bit counter.
  int32_t Read();

 private:
  QuadEncoder enc_;
};

}  // namespace mitt::hal
