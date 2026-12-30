// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Ported from bench imu_check (firmware/bench/src/imu_check.cpp: ReadPacket, SendPacket,
// ProductId, EnableReport, ParseReports) without its waits; the changes are listed in
// core/imu/shtp_parser.h.

#include "core/imu/shtp_parser.h"

#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"

namespace mitt::core {
namespace {

uint16_t U16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

uint32_t U32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

void PutU32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

static_assert(ShtpParser::kHeaderBytes < config::kImuChunkBytes,
              "a chunk must carry data after its own header");
// Both quaternion reports carry i, j, k, real as Q14 at bytes 4..11.
static_assert(config::kImuOrientationReportId == ShtpParser::kReportGameRotation ||
                  config::kImuOrientationReportId == ShtpParser::kReportRotationVector,
              "the orientation report must be a rotation vector (T2)");

}  // namespace

ShtpHeader DecodeShtpHeader(const uint8_t* h) {
  const uint16_t raw = U16(h);
  ShtpHeader out;
  out.length = static_cast<uint16_t>(raw & ShtpParser::kLengthMask);
  out.continuation = (raw & ShtpParser::kContinuationFlag) != 0;
  out.channel = h[2];
  out.sequence = h[3];
  return out;
}

uint8_t Sh2ReportLength(uint8_t id) {
  switch (id) {
    case ShtpParser::kReportAccelerometer:
    case ShtpParser::kReportGyroscope:
    case ShtpParser::kReportMagnetometer:
    case ShtpParser::kReportLinearAccel:
    case ShtpParser::kReportGravity:
      return 10;
    case ShtpParser::kReportRotationVector:
      return 14;
    case ShtpParser::kReportGameRotation:
      return 12;
    case ShtpParser::kReportTimestampRebase:
    case ShtpParser::kReportBaseTimestamp:
      return 5;
    default:
      return 0;
  }
}

float Sh2Fixed(const uint8_t* p, uint8_t q_point) {
  const int16_t raw = static_cast<int16_t>(U16(p));
  return static_cast<float>(raw) / static_cast<float>(1u << q_point);
}

uint8_t Sh2Accuracy(const uint8_t* report) { return report[2] & 0x03; }

uint16_t Sh2Delay(const uint8_t* report) {
  return static_cast<uint16_t>(((report[2] & 0xFC) << 6) | report[3]);  // CEVA sh2.c
}

uint8_t BuildShtpWrite(uint8_t* out, uint8_t channel, uint8_t sequence, const uint8_t* payload,
                       uint8_t n) {
  const uint8_t total = static_cast<uint8_t>(n + ShtpParser::kHeaderBytes);
  out[0] = total;  // n + 4 <= 255: the high byte and the continuation flag are 0
  out[1] = 0;
  out[2] = channel;
  out[3] = sequence;
  for (uint8_t i = 0; i < n; ++i) out[ShtpParser::kHeaderBytes + i] = payload[i];
  return total;
}

uint8_t BuildProductIdRequest(uint8_t* out, uint8_t sequence) {
  const uint8_t req[2] = {ShtpParser::kProductIdRequest, 0x00};
  return BuildShtpWrite(out, ShtpParser::kChannelControl, sequence, req, sizeof(req));
}

uint8_t BuildSetFeature(uint8_t* out, uint8_t sequence, uint8_t report_id, uint32_t interval_us) {
  uint8_t f[ShtpParser::kFeatureBytes] = {};
  f[0] = ShtpParser::kSetFeature;
  f[1] = report_id;
  PutU32(&f[ShtpParser::kFeatureIntervalAt], interval_us);
  return BuildShtpWrite(out, ShtpParser::kChannelControl, sequence, f, sizeof(f));
}

bool DecodeProductId(const uint8_t* payload, uint16_t n, Sh2ProductId* out) {
  if (n < ShtpParser::kProductIdResponseBytes || payload[0] != ShtpParser::kProductIdResponse) {
    return false;
  }
  out->valid = true;
  out->reset_cause = payload[1];
  out->sw_major = payload[2];
  out->sw_minor = payload[3];
  out->part = U32(&payload[4]);
  out->build = U32(&payload[8]);
  out->patch = U16(&payload[12]);
  return true;
}

bool DecodeFeatureResponse(const uint8_t* payload, uint16_t n, uint8_t* report_id,
                           uint32_t* interval_us) {
  if (n < ShtpParser::kFeatureBytes || payload[0] != ShtpParser::kGetFeatureResponse) return false;
  *report_id = payload[1];
  *interval_us = U32(&payload[ShtpParser::kFeatureIntervalAt]);
  return true;
}

void ShtpParser::Reset() {
  remaining_ = 0;
  payload_bytes_ = 0;
  channel_ = 0;
  head_len_ = 0;
  carry_len_ = 0;
  carry_need_ = 0;
  stop_decoding_ = false;
  orientations_ = 0;
  orientation_ = Sh2Reading{};
  gyro_ = Sh2Reading{};
  accel_ = Sh2Reading{};
}

ShtpParser::Start ShtpParser::OnHeader(const uint8_t* h, uint64_t read_us) {
  const ShtpHeader hdr = DecodeShtpHeader(h);
  remaining_ = 0;
  if (hdr.length > config::kImuPacketMaxBytes) return Start::kError;
  if (hdr.length <= kHeaderBytes) return Start::kEmpty;
  remaining_ = static_cast<uint16_t>(hdr.length - kHeaderBytes);
  payload_bytes_ = remaining_;
  channel_ = hdr.channel;
  packet_us_ = read_us;
  ref_ticks_ = 0;  // a timebase holds for its own packet only (CEVA sh2.c)
  head_len_ = 0;
  carry_len_ = 0;
  carry_need_ = 0;
  stop_decoding_ = false;
  orientations_ = 0;
  return Start::kPacket;
}

uint8_t ShtpParser::NextReadBytes() const {
  if (remaining_ == 0) return 0;
  const uint32_t want = uint32_t{remaining_} + kHeaderBytes;
  return want > config::kImuChunkBytes ? config::kImuChunkBytes : static_cast<uint8_t>(want);
}

bool ShtpParser::OnChunk(const uint8_t* rx, uint8_t n) {
  if (remaining_ == 0) return false;
  if (n <= kHeaderBytes) return false;  // no data: never asked for (NextReadBytes() >= 5)
  const ShtpHeader hdr = DecodeShtpHeader(rx);
  if (!hdr.continuation || hdr.channel != channel_) ++odd_chunks_;
  uint16_t data = static_cast<uint16_t>(n - kHeaderBytes);
  if (data > remaining_) data = remaining_;
  for (uint16_t i = 0; i < data; ++i) {
    const uint8_t b = rx[kHeaderBytes + i];
    if (head_len_ < kHeadBytes) head_[head_len_++] = b;
    if (channel_ == kChannelReports) Feed(b);
  }
  remaining_ = static_cast<uint16_t>(remaining_ - data);
  if (remaining_ > 0) return false;
  if (carry_len_ > 0) ++truncated_;  // a report cut by the packet end: dropped
  carry_len_ = 0;
  return true;
}

void ShtpParser::Feed(uint8_t byte) {
  if (stop_decoding_) return;
  if (carry_len_ == 0) {
    carry_need_ = Sh2ReportLength(byte);
    if (carry_need_ == 0 || carry_need_ > kReportMaxBytes) {
      ++unknown_;
      stop_decoding_ = true;  // its length is unknown: nothing after it can be found
      return;
    }
  }
  carry_[carry_len_++] = byte;
  if (carry_len_ < carry_need_) return;
  DecodeReport(carry_);
  carry_len_ = 0;
}

uint64_t ShtpParser::SampleUs(const uint8_t* r) {
  const int64_t corr_us = (ref_ticks_ + Sh2Delay(r)) * int64_t{kTimeUnitUs};
  if (corr_us >= 0) return packet_us_;  // never later than the read
  const uint64_t back_us = static_cast<uint64_t>(-corr_us);
  if (back_us > config::kImuStampMaxCorrUs || back_us > packet_us_) {
    ++stamp_dropped_;
    return packet_us_;
  }
  return packet_us_ - back_us;
}

void ShtpParser::DecodeReport(const uint8_t* r) {
  const uint8_t id = r[0];
  // Both deltas are read as 32-bit two's complement, then widened to 64 bits BEFORE negating or
  // adding: they come from the device, and -INT32_MIN or a sum of rebases must not overflow
  // (undefined in C++). A value that far off lands outside -kImuStampMaxCorrUs..0 and is not
  // applied (SampleUs()).
  if (id == kReportBaseTimestamp) {
    ref_ticks_ = -int64_t{static_cast<int32_t>(U32(&r[1]))};
    return;
  }
  if (id == kReportTimestampRebase) {
    ref_ticks_ += int64_t{static_cast<int32_t>(U32(&r[1]))};
    return;
  }
  Sh2Reading* reading = nullptr;
  uint8_t q_point = 0;
  uint8_t values = 3;
  if (id == config::kImuOrientationReportId) {
    reading = &orientation_;
    q_point = kQQuaternion;
    values = 4;
    if (orientations_ < UINT8_MAX) ++orientations_;
  } else if (id == kReportGyroscope) {
    reading = &gyro_;
    q_point = kQGyro;
  } else if (id == kReportAccelerometer) {
    reading = &accel_;
    q_point = kQAccel;
  } else {
    return;  // a known report this firmware does not use: skipped by its length
  }
  for (uint8_t i = 0; i < values; ++i) reading->v[i] = Sh2Fixed(&r[kValuesAt + 2 * i], q_point);
  reading->accuracy = Sh2Accuracy(r);
  reading->sample_us = SampleUs(r);
  reading->valid = true;
}

}  // namespace mitt::core
