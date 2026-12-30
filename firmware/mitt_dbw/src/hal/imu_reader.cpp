// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "hal/imu_reader.h"

#include <stdint.h>

#include "config/mitt_config.h"
#include "core/imu/imu_sequencer.h"
#include "core/types.h"
#include "hal/i2c_bus.h"

namespace mitt::hal {

ImuStepResult ImuReader::Step(uint64_t now_us, uint32_t remaining_us) {
  ImuStepResult result;
  const core::ImuOp op = seq_.Next(now_us, remaining_us);  // time rules first, no I2C
  if (!core::ImuStepFits(op, remaining_us)) return result;
  core::I2cStatus status = core::I2cStatus::kShort;
  switch (op.kind) {
    case core::ImuOpKind::kProbe:
      status = bus_.Probe(op.address);
      break;
    case core::ImuOpKind::kWrite:
      status = bus_.Write(op.address, op.tx, op.bytes);
      break;
    case core::ImuOpKind::kRead:
      // ImuSequencer never asks for more than kImuChunkBytes (ShtpParser::NextReadBytes()); if
      // it did, that is a failure (FAULT), not a read past the buffer.
      if (op.bytes > sizeof(rx_)) {
        result.sample_ready = seq_.Report(core::I2cStatus::kShort, rx_, now_us);
        return result;
      }
      status = bus_.Read(op.address, rx_, op.bytes);
      break;
    case core::ImuOpKind::kNone:
      return result;
  }
  result.bus_used = true;
  result.sample_ready = seq_.Report(status, rx_, now_us);
  return result;
}

}  // namespace mitt::hal
