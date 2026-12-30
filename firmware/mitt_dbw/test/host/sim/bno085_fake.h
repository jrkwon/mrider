// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// A BNO085 at the other end of hal::I2cBus, for the PC tests of core::ImuSequencer (04 §10). It
// answers the transactions the sequencer asks for (core::ImuOp) the way SHTP over I2C does:
//   - Probe: kOk at its address, kNak elsewhere or when absent.
//   - Read of n bytes: a 4 B header for the packet at the front of its queue (length = the
//     bytes still to send + 4, bit 15 set once the packet has started), then up to n - 4 of
//     those bytes. A header-only read sends no data. Nothing queued: length 0.
//   - Write: recorded as sent. A product ID request (channel 2, F9) queues the F8 answer; a Set
//     Feature (FD) is remembered and answered with a Get Feature Response (FC).
//   - fail_next: the next transaction's result instead (I2C failure injection), once.
// Report packets are built with the helpers below; the test decides when the BNO085 "sends"
// them (Queue()). Header only, like the rest of test/host/sim/.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <deque>
#include <map>
#include <vector>

#include "core/imu/imu_sequencer.h"
#include "core/imu/shtp_parser.h"
#include "core/types.h"

namespace mitt::test {

using Bytes = std::vector<uint8_t>;

// ---- SH-2 report bytes ------------------------------------------------------------------------

inline void PutI16(Bytes& b, int16_t v) {
  b.push_back(static_cast<uint8_t>(v & 0xFF));
  b.push_back(static_cast<uint8_t>((static_cast<uint16_t>(v) >> 8) & 0xFF));
}

inline void PutU32(Bytes& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

// The 4 B head of a sensor report: ID, sequence, status (accuracy | delay high 6 bits), delay low.
inline Bytes ReportHead(uint8_t id, uint8_t accuracy, uint16_t delay_ticks, uint8_t seq = 0) {
  return Bytes{id, seq, static_cast<uint8_t>((accuracy & 0x03) | ((delay_ticks >> 8) << 2)),
               static_cast<uint8_t>(delay_ticks & 0xFF)};
}

// 0xFB base timestamp: base in 100 us ticks.
inline Bytes BaseTimestamp(uint32_t base_ticks) {
  Bytes b{core::ShtpParser::kReportBaseTimestamp};
  PutU32(b, base_ticks);
  return b;
}

inline Bytes Rebase(int32_t ticks) {
  Bytes b{core::ShtpParser::kReportTimestampRebase};
  PutU32(b, static_cast<uint32_t>(ticks));
  return b;
}

// Game Rotation Vector, raw Q14 values (12 B).
inline Bytes Grv(int16_t i, int16_t j, int16_t k, int16_t real, uint8_t accuracy = 3,
                 uint16_t delay_ticks = 0) {
  Bytes b = ReportHead(core::ShtpParser::kReportGameRotation, accuracy, delay_ticks);
  PutI16(b, i);
  PutI16(b, j);
  PutI16(b, k);
  PutI16(b, real);
  return b;
}

inline Bytes GrvLevel() { return Grv(0, 0, 0, 16384); }  // identity quaternion

// A 10 B three-axis report (gyroscope Q9, accelerometer Q8), raw values.
inline Bytes Xyz(uint8_t id, int16_t x, int16_t y, int16_t z, uint8_t accuracy = 3,
                 uint16_t delay_ticks = 0) {
  Bytes b = ReportHead(id, accuracy, delay_ticks);
  PutI16(b, x);
  PutI16(b, y);
  PutI16(b, z);
  return b;
}

inline Bytes Gyro(int16_t x = 0, int16_t y = 0, int16_t z = 0, uint8_t accuracy = 3) {
  return Xyz(core::ShtpParser::kReportGyroscope, x, y, z, accuracy);
}

inline Bytes Accel(int16_t x = 0, int16_t y = 0, int16_t z = 2510, uint8_t accuracy = 3) {
  return Xyz(core::ShtpParser::kReportAccelerometer, x, y, z, accuracy);  // 2510/256 = 9.80
}

inline Bytes Join(std::initializer_list<Bytes> parts) {
  Bytes out;
  for (const Bytes& p : parts) out.insert(out.end(), p.begin(), p.end());
  return out;
}

// One channel 3 packet payload: base timestamp 0, then the given reports.
inline Bytes Reports(std::initializer_list<Bytes> parts) {
  Bytes out = BaseTimestamp(0);
  for (const Bytes& p : parts) out.insert(out.end(), p.begin(), p.end());
  return out;
}

// ---- the device -------------------------------------------------------------------------------

struct FakeBno {
  struct Packet {
    uint8_t channel = 0;
    Bytes payload;
  };

  uint8_t address = 0x4A;
  bool present = true;
  bool answer_product_id = true;
  core::I2cStatus fail_next = core::I2cStatus::kOk;

  std::deque<Packet> queue;
  size_t sent = 0;       // payload bytes of queue.front() already sent
  bool started = false;  // queue.front()'s header went out once
  uint8_t seq_out[core::ShtpParser::kChannels] = {};

  std::vector<Bytes> writes;              // every write as received
  std::map<uint8_t, uint32_t> intervals;  // Set Feature: report ID -> interval [us]
  int transactions = 0;

  void Queue(uint8_t channel, const Bytes& payload) { queue.push_back(Packet{channel, payload}); }

  // What the BNO085 sends after power-up (bench imu_check Drain()): a long advertisement on
  // channel 0 and the reset complete on channel 1.
  void PowerUp() {
    Queue(0, Bytes(276, 0x5A));
    Queue(core::ShtpParser::kChannelExecutable, Bytes{core::ShtpParser::kResetComplete});
  }

  core::I2cStatus Do(const core::ImuOp& op, uint8_t* rx) {
    ++transactions;
    if (fail_next != core::I2cStatus::kOk) {
      const core::I2cStatus st = fail_next;
      fail_next = core::I2cStatus::kOk;
      return st;
    }
    if (!present || op.address != address) return core::I2cStatus::kNak;
    switch (op.kind) {
      case core::ImuOpKind::kProbe:
        return core::I2cStatus::kOk;
      case core::ImuOpKind::kWrite:
        Received(Bytes(op.tx, op.tx + op.bytes));
        return core::I2cStatus::kOk;
      case core::ImuOpKind::kRead:
        Send(rx, op.bytes);
        return core::I2cStatus::kOk;
      case core::ImuOpKind::kNone:
        break;
    }
    return core::I2cStatus::kShort;
  }

 private:
  void Send(uint8_t* rx, uint8_t n) {
    for (uint8_t i = 0; i < n; ++i) rx[i] = 0;
    if (queue.empty()) return;  // length 0: nothing to read
    Packet& p = queue.front();
    const size_t remaining = p.payload.size() - sent;
    const uint16_t length = static_cast<uint16_t>(remaining + 4) | (started ? 0x8000 : 0);
    const uint8_t ch = p.channel;
    rx[0] = static_cast<uint8_t>(length & 0xFF);
    rx[1] = static_cast<uint8_t>(length >> 8);
    rx[2] = ch;
    rx[3] = seq_out[ch];
    size_t data = n > 4 ? n - 4u : 0u;
    if (data > remaining) data = remaining;
    for (size_t i = 0; i < data; ++i) rx[4 + i] = p.payload[sent + i];
    sent += data;
    started = true;
    if (sent == p.payload.size()) {
      queue.pop_front();
      sent = 0;
      started = false;
      ++seq_out[ch];
    }
  }

  void Received(const Bytes& w) {
    writes.push_back(w);
    if (w.size() < 5 || w[2] != core::ShtpParser::kChannelControl) return;
    if (w[4] == core::ShtpParser::kProductIdRequest && answer_product_id) {
      Bytes f8{core::ShtpParser::kProductIdResponse, 0x01, 3, 2};  // reset cause 1, SW 3.2
      PutU32(f8, 10003608);                                        // part
      PutU32(f8, 7);                                               // build
      f8.push_back(0x2A);                                          // patch 42
      f8.push_back(0x00);
      f8.push_back(0);
      f8.push_back(0);
      Queue(core::ShtpParser::kChannelControl, f8);
    } else if (w[4] == core::ShtpParser::kSetFeature && w.size() >= 4 + 17) {
      const uint32_t iv = static_cast<uint32_t>(w[9]) | (static_cast<uint32_t>(w[10]) << 8) |
                          (static_cast<uint32_t>(w[11]) << 16) |
                          (static_cast<uint32_t>(w[12]) << 24);
      intervals[w[5]] = iv;
      Bytes fc(w.begin() + 4, w.end());
      fc[0] = core::ShtpParser::kGetFeatureResponse;
      Queue(core::ShtpParser::kChannelControl, fc);
    }
  }
};

}  // namespace mitt::test
