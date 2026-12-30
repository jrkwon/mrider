// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// ImuReader (04 §10): the BNO085 on Wire1 (SDA1 17, SCL1 16, config::kImuI2cHz), one I2C
// transaction per Step(), one Step() per loop pass (06 §5.1), between ticks.
//   - It decides nothing: core::ImuSequencer says what this step's transaction is (after its
//     time rules), ImuStepFits() whether it fits before the next tick, and I2cBus judges the
//     result (success, kNak, kShort, kBusStuck; the stock Wire1, team 2026-12-19 T4).
//   - Step() never waits: INIT is spread over the loop one transaction per step, so
//     app::Firmware::Setup() only starts Wire1 (04 §2 step 4, 06 §5.4). The bench imu_check's
//     waits (Serial, Drain, ProductId, delay) and its Wire scan on pins 18/19 are not here.
//   - Owns the sequencer (which owns the ShtpParser) and the read buffer, so the decision path
//     runs on the PC with a fake bus (test/host/test_imu.cpp). 06 §4.1's figure has ImuReader own
//     both side by side; the parser sits inside the sequencer instead, for those tests.

#pragma once

#include <stdint.h>

#include "config/mitt_config.h"
#include "core/imu/imu_sequencer.h"
#include "core/tick_data.h"
#include "hal/i2c_bus.h"

namespace mitt::hal {

// What one Step() did.
struct ImuStepResult {
  bool bus_used = false;      // an I2C transaction ran (false: nothing fits, or nothing to do)
  bool sample_ready = false;  // sample() is new: publish it once
};

class ImuReader {
 public:
  explicit ImuReader(I2cBus& bus) : bus_(bus) {}  // stores the reference only (06 §1 rule 7)

  // One step at now_us with remaining_us left before the next tick (TickClock::RemainingUs):
  // the sequencer's time rules always, then its transaction (a chunk cut to the time left) only
  // if it fits (04 §3.1).
  ImuStepResult Step(uint64_t now_us, uint32_t remaining_us);

  const core::ImuSample& sample() const { return seq_.sample(); }
  core::ImuState state() const { return seq_.state(); }         // imu_state (04 §9.3, P0)
  uint8_t accuracy() const { return seq_.accuracy(); }          // imu_accuracy (04 §9.3, P0)
  const core::ImuSequencer& sequencer() const { return seq_; }  // counters, product ID

 private:
  I2cBus& bus_;
  core::ImuSequencer seq_;
  uint8_t rx_[config::kImuChunkBytes] = {};
};

}  // namespace mitt::hal
