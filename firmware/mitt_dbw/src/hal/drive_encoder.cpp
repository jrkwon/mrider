// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "hal/drive_encoder.h"

#include <QuadEncoder.h>
#include <stdint.h>

#include "config/mitt_config.h"

namespace mitt::hal {

// Pull-up argument 0: none, the signal board has external 10 k (the header).
DriveEncoder::DriveEncoder()
    : enc_(config::kEncoderChannel, config::kPinEncA, config::kPinEncB, 0) {}

void DriveEncoder::Begin() {
  enc_.setInitConfig();
  enc_.init();
}

int32_t DriveEncoder::Read() { return enc_.read(); }

}  // namespace mitt::hal
