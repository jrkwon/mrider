// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Watchdog: RTWDOG (WDT3), 250 ms (04 §2 step 1, safety.md §2 row 8 "fed only by a completed
// control-loop iteration").
//   - Begin() is the first thing Firmware::Setup() does, before any output is driven. It reads
//     the reset cause (SRC_SRSR) before it arms the watchdog.
//   - Begin() also points the CPU fault vectors (HardFault, MemManage, BusFault, UsageFault) at a
//     plain hang, so a fault ends like any other hang (src/hal/watchdog.cpp).
//   - Feed() is called only in tick step 7, after a complete tick: never from an interrupt and
//     never once per loop() pass, so a hang anywhere (I2C, micro-ROS, IMU) stops the feeding.
//   - The library has a window: a refresh too soon after the previous one resets the chip (see
//     src/hal/watchdog.cpp). Feed() therefore skips a refresh that would come less than
//     config::kWatchdogMinFeedGapUs after the previous one (or after arming); the next tick
//     feeds. Skipping only makes the watchdog stricter.
//
// <Watchdog_t4.h> is included by src/hal/watchdog.cpp only (06 §1 rule 9): it defines static
// variables and static ISRs at namespace scope (WDT_T4 1910b57, Watchdog_t4.h:47-50,
// Watchdog_t4.tpp:20-23), so every file that includes it gets its own copy.

#pragma once

#include <stdint.h>

namespace mitt::hal {

// Cause of the last reset, the codes of the reset_cause diagnostic (04 §9.3).
enum class ResetCause : uint8_t { kPowerOn = 0, kWatchdog = 1, kOther = 2 };

class Watchdog {
 public:
  void Begin();  // boot step 1 (04 §2)
  void Feed();   // tick step 7 only (04 §3)
  ResetCause reset_cause() const { return reset_cause_; }

 private:
  ResetCause reset_cause_ = ResetCause::kPowerOn;
  uint32_t last_refresh_us_ = 0;  // micros() of the last refresh, or of arming
};

}  // namespace mitt::hal
