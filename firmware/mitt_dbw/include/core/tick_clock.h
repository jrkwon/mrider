// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// TickClock (04 §3, §3.1): when the 4.8 ms tick is due, and the loop timing around it.
//   - The schedule is phase-locked: the next tick is due one period after the previous due
//     time, so jitter in the loop pass does not lower the average rate (~208 Hz).
//   - A tick late by a whole period or more runs once, and the schedule restarts from now: no
//     burst of catch-up ticks (the same as Stage 0 ServiceTick()). That tick is an overrun
//     (loop_overruns, 04 §9.3).
//   - dt is the real time since the previous tick, clamped to 4-50 ms. Controllers and
//     AngleCheck use it instead of the fixed 4.8 ms.
//   - Time is 64-bit: the 32-bit micros() wraps every ~71.6 min (04 §9.1).
//   - It keeps the longest loop pass (loop_max_us) and says how long until the next tick (the
//     IMU step decision, 04 §3.1).
// No Arduino: the caller passes micros(). Tested in test/host/test_tick_clock.cpp.

#pragma once

#include <stdint.h>

#include "config/mitt_config.h"

namespace mitt::core {

class TickClock {
 public:
  // Extends a 32-bit microsecond counter to 64 bits. The result never decreases: a step back
  // smaller than half the 32-bit range is not a wrap, and the last time is kept. Time starts at
  // 0 like micros() at boot, so every call, the first included, must come within 2^31 us
  // (~35.8 min) of the previous one; Setup() and every loop pass do.
  uint64_t Now(uint32_t micros32);

  // True when a tick is due at now_us; then dt_us() holds that tick's dt.
  bool Due(uint64_t now_us);

  // Starts the schedule over at now_us: the next tick is due one full period later, and its dt
  // is the nominal period. Called last in Firmware::Setup() (06 §5.4) and after an EEPROM write
  // stopped the clock (06 §5.5), so neither counts as an overrun. Waiting one full period also
  // keeps the first watchdog feed a whole tick after the watchdog was armed (hal/watchdog.h),
  // as bench pwm_effort_check does.
  void Restart(uint64_t now_us);

  // Real dt of the tick that Due() last accepted, clamped to kDtMinUs..kDtMaxUs.
  uint32_t dt_us() const { return dt_us_; }

  // Time until the next tick is due; 0 when it is due already.
  uint32_t RemainingUs(uint64_t now_us) const;

  // Records the duration of one loop pass (loop_max_us).
  void RecordLoop(uint64_t loop_us);

  uint32_t overruns() const { return overruns_; }
  uint32_t loop_max_us() const { return loop_max_us_; }

 private:
  uint32_t last32_ = 0;  // last micros() value taken
  uint64_t high_ = 0;    // wraps counted so far, times 2^32
  uint64_t next_us_ = 0;
  uint64_t last_tick_us_ = 0;
  bool has_last_tick_ = false;
  uint32_t dt_us_ = config::kTickUs;
  uint32_t overruns_ = 0;
  uint32_t loop_max_us_ = 0;
};

}  // namespace mitt::core
