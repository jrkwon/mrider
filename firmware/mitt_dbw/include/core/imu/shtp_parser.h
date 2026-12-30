// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// ShtpParser (04 §10): the BNO085's SHTP packets and SH-2 input reports, without I2C. Decision
// code: core::ImuSequencer hands it every read and asks it what to read next; it never waits.
//
// SHTP header, 4 B, at the start of EVERY read and every write (SHTP Reference Manual; bench
// imu_check ReadPacket(), SendPacket()):
//   bytes 0-1  length, little-endian, INCLUDING the header. Bit 15 is the continuation flag (this
//              read continues a packet), so the length is the low 15 bits.
//   byte 2     channel             byte 3  sequence number (per channel and direction)
//   - A packet is read as its header alone (4 B: how long it is), then chunks of
//     min(remaining + 4, kImuChunkBytes) bytes. Each chunk starts with a fresh 4 B header, which
//     is dropped (bench imu_check). More than remaining + 4 is never asked for.
//   - Length 0..4: nothing to read. Above config::kImuPacketMaxBytes: a protocol error (a line
//     read as all 0xFF gives 32767), which ImuSequencer turns into FAULT.
//   - Channel 3 (input reports) is decoded AS IT ARRIVES, report by report: a long packet --
//     reports the BNO085 queued while the loop was busy -- keeps its newest reports, and a report
//     cut by a chunk boundary is carried into the next chunk. The other channels keep their first
//     kHeadBytes for ImuSequencer (product ID, feature answers, reset complete).
//   - A chunk header with another channel or without the continuation flag is counted, not
//     judged: the bench never checked it, so whether every BNO085 sets them is for MS17.
//
// SH-2 input report (SH-2 Reference Manual, "Input reports"; CEVA sh2.c, sh2_SensorValue.c):
//   byte 0 report ID, 1 sequence, 2 status (bits 1:0 accuracy 0..3, bits 7:2 delay high 6 bits),
//   3 delay low 8 bits (14-bit delay, 100 us units), then int16 little-endian values with a fixed
//   Q point per report: Game Rotation Vector i, j, k, real Q14; gyroscope Q9 rad/s; accelerometer
//   Q8 m/s^2.
//   - An ID missing from Sh2ReportLength() ends the decoding of that packet: its length is
//     unknown (bench imu_check, CEVA sh2.c). A report cut short by the packet end is dropped.
//   - Sample time (CEVA sh2.c inputReportHdlr): 0xFB base timestamp sets ref = -base, 0xFA rebase
//     adds to ref, and a sensor report was sampled at reference + (ref + delay) x 100 us. SH-2's
//     reference is the host interrupt; this car has no INT line, so it is the packet's header read
//     time. A correction above 0 is taken as 0, one below -config::kImuStampMaxCorrUs is not
//     applied at all (counted): never later than the read, never far before it (04 §10 stamp).
//
// The protocol constants are the part's, not choices, so they live here and not in config (like
// the i-BUS bytes in core/input/ibus_decoder.h). Ported from bench imu_check (ReadPacket,
// SendPacket, ProductId, EnableReport, ParseReports) without its waits; added: the Game Rotation
// Vector, decoding as the chunks arrive, the length check, the sample times.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"

namespace mitt::core {

// One decoded 4 B SHTP header.
struct ShtpHeader {
  uint16_t length = 0;        // whole packet incl. this header, bit 15 removed
  bool continuation = false;  // bit 15: this read continues a packet
  uint8_t channel = 0;
  uint8_t sequence = 0;
};

ShtpHeader DecodeShtpHeader(const uint8_t* h);

// The latest value of one kind of report.
struct Sh2Reading {
  bool valid = false;      // one came since the last ShtpParser::Reset()
  uint64_t sample_us = 0;  // boot time of the sample (header read time + SH-2 correction)
  float v[4] = {};         // x, y, z (and real, for a quaternion), scaled by the Q point
  uint8_t accuracy = 0;    // status bits 1:0
};

// The product ID answer (0xF8): the part is a BNO08x that speaks SH-2 (bench imu_check).
struct Sh2ProductId {
  bool valid = false;
  uint8_t reset_cause = 0;
  uint8_t sw_major = 0;
  uint8_t sw_minor = 0;
  uint32_t part = 0;
  uint32_t build = 0;
  uint16_t patch = 0;
};

class ShtpParser {
 public:
  // SHTP (SHTP Reference Manual; bench imu_check).
  static constexpr uint8_t kHeaderBytes = 4;
  static constexpr uint16_t kLengthMask = 0x7FFF;
  static constexpr uint16_t kContinuationFlag = 0x8000;
  static constexpr uint8_t kChannels = 6;           // 0 command .. 5 gyro-integrated RV
  static constexpr uint8_t kChannelExecutable = 1;  // device -> host: 0x01 reset complete
  static constexpr uint8_t kChannelControl = 2;     // SH-2 control: F9/F8, FD/FC
  static constexpr uint8_t kChannelReports = 3;     // input reports, normal (not wake)
  // SH-2 control and executable messages (SH-2 Reference Manual; CEVA sh2.c).
  static constexpr uint8_t kResetComplete = 0x01;
  static constexpr uint8_t kProductIdRequest = 0xF9;
  static constexpr uint8_t kProductIdResponse = 0xF8;
  static constexpr uint8_t kProductIdResponseBytes = 16;
  static constexpr uint8_t kSetFeature = 0xFD;
  static constexpr uint8_t kGetFeatureResponse = 0xFC;
  static constexpr uint8_t kFeatureBytes = 17;      // Set Feature and Get Feature Response
  static constexpr uint8_t kFeatureIntervalAt = 5;  // report interval [us], LE u32 at 5..8
  static constexpr uint8_t kSetFeatureWriteBytes = kHeaderBytes + kFeatureBytes;  // 21
  static constexpr uint8_t kProductIdWriteBytes = kHeaderBytes + 2;               // 6
  // SH-2 input report IDs (SH-2 Reference Manual; CEVA sh2.c report table).
  static constexpr uint8_t kReportAccelerometer = 0x01;   // m/s^2 incl. gravity, Q8
  static constexpr uint8_t kReportGyroscope = 0x02;       // calibrated, rad/s, Q9
  static constexpr uint8_t kReportMagnetometer = 0x03;    // calibrated, uT, Q4 (skipped)
  static constexpr uint8_t kReportLinearAccel = 0x04;     // Q8 (skipped)
  static constexpr uint8_t kReportRotationVector = 0x05;  // magnetometer-based, Q14 (skipped)
  static constexpr uint8_t kReportGravity = 0x06;         // Q8 (skipped)
  static constexpr uint8_t kReportGameRotation = 0x08;    // Q14, no magnetometer
  static constexpr uint8_t kReportTimestampRebase = 0xFA;
  static constexpr uint8_t kReportBaseTimestamp = 0xFB;
  static constexpr uint8_t kQAccel = 8;
  static constexpr uint8_t kQGyro = 9;
  static constexpr uint8_t kQQuaternion = 14;
  static constexpr uint8_t kValuesAt = 4;         // first int16 of a sensor report
  static constexpr uint32_t kTimeUnitUs = 100;    // delay, base and rebase ticks
  static constexpr uint8_t kReportMaxBytes = 14;  // the longest in Sh2ReportLength()
  static constexpr uint8_t kHeadBytes = 20;       // kept of non-report payloads (F8 16, FC 17)

  // What a header read found.
  enum class Start : uint8_t {
    kEmpty,   // length 0..4: nothing to read now
    kPacket,  // a packet: chunks follow (in_packet())
    kError,   // length above config::kImuPacketMaxBytes: protocol error
  };

  // Drops a packet in progress, the readings and the packet results (INIT, RUN entry). The
  // counters stay.
  void Reset();

  // A header read on its own at boot time read_us, the reference of the packet's sample times.
  Start OnHeader(const uint8_t* h, uint64_t read_us);

  bool in_packet() const { return remaining_ > 0; }

  // The size of the next chunk read: min(remaining + 4, kImuChunkBytes). 0 when not in_packet().
  uint8_t NextReadBytes() const;

  // A chunk of n bytes as read, its own 4 B header first. True when it completes the packet.
  bool OnChunk(const uint8_t* rx, uint8_t n);

  // The packet started by the last OnHeader() (complete once OnChunk() returned true).
  uint8_t channel() const { return channel_; }
  uint16_t payload_bytes() const { return payload_bytes_; }  // the packet's length minus 4
  const uint8_t* head() const { return head_; }              // its first head_bytes() bytes
  uint8_t head_bytes() const { return head_len_; }
  uint8_t orientations() const { return orientations_; }  // orientation reports in it

  // The latest reading of each kind (orientation = config::kImuOrientationReportId).
  const Sh2Reading& orientation() const { return orientation_; }
  const Sh2Reading& gyro() const { return gyro_; }
  const Sh2Reading& accel() const { return accel_; }

  uint32_t unknown_reports() const { return unknown_; }      // decoding of a packet ended
  uint32_t truncated_reports() const { return truncated_; }  // cut by the packet end
  uint32_t stamp_corrections_dropped() const { return stamp_dropped_; }
  uint32_t odd_chunk_headers() const { return odd_chunks_; }

 private:
  void Feed(uint8_t byte);
  void DecodeReport(const uint8_t* r);
  uint64_t SampleUs(const uint8_t* r);

  // Packet in progress.
  uint16_t remaining_ = 0;  // payload bytes still to read
  uint16_t payload_bytes_ = 0;
  uint8_t channel_ = 0;
  uint64_t packet_us_ = 0;  // header read time: the sample time reference
  int64_t ref_ticks_ = 0;   // 0xFB / 0xFA timebase of this packet, 100 us ticks (64 bits: no
                            // overflow from device values, see DecodeReport())
  uint8_t head_[kHeadBytes] = {};
  uint8_t head_len_ = 0;
  uint8_t carry_[kReportMaxBytes] = {};  // the report being assembled (channel 3)
  uint8_t carry_len_ = 0;
  uint8_t carry_need_ = 0;
  bool stop_decoding_ = false;  // an unknown ID: the rest of this packet is not decoded
  uint8_t orientations_ = 0;

  Sh2Reading orientation_;
  Sh2Reading gyro_;
  Sh2Reading accel_;

  uint32_t unknown_ = 0;
  uint32_t truncated_ = 0;
  uint32_t stamp_dropped_ = 0;
  uint32_t odd_chunks_ = 0;
};

// The length of input report `id` in bytes; 0 for an ID this parser does not know (CEVA sh2.c
// report table: 0x01-0x04 and 0x06 are 10, 0x05 is 14, 0x08 is 12, 0xFA and 0xFB are 5).
// 0x03-0x06 are never asked for; they are known only to be skipped (a BNO085 still running
// bench imu_check's features after a Teensy-only reset sends 0x05 and 0x03).
uint8_t Sh2ReportLength(uint8_t id);

// int16 little-endian at p, times 2^-q_point.
float Sh2Fixed(const uint8_t* p, uint8_t q_point);

// Accuracy (status bits 1:0) and the 14-bit delay [100 us] of a sensor report.
uint8_t Sh2Accuracy(const uint8_t* report);
uint16_t Sh2Delay(const uint8_t* report);

// Writes one SHTP packet for the device into out: header (length n + 4, channel, sequence), then
// the n payload bytes. out must hold n + 4 bytes; returns n + 4 (bench imu_check SendPacket()).
uint8_t BuildShtpWrite(uint8_t* out, uint8_t channel, uint8_t sequence, const uint8_t* payload,
                       uint8_t n);

// The product ID request, channel 2, payload F9 00: 6 bytes (bench imu_check ProductId()).
uint8_t BuildProductIdRequest(uint8_t* out, uint8_t sequence);

// Set Feature, channel 2, 17 B payload: FD, report ID, flags 0, change sensitivity 0, report
// interval [us] LE at 5..8, batch interval 0, sensor-specific 0: 21 bytes (bench imu_check
// EnableReport()).
uint8_t BuildSetFeature(uint8_t* out, uint8_t sequence, uint8_t report_id, uint32_t interval_us);

// A channel 2 payload that is the product ID answer (F8, >= 16 B, the first record): decoded
// into *out. False otherwise.
bool DecodeProductId(const uint8_t* payload, uint16_t n, Sh2ProductId* out);

// A channel 2 payload that is a Get Feature Response (FC, >= 17 B): the report ID and the
// interval the BNO085 granted. False otherwise.
bool DecodeFeatureResponse(const uint8_t* payload, uint16_t n, uint8_t* report_id,
                           uint32_t* interval_us);

}  // namespace mitt::core
