// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Ported from dmd::Ibus (origin/firmware/closedloop firmware/bench/src/drive_mode_demo.cpp,
// commit 1255b270c0d8, Jeong-dahun); the changes are listed in core/input/ibus_decoder.h.

#include "core/input/ibus_decoder.h"

#include <stddef.h>
#include <stdint.h>

namespace mitt::core {

uint16_t IbusChecksum(const uint8_t* frame) {
  uint16_t sum = 0xFFFF;
  for (size_t i = 0; i < IbusDecoder::kChecksumAt; ++i) sum = static_cast<uint16_t>(sum - frame[i]);
  return sum;
}

bool IbusDecoder::Feed(uint8_t byte) {
  if (index_ == 0) {
    if (byte == kHeaderLength) buf_[index_++] = byte;
    return false;
  }
  if (index_ == 1) {
    if (byte == kHeaderCommand) {
      buf_[index_++] = byte;
    } else {
      index_ = (byte == kHeaderLength) ? 1 : 0;  // this byte may start the next header
    }
    return false;
  }
  buf_[index_++] = byte;
  if (index_ < kFrameBytes) return false;
  index_ = 0;

  const uint16_t received = static_cast<uint16_t>(buf_[kChecksumAt] | (buf_[kChecksumAt + 1] << 8));
  if (IbusChecksum(buf_) != received) {
    ++bad_;
    return false;
  }
  for (size_t c = 0; c < kChannels; ++c) {
    ch_[c] = static_cast<uint16_t>((buf_[2 + 2 * c] | (buf_[3 + 2 * c] << 8)) & kChannelMask);
  }
  ++good_;
  return true;
}

uint16_t IbusDecoder::channel(uint8_t ch) const {
  if (ch < 1 || ch > kChannels) return 0;
  return ch_[ch - 1];
}

}  // namespace mitt::core
