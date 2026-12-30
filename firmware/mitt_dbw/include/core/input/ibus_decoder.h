// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// IbusDecoder (04 §4.2 "byte handling"): FlySky i-BUS servo frames from the FS-iA6B, one byte
// at a time (115200 8N1, not inverted, 04-firmware.md §4.5).
//   frame (32 bytes): 0x20 0x40 | 14 channel words, little-endian | checksum, little-endian
//   checksum = 0xFFFF - (sum of bytes 0..29), compared with bytes 30-31
//   - Resync on the header: until 0x20 0x40 is seen, bytes are dropped (a 0x20 where 0x40 was
//     expected may start the next header).
//   - A frame whose checksum does not match is counted as bad and changes no channel.
// The protocol constants are the receiver's, not choices, so they live here and not in config
// (like the AS5600 registers in src/hal/as5600.cpp).
//
// Ported from the teammate code dmd::Ibus: firmware/bench/src/drive_mode_demo.cpp, branch
// origin/firmware/closedloop, commit 1255b270c0d8 (Jeong-dahun, 2026-12-11), read with git show.
// Kept as in dmd::Ibus: a channel value is the low 12 bits of its word (& 0x0FFF), as in bench
// ibus_monitor, whose 2026-11-23 result (128-132 frames/s, 0 bad) was measured with this mask
// (docs/03_validation/01_firmware/02_steering_bench.md). Receivers with more than 14 channels put
// the extra channels in the top nibbles, so the whole word is not a pulse width; the checksum
// guards the whole frame.
// Changes from dmd::Ibus:
//   - Reset() for the fresh-frame rule after an EEPROM write (04 §9.2).
//   - Channels are read 1-based, like the transmitter and config::kRcCh*.

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace mitt::core {

// 0xFFFF minus the sum of bytes 0..29 of a 32-byte frame: what bytes 30-31 must hold.
uint16_t IbusChecksum(const uint8_t* frame);

class IbusDecoder {
 public:
  static constexpr size_t kFrameBytes = 32;
  static constexpr size_t kChannels = 14;
  static constexpr uint8_t kHeaderLength = 0x20;    // byte 0: the frame length, 32
  static constexpr uint8_t kHeaderCommand = 0x40;   // byte 1: the servo-channels command
  static constexpr size_t kChecksumAt = 30;         // bytes 30-31
  static constexpr uint16_t kChannelMask = 0x0FFF;  // the pulse width in a channel word

  // One received byte. True when it completes a frame whose checksum matches; channel() then
  // holds that frame's values.
  bool Feed(uint8_t byte);

  // Drops a partly received frame, so the next frame is assembled from new bytes only (04 §9.2).
  // The counters and the last channel values stay.
  void Reset() { index_ = 0; }

  // Channel value (low 12 bits of the word, us) of the last good frame, ch = 1..14 as on the
  // transmitter; 0 before the first good frame and for a channel number outside 1..14 (both fail
  // any range check).
  uint16_t channel(uint8_t ch) const;

  uint32_t good_frames() const { return good_; }
  uint32_t bad_frames() const { return bad_; }  // checksum mismatches

 private:
  uint8_t buf_[kFrameBytes] = {};
  size_t index_ = 0;  // bytes of the current frame so far
  uint16_t ch_[kChannels] = {};
  uint32_t good_ = 0;
  uint32_t bad_ = 0;
};

}  // namespace mitt::core
