// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "hal/watchdog.h"

#include <Arduino.h>
#include <Watchdog_t4.h>  // only in this file, see the header
#include <stdint.h>

#include "config/mitt_config.h"

namespace mitt::hal {
namespace {

// The one RTWDOG. With app::Firmware, the only object of ours at file scope (06 §1 rule 3).
WDT_T4<WDT3> g_wdt3;

// CPU faults end like any other hang (04 §5.6 row 8, §8.2): the pins keep their last values and
// the RTWDOG resets within kWatchdogMs. Not the Teensy core's handler (unused_interrupt_vector,
// cores/teensy4/startup.c:624-667, framework-arduinoteensy 1.162.0): it lowers the CPU clock to
// 198 MHz, which takes the FlexPWM4 (IPG) clock from 150 to 99 MHz and stretches the pulses on
// pins 2 and 3 by 150/99 until the reset (1500 us neutral -> ~2273 us, every 30.3 ms). Its crash
// report goes with it; nothing in this firmware reads CrashReport.
void FaultHang() {
  __disable_irq();
  while (true) {
  }
}

}  // namespace

void Watchdog::Begin() {
  // SRC_SRSR flags are sticky (write 1 to clear): clear the ones read, so the next boot sees
  // only the reset that caused it.
  const uint32_t srsr = SRC_SRSR;
  if (srsr & SRC_SRSR_WDOG3_RST_B) {
    reset_cause_ = ResetCause::kWatchdog;
  } else if (srsr & SRC_SRSR_IPP_RESET_B) {
    reset_cause_ = ResetCause::kPowerOn;  // on Teensy 4 a power-up shows as this pin reset
  } else {
    reset_cause_ = ResetCause::kOther;
  }
  SRC_SRSR = srsr;

  WDT_timings_t cfg;
  cfg.timeout = config::kWatchdogMs;  // WDT3 takes MILLISECONDS (32 kHz LPO clock, no prescaler)
  // window = 0 is NOT "no window": the library raises it to its minimum, one LPO count (~31 us),
  // and turns window mode on (Watchdog_t4.tpp:58, 61, 78). A refresh sooner than that after the
  // previous one is "too early" and resets the chip: the reset loop of the 2026-11-23/24 bench
  // sketches (docs/01_development/01_firmware/01_firmware_development.md 7.10 #4). Hence one
  // feed per tick, never per loop() pass, and the guard in Feed().
  cfg.window = 0;
  cfg.callback = nullptr;  // no pre-reset interrupt: a hang must end in a reset, nothing else
  g_wdt3.begin(cfg);
  // After the RTWDOG runs, so a fault always ends in a reset. ARMv7-M exception vectors 3-6:
  // HardFault, MemManage, BusFault, UsageFault (the core points them at its handler at boot).
  for (int v = 3; v <= 6; ++v) _VectorsRam[v] = FaultHang;
  last_refresh_us_ = micros();  // arming starts the window like a refresh
}

void Watchdog::Feed() {
  const uint32_t now_us = micros();
  if (now_us - last_refresh_us_ < config::kWatchdogMinFeedGapUs) return;  // too soon: skip
  g_wdt3.feed();
  last_refresh_us_ = now_us;
}

}  // namespace mitt::hal
