// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// i-BUS frames for the PC tests (06 §7 sim/). The checksum is computed here with its own code
// (a 32-bit sum, then 0xFFFF minus it), never with core::IbusChecksum, so a bug there cannot
// hide in a test that builds its frames with it.
//
// Ported from Frame() in firmware/bench/test/test_drive_mode_demo.cpp, branch
// origin/firmware/closedloop, commit 1255b270c0d8 (Jeong-dahun, 2026-12-11), read with git show.
// Changes: fixed arrays instead of std::vector (06 §1: no dynamic allocation), the four used
// channels set by name (RcSticks), and a byte buffer that plays hal::IbusPort::Drain().
// Header only, like the rest of test/host/sim/.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "core/tick_data.h"

namespace mitt::test {

inline constexpr size_t kIbusFrameBytes = 32;
inline constexpr size_t kIbusChannels = 14;
// FS-iA6B: ~130 frames/s (bench ibus_monitor), ~7.7 ms apart (04 §5.5).
inline constexpr uint32_t kIbusFramePeriodUs = 7700;

// Switch values as the FS-i6X sends them (RC receiver guide).
inline constexpr uint16_t kSwcKillUs = 1000;
inline constexpr uint16_t kSwcManualUs = 1500;
inline constexpr uint16_t kSwcAutoUs = 2000;
inline constexpr uint16_t kSwaOffUs = 1000;  // Layer A: the Teensy drives the MDDS30
inline constexpr uint16_t kSwaOnUs = 2000;   // Layer B: the transmitter drives it

struct IbusFrame {
  uint8_t bytes[kIbusFrameBytes];
};

// A frame of 14 channel words, little-endian, with its checksum.
inline IbusFrame MakeIbusFrame(const uint16_t (&ch)[kIbusChannels]) {
  IbusFrame f{};
  f.bytes[0] = 0x20;
  f.bytes[1] = 0x40;
  for (size_t c = 0; c < kIbusChannels; ++c) {
    f.bytes[2 + 2 * c] = static_cast<uint8_t>(ch[c] & 0xFF);
    f.bytes[3 + 2 * c] = static_cast<uint8_t>(ch[c] >> 8);
  }
  uint32_t sum = 0;
  for (size_t i = 0; i < 30; ++i) sum += f.bytes[i];
  const uint16_t ck = static_cast<uint16_t>(0xFFFF - sum);  // independent of IbusChecksum()
  f.bytes[30] = static_cast<uint8_t>(ck & 0xFF);
  f.bytes[31] = static_cast<uint8_t>(ck >> 8);
  return f;
}

// What the transmitter sends on the four used channels; the others are 1500.
struct RcSticks {
  uint16_t steer_us = 1500;      // CH1
  uint16_t throttle_us = 1500;   // CH2
  uint16_t swa_us = kSwaOffUs;   // CH5, Layer B
  uint16_t swc_us = kSwcKillUs;  // CH6, KILL / MANUAL / AUTO
};

inline IbusFrame MakeIbusFrame(const RcSticks& s) {
  uint16_t ch[kIbusChannels];
  for (size_t c = 0; c < kIbusChannels; ++c) ch[c] = 1500;
  ch[0] = s.steer_us;
  ch[1] = s.throttle_us;
  ch[4] = s.swa_us;
  ch[5] = s.swc_us;
  return MakeIbusFrame(ch);
}

// The bytes of one tick, as hal::IbusPort::Drain() hands them to core. Bytes past the capacity
// are dropped (a test that needs more uses more ticks).
struct IbusBytes {
  static constexpr size_t kCapacity = 64 * kIbusFrameBytes;
  uint8_t data[kCapacity] = {};
  size_t size = 0;

  void AddByte(uint8_t b) {
    if (size < kCapacity) data[size++] = b;
  }
  void Add(const uint8_t* bytes, size_t n) {
    for (size_t i = 0; i < n; ++i) AddByte(bytes[i]);
  }
  void Add(const IbusFrame& f) { Add(f.bytes, kIbusFrameBytes); }
  void Clear() { size = 0; }

  core::ByteSpan Span() const {
    core::ByteSpan s;
    s.data = data;
    s.size = size;
    return s;
  }
};

}  // namespace mitt::test
