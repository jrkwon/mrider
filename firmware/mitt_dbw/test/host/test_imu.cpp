// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// IMU decisions (04 §10, 06 §7): ShtpParser (SHTP headers and chunks, SH-2 reports, Q points,
// sample times, the bytes written) and ImuSequencer (INIT one transaction per step, the publish
// rule, FAULT, the INIT bound and the 1 s retry, step times and chunk sizes against the time
// left), driven through a fake BNO085 (sim/bno085_fake.h) the way hal::ImuReader::Step() drives
// the real one. Last, a loop with the app's rule (one IMU step per loop pass) and a cost model,
// for the /imu/data rate at 100 kHz.
//   ./test/host/run_host_tests.sh

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include <vector>

#include "check.h"
#include "config/mitt_config.h"
#include "core/imu/imu_sequencer.h"
#include "core/imu/shtp_parser.h"
#include "core/link/stamp_clock.h"
#include "core/tick_clock.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "sim/bno085_fake.h"

namespace {

using mitt::core::BuildProductIdRequest;
using mitt::core::BuildSetFeature;
using mitt::core::DecodeFeatureResponse;
using mitt::core::DecodeProductId;
using mitt::core::DecodeShtpHeader;
using mitt::core::I2cStatus;
using mitt::core::ImuBitNs;
using mitt::core::ImuMaxBytesThatFit;
using mitt::core::ImuOp;
using mitt::core::ImuOpKind;
using mitt::core::ImuSequencer;
using mitt::core::ImuState;
using mitt::core::ImuStepFits;
using mitt::core::ImuStepWorstUs;
using mitt::core::Sh2Accuracy;
using mitt::core::Sh2Delay;
using mitt::core::Sh2Fixed;
using mitt::core::Sh2ProductId;
using mitt::core::ShtpHeader;
using mitt::core::ShtpParser;
using mitt::core::StampClock;
using mitt::core::StampTopic;
using mitt::core::TickClock;
using mitt::test::Accel;
using mitt::test::BaseTimestamp;
using mitt::test::Bytes;
using mitt::test::FakeBno;
using mitt::test::Grv;
using mitt::test::GrvLevel;
using mitt::test::Gyro;
using mitt::test::Join;
using mitt::test::Rebase;
using mitt::test::Reports;
using mitt::test::Xyz;
namespace config = mitt::config;

constexpr uint64_t kMs = 1000;
using Phase = ImuSequencer::Phase;

bool Near(float a, float b, float tol = 1e-4f) { return fabsf(a - b) <= tol; }

// ---- ShtpParser fed by hand -------------------------------------------------------------------

// The header bytes the BNO085 sends before `remaining` payload bytes of a packet on `channel`.
Bytes Header(uint16_t remaining, uint8_t channel, bool continuation, uint8_t seq = 0) {
  const uint16_t length = static_cast<uint16_t>(remaining + 4) | (continuation ? 0x8000 : 0);
  return Bytes{static_cast<uint8_t>(length & 0xFF), static_cast<uint8_t>(length >> 8), channel,
               seq};
}

// Feeds a whole packet to the parser as ImuSequencer reads it: header alone at read_us, then
// chunks of NextReadBytes(). Returns the chunk sizes read.
std::vector<uint8_t> FeedPacket(ShtpParser& p, uint8_t channel, const Bytes& payload,
                                uint64_t read_us = 1000 * kMs) {
  std::vector<uint8_t> sizes;
  const Bytes h = Header(static_cast<uint16_t>(payload.size()), channel, false);
  CHECK(p.OnHeader(h.data(), read_us) == ShtpParser::Start::kPacket);
  size_t sent = 0;
  for (int guard = 0; guard < 100 && p.in_packet(); ++guard) {
    const uint8_t n = p.NextReadBytes();
    sizes.push_back(n);
    Bytes rx = Header(static_cast<uint16_t>(payload.size() - sent), channel, true);
    for (uint8_t i = 4; i < n; ++i) rx.push_back(payload[sent++]);
    const bool done = p.OnChunk(rx.data(), n);
    CHECK(done == !p.in_packet());
  }
  CHECK(sent == payload.size());
  return sizes;
}

void test_header_length_continuation_channel_sequence() {
  const uint8_t a[4] = {0x29, 0x80, 0x03, 0x07};
  const ShtpHeader h = DecodeShtpHeader(a);
  CHECK(h.length == 41);  // the continuation bit is not part of the length
  CHECK(h.continuation);
  CHECK(h.channel == 3);
  CHECK(h.sequence == 7);
  const uint8_t b[4] = {0x15, 0x01, 0x02, 0xFF};
  const ShtpHeader g = DecodeShtpHeader(b);
  CHECK(g.length == 0x0115);
  CHECK(!g.continuation);
  CHECK(g.channel == 2);
  CHECK(g.sequence == 0xFF);
}

void test_header_empty_too_long_and_all_ones() {
  ShtpParser p;
  const uint8_t zero[4] = {0, 0, 0, 0};
  CHECK(p.OnHeader(zero, 0) == ShtpParser::Start::kEmpty);
  CHECK(!p.in_packet());
  const uint8_t four[4] = {4, 0, 3, 0};  // a header and nothing else
  CHECK(p.OnHeader(four, 0) == ShtpParser::Start::kEmpty);
  const uint8_t ones[4] = {0xFF, 0xFF, 0xFF, 0xFF};  // SDA1 floating high: 32767
  CHECK(p.OnHeader(ones, 0) == ShtpParser::Start::kError);
  CHECK(!p.in_packet());
  const Bytes over = Header(config::kImuPacketMaxBytes - 4 + 1, 3, false);
  CHECK(p.OnHeader(over.data(), 0) == ShtpParser::Start::kError);
  const Bytes max = Header(config::kImuPacketMaxBytes - 4, 0, false);
  CHECK(p.OnHeader(max.data(), 0) == ShtpParser::Start::kPacket);
  CHECK(p.payload_bytes() == config::kImuPacketMaxBytes - 4);
}

void test_a_41_byte_packet_is_read_as_header_32_and_13() {
  ShtpParser p;
  const Bytes payload = Reports({GrvLevel(), Gyro(), Accel()});  // 5 + 12 + 10 + 10 = 37
  CHECK(payload.size() + 4 == 41);
  const std::vector<uint8_t> sizes = FeedPacket(p, 3, payload);
  CHECK(sizes.size() == 2);
  CHECK(sizes[0] == 32);
  CHECK(sizes[1] == 13);  // 04 §10 table: header + 32 B + 13 B
}

void test_reports_cut_by_a_chunk_boundary_are_carried_over() {
  ShtpParser p;
  // The first chunk carries 28 data bytes: base 5 + GRV 12 + gyro 10 = 27 and ONE byte of the
  // accel report, whose other 9 bytes come in the second chunk.
  const Bytes payload =
      Reports({Grv(100, -200, 300, 16000, 2), Gyro(512, -512, 1024, 1), Accel(-256, 128, 2510, 3)});
  FeedPacket(p, 3, payload);
  CHECK(p.accel().valid);
  CHECK(Near(p.accel().v[0], -1.0f));
  CHECK(Near(p.accel().v[1], 0.5f));
  CHECK(Near(p.accel().v[2], 2510.0f / 256.0f));
  CHECK(p.accel().accuracy == 3);
  CHECK(p.truncated_reports() == 0);
  CHECK(p.unknown_reports() == 0);
}

void test_q_points_and_accuracy() {
  ShtpParser p;
  FeedPacket(p, 3, Reports({Grv(0, 0, 11585, 11585, 2), Gyro(512, -512, 256, 1), Accel()}));
  CHECK(p.orientation().valid);
  CHECK(Near(p.orientation().v[0], 0.0f));
  CHECK(Near(p.orientation().v[2], 11585.0f / 16384.0f));  // Q14: 90 deg about z
  CHECK(Near(p.orientation().v[3], 0.70709f));
  CHECK(p.orientation().accuracy == 2);
  CHECK(Near(p.gyro().v[0], 1.0f));  // Q9: 512 = 1 rad/s
  CHECK(Near(p.gyro().v[1], -1.0f));
  CHECK(Near(p.gyro().v[2], 0.5f));
  CHECK(p.gyro().accuracy == 1);
  CHECK(Near(p.accel().v[2], 9.8047f));  // Q8: 2510 / 256
  const uint8_t raw[2] = {0x00, 0x80};   // int16 -32768
  CHECK(Near(Sh2Fixed(raw, 14), -2.0f));
}

void test_status_byte_gives_accuracy_and_a_14_bit_delay() {
  const uint8_t all[4] = {0x08, 0, 0xFF, 0xFF};
  CHECK(Sh2Accuracy(all) == 3);
  CHECK(Sh2Delay(all) == 0x3FFF);  // 14 bits
  const uint8_t some[4] = {0x08, 0, 0x05, 0x10};
  CHECK(Sh2Accuracy(some) == 1);
  CHECK(Sh2Delay(some) == (1 << 8) + 0x10);  // bits 7:2 = 1 -> 256
}

void test_unknown_id_stops_decoding_the_packet() {
  ShtpParser p;
  const Bytes payload = Join({BaseTimestamp(0), Gyro(512), Bytes{0x7F, 1, 2, 3, 4, 5}, GrvLevel()});
  FeedPacket(p, 3, payload);
  CHECK(p.gyro().valid);          // before the unknown ID
  CHECK(!p.orientation().valid);  // after it: not found
  CHECK(p.orientations() == 0);
  CHECK(p.unknown_reports() == 1);
}

void test_a_report_cut_by_the_packet_end_is_dropped() {
  ShtpParser p;
  Bytes payload = Reports({Gyro(512)});
  const Bytes grv = GrvLevel();
  payload.insert(payload.end(), grv.begin(), grv.begin() + 6);  // half a GRV
  FeedPacket(p, 3, payload);
  CHECK(p.gyro().valid);
  CHECK(!p.orientation().valid);
  CHECK(p.truncated_reports() == 1);
}

void test_known_unused_reports_are_skipped_by_length() {
  ShtpParser p;
  // A BNO085 still running bench imu_check's features: rotation vector (14 B), magnetometer.
  Bytes rv = Xyz(0x05, 1, 2, 3);
  for (int i = 0; i < 4; ++i) rv.push_back(0);
  FeedPacket(p, 3, Reports({rv, Xyz(0x03, 1, 2, 3), Gyro(256)}));
  CHECK(p.unknown_reports() == 0);
  CHECK(!p.orientation().valid);  // 0x05 is not the orientation report (T2: 0x08)
  CHECK(p.gyro().valid);
  CHECK(Near(p.gyro().v[0], 0.5f));
}

void test_other_channels_are_not_decoded_but_keep_their_head() {
  ShtpParser p;
  FeedPacket(p, 2, Reports({Gyro(512)}));
  CHECK(!p.gyro().valid);
  CHECK(p.channel() == 2);
  CHECK(p.head_bytes() == 15);
  CHECK(p.head()[0] == ShtpParser::kReportBaseTimestamp);
}

void test_two_orientations_in_one_packet_the_last_counts() {
  ShtpParser p;
  FeedPacket(p, 3, Reports({Grv(0, 0, 0, 16384), Gyro(), Grv(0, 0, 11585, 11585), Gyro()}));
  CHECK(p.orientations() == 2);
  CHECK(Near(p.orientation().v[2], 11585.0f / 16384.0f));
}

void test_sample_time_from_base_rebase_and_delay() {
  const uint64_t t = 5000 * kMs;
  ShtpParser p;
  // base 50 ticks (5 ms), delay 10 ticks (1 ms): sampled 4 ms before the reference.
  FeedPacket(p, 3, Join({BaseTimestamp(50), Grv(0, 0, 0, 16384, 3, 10)}), t);
  CHECK(p.orientation().sample_us == t - 4000);
  // A rebase of +20 ticks in the same packet: ref -30 + delay 10 -> 2 ms before.
  FeedPacket(p, 3, Join({BaseTimestamp(50), Rebase(20), Grv(0, 0, 0, 16384, 3, 10)}), t);
  CHECK(p.orientation().sample_us == t - 2000);
  // No base timestamp: ref 0, a positive correction is never applied (never after the read).
  FeedPacket(p, 3, Grv(0, 0, 0, 16384, 3, 10), t);
  CHECK(p.orientation().sample_us == t);
  CHECK(p.stamp_corrections_dropped() == 0);
  // 21 ms before: beyond kImuStampMaxCorrUs, not applied and counted.
  FeedPacket(p, 3, Join({BaseTimestamp(210), Grv(0, 0, 0, 16384, 3, 0)}), t);
  CHECK(p.orientation().sample_us == t);
  CHECK(p.stamp_corrections_dropped() == 1);
  // Exactly the limit is applied.
  FeedPacket(p, 3, Join({BaseTimestamp(200), Grv(0, 0, 0, 16384, 3, 0)}), t);
  CHECK(p.orientation().sample_us == t - config::kImuStampMaxCorrUs);
}

// Four different quaternion values and three different gyro and accel values, each ID with its
// own Q point: a swapped or mis-scaled axis fails here (the EKF uses the yaw of the orientation
// and angular_velocity.z).
Bytes AllAxesPacket() {
  return Reports({Grv(1000, -2000, 3000, 15000), Gyro(100, -200, 300), Accel(-400, 500, 2600)});
}

void test_every_axis_is_decoded_in_its_place() {
  ShtpParser p;
  FeedPacket(p, 3, AllAxesPacket());
  CHECK(Near(p.orientation().v[0], 1000.0f / 16384.0f));  // i
  CHECK(Near(p.orientation().v[1], -2000.0f / 16384.0f));  // j
  CHECK(Near(p.orientation().v[2], 3000.0f / 16384.0f));   // k
  CHECK(Near(p.orientation().v[3], 15000.0f / 16384.0f));  // real
  CHECK(Near(p.gyro().v[0], 100.0f / 512.0f));
  CHECK(Near(p.gyro().v[1], -200.0f / 512.0f));
  CHECK(Near(p.gyro().v[2], 300.0f / 512.0f));
  CHECK(Near(p.accel().v[0], -400.0f / 256.0f));
  CHECK(Near(p.accel().v[1], 500.0f / 256.0f));
  CHECK(Near(p.accel().v[2], 2600.0f / 256.0f));
}

void test_timebase_extremes_do_not_overflow() {
  // The 0xFB / 0xFA values come from the device: the worst of them must neither overflow (run
  // the host tests with -fsanitize=undefined to see it) nor move the stamp.
  const uint64_t t = 5000 * kMs;
  ShtpParser p;
  // Base 0x80000000 (INT32_MIN as signed): a correction AFTER the read, never applied.
  FeedPacket(p, 3, Join({BaseTimestamp(0x80000000u), GrvLevel()}), t);
  CHECK(p.orientation().sample_us == t);
  CHECK(p.stamp_corrections_dropped() == 0);
  // Base 0x7FFFFFFF: ~60 h before the read, far outside -20..0 ms: not applied, counted.
  FeedPacket(p, 3, Join({BaseTimestamp(0x7FFFFFFFu), GrvLevel()}), t);
  CHECK(p.orientation().sample_us == t);
  CHECK(p.stamp_corrections_dropped() == 1);
  // Rebases that add up past 32 bits, either way.
  FeedPacket(p, 3, Join({BaseTimestamp(0), Rebase(INT32_MAX), Rebase(INT32_MAX), GrvLevel()}), t);
  CHECK(p.orientation().sample_us == t);
  CHECK(p.stamp_corrections_dropped() == 1);
  FeedPacket(p, 3, Join({BaseTimestamp(0), Rebase(INT32_MIN), Rebase(INT32_MIN), GrvLevel()}), t);
  CHECK(p.orientation().sample_us == t);
  CHECK(p.stamp_corrections_dropped() == 2);
}

void test_set_feature_bytes_match_bench_enable_report() {
  uint8_t out[ShtpParser::kSetFeatureWriteBytes] = {};
  CHECK(BuildSetFeature(out, 7, 0x08, 9000) == 21);
  const uint8_t want[21] = {0x15, 0x00, 0x02, 0x07, 0xFD, 0x08, 0x00, 0x00, 0x00, 0x28, 0x23,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  bool same = true;
  for (int i = 0; i < 21; ++i) same = same && out[i] == want[i];
  CHECK(same);
  BuildSetFeature(out, 0, 0x01, 18000);
  CHECK(out[5] == 0x01);
  CHECK(out[9] == 0x50 && out[10] == 0x46 && out[11] == 0x00 && out[12] == 0x00);  // 18000
}

void test_product_id_request_bytes() {
  uint8_t out[ShtpParser::kProductIdWriteBytes] = {};
  CHECK(BuildProductIdRequest(out, 3) == 6);
  CHECK(out[0] == 0x06 && out[1] == 0x00 && out[2] == 0x02 && out[3] == 3);
  CHECK(out[4] == 0xF9 && out[5] == 0x00);
}

void test_product_id_and_feature_answers_are_recognised() {
  uint8_t f8[16] = {0xF8, 1, 3, 2, 0x98, 0xA4, 0x98, 0x00, 7, 0, 0, 0, 42, 0, 0, 0};
  Sh2ProductId id;
  CHECK(DecodeProductId(f8, 16, &id));
  CHECK(id.valid && id.sw_major == 3 && id.sw_minor == 2 && id.patch == 42 && id.build == 7);
  CHECK(id.part == 0x0098A498u);
  CHECK(!DecodeProductId(f8, 15, &id));  // too short
  f8[0] = 0xF1;
  CHECK(!DecodeProductId(f8, 16, &id));
  uint8_t fc[17] = {0xFC, 0x08, 0, 0, 0, 0x28, 0x23, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  uint8_t report = 0;
  uint32_t interval = 0;
  CHECK(DecodeFeatureResponse(fc, 17, &report, &interval));
  CHECK(report == 0x08 && interval == 9000);
  CHECK(!DecodeFeatureResponse(fc, 16, &report, &interval));
}

// ---- step times (04 §3.1, §10) ----------------------------------------------------------------

void test_step_worst_times_at_100_khz() {
  static_assert(config::kImuI2cHz == 100000 && config::kImuSclRiseNs == 2000 &&
                    config::kImuStepOverheadUs == 100,
                "these numbers are for 100 kHz with a 2 us SCL rise allowance");
  CHECK(ImuBitNs() == 12000);         // 10 us nominal + 2 us rise
  CHECK(ImuStepWorstUs(0) == 208);    // probe: the address byte, 9 x 12 us + 100
  CHECK(ImuStepWorstUs(4) == 640);    // header
  CHECK(ImuStepWorstUs(6) == 856);    // product ID request
  CHECK(ImuStepWorstUs(13) == 1612);  // the tail of a 41 B packet
  CHECK(ImuStepWorstUs(21) == 2476);  // Set Feature
  CHECK(ImuStepWorstUs(32) == 3664);  // a full chunk
}

void test_a_step_fits_only_with_its_worst_time_plus_the_margin() {
  ImuOp op;
  op.kind = ImuOpKind::kRead;
  op.bytes = 4;
  op.worst_us = ImuStepWorstUs(4);
  CHECK(ImuStepFits(op, ImuStepWorstUs(4) + config::kImuStepMarginUs));
  CHECK(!ImuStepFits(op, ImuStepWorstUs(4) + config::kImuStepMarginUs - 1));
  const ImuOp none;
  CHECK(!ImuStepFits(none, 1000000));  // nothing to do never "fits"
}

void test_max_bytes_that_fit_is_exactly_the_fit_boundary() {
  int checked = 0;
  for (uint32_t remaining = 0; remaining <= 2 * config::kTickUs; remaining += 7) {
    const uint32_t n = ImuMaxBytesThatFit(remaining);
    ImuOp op;
    op.kind = ImuOpKind::kRead;
    if (n > 0) {
      op.worst_us = ImuStepWorstUs(n);
      CHECK(ImuStepFits(op, remaining));
    }
    if (n < 255) {
      op.worst_us = ImuStepWorstUs(n + 1);
      // n == 0 may also mean that not even the address byte fits: then 1 byte fits neither.
      CHECK(!ImuStepFits(op, remaining));
    }
    ++checked;
  }
  CHECK(checked > 1000);
  CHECK(ImuMaxBytesThatFit(0) == 0);
  CHECK(ImuMaxBytesThatFit(UINT32_MAX) == 255);
  // A 32 B chunk needs 3.96 ms with the rise allowance: more than 04 §3.1's ~3.8 ms gap after a
  // 1 ms tick pass, so a chunk there is cut short instead of waiting for a gap that never comes.
  CHECK(ImuMaxBytesThatFit(3800) < 32);
  CHECK(ImuMaxBytesThatFit(3964) == 32);
}

// ---- ImuSequencer with a fake BNO085 ----------------------------------------------------------

// The sequencer driven as hal::ImuReader::Step() drives it, against the fake.
struct Rig {
  ImuSequencer seq;
  FakeBno bno;
  uint64_t now_us = 0;
  uint8_t rx[config::kImuChunkBytes] = {};
  int samples = 0;
  ImuOp last;

  // One step with `remaining_us` before the tick. Returns true when it did I2C.
  bool Step(uint32_t remaining_us = config::kTickUs) {
    last = seq.Next(now_us, remaining_us);
    if (!ImuStepFits(last, remaining_us)) return false;
    const I2cStatus st = bno.Do(last, rx);
    if (seq.Report(st, rx, now_us)) ++samples;
    return true;
  }

  // Steps every `dt_us` with `remaining_us` before the tick each time, until `phase` (bounded),
  // stopping as soon as it is reached -- after a time rule (in Next()) or after a transaction
  // (in Report()) -- so that the next Step() does that phase's first transaction. Returns
  // whether it got there.
  bool RunUntil(Phase phase, uint64_t dt_us = 500, int max_steps = 20000,
                uint32_t remaining_us = config::kTickUs) {
    for (int i = 0; i < max_steps; ++i) {
      last = seq.Next(now_us, remaining_us);
      if (seq.phase() == phase) return true;
      if (ImuStepFits(last, remaining_us) && seq.Report(bno.Do(last, rx), rx, now_us)) {
        ++samples;
      }
      if (seq.phase() == phase) return true;
      now_us += dt_us;
    }
    return false;
  }

  // From boot to RUN, the BNO085 freshly powered up.
  void ToRun() {
    bno.PowerUp();
    CHECK(RunUntil(Phase::kRun));
    // Read the three Get Feature Responses out of the way.
    for (int i = 0; i < 200 && (!bno.queue.empty() || seq.parser().in_packet()); ++i) {
      Step();
      now_us += 500;
    }
    CHECK(bno.queue.empty());
    CHECK(seq.state() == ImuState::kRun);
  }

  // Reads until the fake has nothing queued and no packet is half read (bounded).
  void ReadAll() {
    for (int i = 0; i < 200 && (!bno.queue.empty() || seq.parser().in_packet()); ++i) {
      Step();
      now_us += 100;
    }
  }
};

void test_init_is_one_transaction_per_step_in_order() {
  Rig r;
  r.bno.address = 0x4B;  // SA0 high
  r.bno.PowerUp();
  r.now_us = 100 * kMs;

  // Probe 0x4A: NAK, then 0x4B: ACK.
  CHECK(r.Step());
  CHECK(r.last.kind == ImuOpKind::kProbe && r.last.address == 0x4A);
  CHECK(r.seq.phase() == Phase::kProbeSecondary);
  CHECK(r.Step());
  CHECK(r.last.kind == ImuOpKind::kProbe && r.last.address == 0x4B);
  CHECK(r.seq.phase() == Phase::kDrain);
  CHECK(r.seq.address() == 0x4B);
  CHECK(r.seq.state() == ImuState::kInit);

  // Drain: header 4 B, then chunks <= 32 B (32 with a whole tick left), one per step; contents
  // dropped.
  CHECK(r.Step());
  CHECK(r.last.kind == ImuOpKind::kRead && r.last.bytes == 4);
  CHECK(r.Step());
  CHECK(r.last.kind == ImuOpKind::kRead && r.last.bytes == 32);
  const int before = r.bno.transactions;
  CHECK(r.RunUntil(Phase::kProductIdRequest, 1000));
  CHECK(r.now_us >= 100 * kMs + config::kImuDrainMs * kMs);  // not before the 1 s drain
  CHECK(r.bno.transactions > before);
  CHECK(r.bno.queue.empty());  // advertisement and reset complete read and dropped

  // Product ID: one write of 6 B, then reads until F8.
  CHECK(r.bno.writes.empty());
  CHECK(r.Step());
  CHECK(r.last.kind == ImuOpKind::kWrite && r.last.bytes == 6);
  CHECK(r.bno.writes.size() == 1 && r.bno.writes[0][4] == 0xF9 && r.bno.writes[0][3] == 0);
  CHECK(r.seq.phase() == Phase::kProductIdWait);
  CHECK(r.RunUntil(Phase::kFeatureOrientation, 100));
  CHECK(r.seq.product_id().valid && r.seq.product_id().sw_major == 3);

  // Set Feature x3, sequence numbers 1, 2, 3 on channel 2. After each write 10 ms without I2C,
  // counted from the write's END (start + its worst time), as bench imu_check's delay(10) after
  // endTransmission().
  const uint64_t gap_us = ImuStepWorstUs(21) + config::kImuCommandGapMs * kMs;
  CHECK(r.Step());
  CHECK(r.last.kind == ImuOpKind::kWrite && r.last.bytes == 21);
  CHECK(r.bno.intervals[0x08] == config::kImuReportIntervalUs);
  CHECK(r.seq.phase() == Phase::kFeatureGyro);
  r.now_us += config::kImuCommandGapMs * kMs;  // 10 ms after the write STARTED: still the gap
  CHECK(!r.Step());
  r.now_us += gap_us - config::kImuCommandGapMs * kMs - 1;
  CHECK(!r.Step());  // the gap: no I2C
  CHECK(r.last.kind == ImuOpKind::kNone);
  r.now_us += 1;
  CHECK(r.Step());
  CHECK(r.bno.intervals[0x02] == config::kImuReportIntervalUs);
  r.now_us += gap_us;
  CHECK(r.Step());
  CHECK(r.bno.intervals[0x01] == config::kImuAccelIntervalUs);
  CHECK(r.bno.writes.size() == 4);
  CHECK(r.bno.writes[1][3] == 1 && r.bno.writes[2][3] == 2 && r.bno.writes[3][3] == 3);
  CHECK(r.seq.phase() == Phase::kRun);
  CHECK(r.seq.state() == ImuState::kRun);
  CHECK(r.samples == 0);

  // The last write's 10 ms gap holds in RUN too; then the feature answers are read and kept.
  r.now_us += gap_us - 1;
  CHECK(!r.Step());
  r.now_us += 1;
  r.ReadAll();
  CHECK(r.seq.granted_interval_us(0x08) == config::kImuReportIntervalUs);
  CHECK(r.seq.granted_interval_us(0x02) == config::kImuReportIntervalUs);
  CHECK(r.seq.granted_interval_us(0x01) == config::kImuAccelIntervalUs);
}

void test_every_step_asks_for_one_transaction_that_fits_or_none() {
  Rig r;
  r.bno.PowerUp();
  r.now_us = 10 * kMs;
  // 1 us short of a header's worst time + margin: no I2C, and the same op again later.
  const uint32_t header_us = ImuStepWorstUs(4) + config::kImuStepMarginUs;
  CHECK(r.Step(1000));  // probe 0x4A fits in 1 ms
  CHECK(!r.Step(header_us - 1));
  CHECK(r.last.kind == ImuOpKind::kRead && r.last.bytes == 4);
  CHECK(r.bno.transactions == 1);
  CHECK(r.Step(header_us));
  CHECK(r.bno.transactions == 2);
}

void test_drain_finishes_the_packet_in_progress() {
  Rig r;
  r.now_us = 10 * kMs;
  CHECK(r.Step());  // probe
  CHECK(r.seq.phase() == Phase::kDrain);
  r.bno.Queue(0, Bytes(100, 1));
  CHECK(r.Step());  // header of the 100 B packet
  CHECK(r.seq.parser().in_packet());
  r.now_us += config::kImuDrainMs * kMs + 1;  // the drain time is up, mid-packet
  CHECK(r.Step());
  CHECK(r.seq.phase() == Phase::kDrain);  // still reading that packet
  CHECK(r.RunUntil(Phase::kProductIdRequest, 100));
  CHECK(r.bno.queue.empty());
}

void test_a_chunk_is_cut_to_the_time_left_but_never_below_header_plus_one() {
  Rig r;
  r.now_us = 10 * kMs;
  CHECK(r.Step());  // probe
  r.bno.Queue(0, Bytes(100, 1));
  CHECK(r.Step());  // the header of a 100 B packet: it wants 32 B chunks
  CHECK(r.seq.parser().in_packet());
  // A whole tick left: a full chunk.
  ImuOp op = r.seq.Next(r.now_us, config::kTickUs);
  CHECK(op.kind == ImuOpKind::kRead && op.bytes == config::kImuChunkBytes);
  // Exactly the time of a 20 B read: 20 B, and it fits; 1 us less: 19 B, and that fits.
  const uint32_t t20 = ImuStepWorstUs(20) + config::kImuStepMarginUs;
  op = r.seq.Next(r.now_us, t20);
  CHECK(op.bytes == 20 && ImuStepFits(op, t20));
  op = r.seq.Next(r.now_us, t20 - 1);
  CHECK(op.bytes == 19 && ImuStepFits(op, t20 - 1));
  // Less than the smallest chunk (its header + 1 byte): that one is asked for, and does not fit.
  const uint32_t t5 = ImuStepWorstUs(5) + config::kImuStepMarginUs;
  op = r.seq.Next(r.now_us, t5 - 1);
  CHECK(op.bytes == 5 && !ImuStepFits(op, t5 - 1));
  CHECK(!r.Step(t5 - 1));
  CHECK(r.Step(t5));  // the smallest chunk: 1 byte of the packet
  CHECK(r.last.bytes == 5);
  // The other 99 in 20 B reads (16 bytes each), the last one only as long as the packet wants.
  int reads = 0;
  while (r.seq.parser().in_packet() && reads < 20) {
    CHECK(r.Step(t20));
    ++reads;
  }
  CHECK(reads == 7);           // 99 = 6 x 16 + 3
  CHECK(r.last.bytes == 7);    // 3 + its header
  CHECK(r.bno.queue.empty());  // the fake agrees: the whole packet went out
}

void test_a_long_packet_gets_through_when_a_full_chunk_never_fits() {
  // Every step has 2 ms before the tick, as when the tick pass before the IMU is long: a 32 B
  // chunk (3.96 ms with the margin) never fits. Chunks cut to the time left still empty the
  // 276 B advertisement, so the drain ends and the product ID comes.
  Rig r;
  r.bno.PowerUp();
  r.now_us = 10 * kMs;
  const uint32_t remaining = 2000;
  CHECK(ImuStepWorstUs(config::kImuChunkBytes) + config::kImuStepMarginUs > remaining);
  CHECK(r.RunUntil(Phase::kFeatureOrientation, 500, 20000, remaining));
  CHECK(r.seq.product_id().valid);
  CHECK(r.seq.counters().faults == 0);
  // But a Set Feature (21 B, 2.78 ms with the margin) never fits in 2 ms: the INIT bound ends it.
  CHECK(ImuStepWorstUs(21) + config::kImuStepMarginUs > remaining);
  CHECK(r.RunUntil(Phase::kFault, 1000, 20000, remaining));
  CHECK(r.seq.counters().init_timeouts == 1);
  CHECK(r.now_us >= 10 * kMs + config::kImuInitMaxMs * kMs);  // INIT began at the first step
  CHECK(r.now_us < 10 * kMs + config::kImuInitMaxMs * kMs + 1000);
}

void test_init_that_cannot_finish_is_a_fault_after_its_bound_then_retries() {
  // Time for a header but never for the smallest chunk: the first start-up packet stays half
  // read, which used to hold the drain -- INIT -- for good.
  Rig r;
  r.bno.PowerUp();
  r.now_us = 10 * kMs;
  const uint32_t remaining = ImuStepWorstUs(ShtpParser::kHeaderBytes) + config::kImuStepMarginUs;
  CHECK(r.RunUntil(Phase::kFault, 1000, 20000, remaining));
  CHECK(r.seq.parser().in_packet() == false);  // FAULT drops the packet in progress
  CHECK(r.seq.counters().init_timeouts == 1);
  CHECK(r.seq.counters().faults == 1);
  CHECK(r.now_us >= 10 * kMs + config::kImuInitMaxMs * kMs);
  // 1 s later INIT again with a fresh bound; with a whole tick per step it reaches RUN.
  const uint64_t fault_us = r.now_us;
  CHECK(r.RunUntil(Phase::kProbePrimary, 1000));
  CHECK(r.now_us >= fault_us + config::kImuRetryMs * kMs);
  CHECK(r.RunUntil(Phase::kRun));
  CHECK(r.seq.counters().faults == 1);
}

void test_no_product_id_in_1_s_is_a_fault() {
  Rig r;
  r.bno.answer_product_id = false;
  r.now_us = 10 * kMs;
  CHECK(r.RunUntil(Phase::kProductIdWait));
  const uint64_t asked = r.now_us;
  CHECK(r.RunUntil(Phase::kFault, 1000));
  CHECK(r.now_us >= asked + config::kImuProductIdTimeoutMs * kMs - 1000);
  CHECK(r.seq.counters().product_id_timeouts == 1);
}

void test_no_device_at_either_address_is_a_fault() {
  Rig r;
  r.bno.present = false;
  CHECK(r.Step());
  CHECK(r.seq.phase() == Phase::kProbeSecondary);  // the first NAK is not a failure
  CHECK(r.Step());
  CHECK(r.seq.state() == ImuState::kFault);
  CHECK(r.seq.counters().i2c_failures == 1);
}

void test_fresh_gyro_and_accel_publish_once_with_the_header_time() {
  Rig r;
  r.ToRun();
  r.bno.Queue(3, Reports({Grv(0, 0, 11585, 11585, 3), Gyro(512, 0, 0, 2), Accel(0, 0, 2510, 1)}));
  const uint64_t header_us = r.now_us;
  CHECK(r.Step());  // header
  CHECK(r.samples == 0);
  r.now_us += 4800;  // the chunks may come a tick later
  r.ReadAll();
  CHECK(r.samples == 1);
  const mitt::core::ImuSample& s = r.seq.sample();
  CHECK(s.stamp_us == header_us);  // base 0, delay 0: the header read time
  CHECK(Near(s.qz, 0.70711f) && Near(s.qw, 0.70711f) && Near(s.qx, 0.0f));
  CHECK(Near(s.gx, 1.0f));
  CHECK(Near(s.az, 9.8047f));
  CHECK(s.accuracy == (3 | (2 << 2) | (1 << 4)));
  CHECK(r.seq.accuracy() == s.accuracy);
  r.ReadAll();
  CHECK(r.samples == 1);  // once
}

void test_every_axis_goes_to_its_own_sample_field() {
  Rig r;
  r.ToRun();
  r.bno.Queue(3, AllAxesPacket());
  r.ReadAll();
  CHECK(r.samples == 1);
  const mitt::core::ImuSample& s = r.seq.sample();
  const float n = sqrtf(1000.0f * 1000.0f + 2000.0f * 2000.0f + 3000.0f * 3000.0f +
                        15000.0f * 15000.0f);  // the raw norm: the same direction as Q14's
  CHECK(Near(s.qx, 1000.0f / n));  // (i, j, k, real) -> (x, y, z, w)
  CHECK(Near(s.qy, -2000.0f / n));
  CHECK(Near(s.qz, 3000.0f / n));
  CHECK(Near(s.qw, 15000.0f / n));
  CHECK(Near(s.gx, 100.0f / 512.0f));  // rad/s, Q9
  CHECK(Near(s.gy, -200.0f / 512.0f));
  CHECK(Near(s.gz, 300.0f / 512.0f));
  CHECK(Near(s.ax, -400.0f / 256.0f));  // m/s^2, Q8
  CHECK(Near(s.ay, 500.0f / 256.0f));
  CHECK(Near(s.az, 2600.0f / 256.0f));
}

void test_the_quaternion_is_normalised() {
  Rig r;
  r.ToRun();
  r.bno.Queue(3, Reports({Grv(0, 0, 0, 16000), Gyro(), Accel()}));  // norm 0.977
  r.ReadAll();
  CHECK(r.samples == 1);
  CHECK(Near(r.seq.sample().qw, 1.0f));
  r.bno.Queue(3, Reports({Grv(0, 0, 0, 0), Gyro(), Accel()}));  // norm 0: corrupt
  r.ReadAll();
  CHECK(r.samples == 1);
  CHECK(r.seq.counters().bad_quaternions == 1);
  CHECK(r.seq.state() == ImuState::kRun);
}

void test_a_stale_gyro_or_accel_skips_the_sample_without_a_fault() {
  Rig r;
  r.ToRun();
  r.bno.Queue(3, Reports({Gyro(), Accel()}));
  r.ReadAll();
  // Gyro 21 ms older than the orientation: skipped.
  r.now_us += config::kImuGyroMaxAgeMs * kMs + 1000;
  r.bno.Queue(3, Reports({GrvLevel()}));
  r.ReadAll();
  CHECK(r.samples == 0);
  CHECK(r.seq.counters().stale_skips == 1);
  CHECK(r.seq.state() == ImuState::kRun);
  // A fresh gyro, the accel now ~23 ms old: inside its 30 ms window -> published.
  r.bno.Queue(3, Reports({GrvLevel(), Gyro()}));
  r.ReadAll();
  CHECK(r.samples == 1);
  // 31+ ms after the accel: skipped.
  r.now_us += 10 * kMs;
  r.bno.Queue(3, Reports({GrvLevel(), Gyro()}));
  r.ReadAll();
  CHECK(r.samples == 1);
  CHECK(r.seq.counters().stale_skips == 2);
  // No accel ever after a fresh RUN: never published.
  Rig q;
  q.ToRun();
  q.bno.Queue(3, Reports({GrvLevel(), Gyro()}));
  q.ReadAll();
  CHECK(q.samples == 0);
}

void test_two_orientations_in_a_packet_publish_the_last_once() {
  Rig r;
  r.ToRun();
  r.bno.Queue(3, Reports({GrvLevel(), Gyro(), Accel(), Grv(0, 0, 11585, 11585), Gyro()}));
  r.ReadAll();
  CHECK(r.samples == 1);
  CHECK(Near(r.seq.sample().qz, 0.70711f));
  CHECK(r.seq.counters().superseded == 1);
}

void test_200_ms_without_orientation_is_a_fault_and_publishing_stops() {
  Rig r;
  r.ToRun();
  r.bno.Queue(3, Reports({GrvLevel(), Gyro(), Accel()}));
  r.ReadAll();
  CHECK(r.samples == 1);
  const uint64_t last = r.now_us;
  // Only gyro reports from now on: no orientation.
  while (r.now_us < last + config::kImuNoReportFaultMs * kMs - 1000) {
    r.bno.Queue(3, Reports({Gyro()}));
    r.ReadAll();
    r.now_us += 9 * kMs;
    if (r.seq.state() != ImuState::kRun) break;
  }
  CHECK(r.seq.state() == ImuState::kRun);
  r.now_us = last + config::kImuNoReportFaultMs * kMs;
  r.Step();
  CHECK(r.seq.state() == ImuState::kFault);
  CHECK(r.seq.counters().report_timeouts == 1);
  // In FAULT good reports keep coming, but nothing is read or published.
  const int tx = r.bno.transactions;
  r.bno.Queue(3, Reports({GrvLevel(), Gyro(), Accel()}));
  for (int i = 0; i < 100; ++i) {
    CHECK(!r.Step());
    r.now_us += 5 * kMs;
  }
  CHECK(r.samples == 1);
  CHECK(r.bno.transactions == tx);
}

void test_header_ok_then_a_failed_chunk_is_a_fault() {
  for (I2cStatus failure : {I2cStatus::kShort, I2cStatus::kBusStuck, I2cStatus::kNak}) {
    Rig r;
    r.ToRun();
    r.bno.Queue(3, Reports({GrvLevel(), Gyro(), Accel()}));
    CHECK(r.Step());  // header OK
    CHECK(r.seq.parser().in_packet());
    r.bno.fail_next = failure;
    CHECK(r.Step());  // the chunk fails: not "no packet", an I2C failure
    CHECK(r.seq.state() == ImuState::kFault);
    CHECK(!r.seq.parser().in_packet());
    CHECK(r.seq.counters().i2c_failures == 1);
    CHECK(r.seq.counters().bus_stuck == (failure == I2cStatus::kBusStuck ? 1u : 0u));
    CHECK(r.samples == 0);
  }
}

void test_a_failed_header_or_write_is_a_fault() {
  Rig r;
  r.ToRun();
  r.bno.fail_next = I2cStatus::kShort;  // e.g. requestFrom() 4 but available() 0
  CHECK(r.Step());
  CHECK(r.seq.state() == ImuState::kFault);
  Rig w;
  w.bno.PowerUp();
  CHECK(w.RunUntil(Phase::kFeatureGyro));
  w.now_us += ImuStepWorstUs(21) + config::kImuCommandGapMs * kMs;
  w.bno.fail_next = I2cStatus::kNak;
  CHECK(w.Step());
  CHECK(w.seq.state() == ImuState::kFault);
}

void test_a_length_error_is_a_fault() {
  Rig r;
  r.ToRun();
  r.bno.Queue(3, Bytes(config::kImuPacketMaxBytes, 0));  // 4 more than allowed
  CHECK(r.Step());
  CHECK(r.seq.state() == ImuState::kFault);
  CHECK(r.seq.counters().protocol_errors == 1);
}

void test_a_reset_complete_in_run_is_a_fault() {
  Rig r;
  r.ToRun();
  r.bno.Queue(ShtpParser::kChannelExecutable, Bytes{ShtpParser::kResetComplete});
  r.ReadAll();
  CHECK(r.seq.state() == ImuState::kFault);
  CHECK(r.seq.counters().device_resets == 1);
}

void test_fault_retries_after_1_s_even_with_no_time_left() {
  Rig r;
  r.ToRun();
  r.bno.fail_next = I2cStatus::kBusStuck;
  r.Step();
  CHECK(r.seq.state() == ImuState::kFault);
  const uint64_t fault_us = r.now_us;
  // The FAULT wait does no I2C and has no worst time.
  r.now_us = fault_us + config::kImuRetryMs * kMs - 1;
  CHECK(!r.Step(0));
  CHECK(r.last.kind == ImuOpKind::kNone && r.last.worst_us == 0);
  CHECK(r.seq.state() == ImuState::kFault);
  // At 1 s the rule runs with 0 us left (06 §9 trap 1): INIT, its probe waits for time.
  r.now_us = fault_us + config::kImuRetryMs * kMs;
  CHECK(!r.Step(0));
  CHECK(r.seq.state() == ImuState::kInit);
  CHECK(r.seq.phase() == Phase::kProbePrimary);
  CHECK(r.last.kind == ImuOpKind::kProbe);  // the op returned is the one that was measured
  CHECK(r.Step());
  CHECK(r.seq.phase() == Phase::kDrain);
  // And back to RUN: publishing resumes.
  CHECK(r.RunUntil(Phase::kRun));
  r.ReadAll();
  r.bno.Queue(3, Reports({GrvLevel(), Gyro(), Accel()}));
  r.ReadAll();
  CHECK(r.samples == 1);
}

void test_an_empty_header_waits_1_ms() {
  Rig r;
  r.ToRun();
  CHECK(r.Step());  // empty header
  CHECK(!r.seq.parser().in_packet());
  r.now_us += config::kImuIdlePollUs - 1;
  CHECK(!r.Step());
  r.now_us += 1;
  CHECK(r.Step());
  CHECK(r.last.kind == ImuOpKind::kRead && r.last.bytes == 4);
}

void test_imu_stamps_never_decrease_and_are_separate_from_status() {
  StampClock clock;
  clock.OnSync(5000000000LL, 1000 * kMs);  // session = boot + 5 s
  const int64_t a = clock.Stamp(StampTopic::kImu, 2000 * kMs);
  // The next sample was corrected 15 ms back, before the previous one: held at it.
  const int64_t b = clock.Stamp(StampTopic::kImu, 2000 * kMs - 15000);
  CHECK(b >= a);
  CHECK(b == a);
  const int64_t c = clock.Stamp(StampTopic::kImu, 2009 * kMs);
  CHECK(c > b);
  // The status topic has its own floor: an earlier status sample is not held at the IMU's.
  const int64_t s = clock.Stamp(StampTopic::kStatus, 1990 * kMs);
  CHECK(s < c);
  CHECK(s == static_cast<int64_t>(1990 * kMs) * 1000 + 5000000000LL);
}

// ---- the loop: one IMU step per pass (app::Firmware::Loop, ImuStep; 06 §5.1) -----------------

// What a loop pass costs in the model. The gate assumes the worst (ImuStepWorstUs: 12 us a bit at
// 100 kHz); the "real" bus here is a bit faster (11.2 us: 10 kOhm x ~100 pF), as MS17 should find.
struct LoopCosts {
  uint32_t tick_pass_us = 450;  // on a tick pass, before the IMU: tick + session + status
  uint32_t pass_us = 100;       // on any other pass, before the IMU: the session step (spin)
  uint32_t bit_ns = 11200;      // one SCL bit on the "real" bus
  uint32_t fixed_us = 60;       // START, STOP and driver per transaction on the "real" bus
  uint32_t publish_us = 80;     // PublishImu after a step with a new sample
};

struct LoopResult {
  int samples = 0;  // in the measured second
  uint32_t max_tick_gap_us = 0;
  uint32_t max_pass_us = 0;     // loop_max_us once in RUN
  bool step_into_tick = false;  // a step (and its publish) ended after the next tick was due
  ImuState state = ImuState::kInit;
  uint32_t faults = 0;
};

// Firmware::Loop() with the costs above: per pass the tick when due, the session step, then ONE
// IMU step if it fits. The BNO085 sends a packet every 9 ms: orientation + gyro, with the accel
// every second one (packed = true), or each report in its own packet (packed = false). Runs to
// RUN, then counts the samples of the second after 0.5 s.
LoopResult RunLoop(bool packed, const LoopCosts& c = LoopCosts{}) {
  TickClock clock;
  ImuSequencer seq;
  FakeBno bno;
  uint8_t rx[config::kImuChunkBytes] = {};
  bno.PowerUp();
  uint64_t t = 0;
  clock.Restart(clock.Now(0));
  LoopResult out;
  uint64_t run_us = 0;
  uint64_t next_report_us = 0;
  uint32_t report_n = 0;
  uint64_t last_tick_us = 0;
  bool have_tick = false;
  const uint64_t kEnd = 4000 * kMs;
  while (t < kEnd) {
    const uint64_t t0 = clock.Now(static_cast<uint32_t>(t));
    if (clock.Due(t0)) {
      if (have_tick && run_us != 0 && t0 > run_us) {
        const uint32_t gap = static_cast<uint32_t>(t0 - last_tick_us);
        if (gap > out.max_tick_gap_us) out.max_tick_gap_us = gap;
      }
      last_tick_us = t0;
      have_tick = true;
      t += c.tick_pass_us;
    } else {
      t += c.pass_us;
    }
    // ImuStep(): one step, judged against the time left now.
    const uint64_t now = clock.Now(static_cast<uint32_t>(t));
    const uint32_t remaining = clock.RemainingUs(now);
    const ImuOp op = seq.Next(now, remaining);
    if (ImuStepFits(op, remaining)) {
      const I2cStatus st = bno.Do(op, rx);
      t += ((op.bytes + 1u) * config::kI2cBitsPerByte * c.bit_ns + 999u) / 1000u + c.fixed_us;
      if (seq.Report(st, rx, now)) {
        t += c.publish_us;
        if (run_us != 0 && now >= run_us + 500 * kMs && now < run_us + 1500 * kMs) ++out.samples;
      }
      if (t > now + remaining) out.step_into_tick = true;
    }
    if (run_us == 0 && seq.state() == ImuState::kRun) {
      run_us = t;
      next_report_us = t + 20 * kMs;
    }
    // The BNO085's reports, once its features are on.
    while (run_us != 0 && t >= next_report_us) {
      const bool with_accel = (report_n % 2) == 0;
      if (packed) {
        bno.Queue(
            3, with_accel ? Reports({GrvLevel(), Gyro(), Accel()}) : Reports({GrvLevel(), Gyro()}));
      } else {
        bno.Queue(3, Reports({GrvLevel()}));
        bno.Queue(3, Reports({Gyro()}));
        if (with_accel) bno.Queue(3, Reports({Accel()}));
      }
      ++report_n;
      next_report_us += config::kImuReportIntervalUs;
    }
    t += 5;  // the rest of the pass
    const uint32_t pass = static_cast<uint32_t>(clock.Now(static_cast<uint32_t>(t)) - t0);
    if (run_us != 0 && pass > out.max_pass_us) out.max_pass_us = pass;
  }
  out.state = seq.state();
  out.faults = seq.counters().faults;
  return out;
}

void test_loop_reaches_100_hz_without_stepping_into_a_tick() {
  const LoopResult packed = RunLoop(true);
  CHECK(packed.state == ImuState::kRun);
  CHECK(packed.faults == 0);
  CHECK(!packed.step_into_tick);
  CHECK(packed.samples >= 100);  // 04-firmware.md: >= 100 Hz (9 ms reports: ~111)
  CHECK(packed.max_tick_gap_us <= config::kTickUs + 500);
  printf("  info: /imu/data %d Hz with the reports in one packet, max tick gap %u us, "
         "longest pass %u us\n",
         packed.samples, packed.max_tick_gap_us, packed.max_pass_us);
  // Each report in its own packet: 04 §10 says this is tight at 100 kHz. Shown, not judged.
  const LoopResult separate = RunLoop(false);
  CHECK(separate.state == ImuState::kRun);
  CHECK(!separate.step_into_tick);
  CHECK(separate.max_tick_gap_us <= config::kTickUs + 500);
  printf("  info: /imu/data %d Hz with each report in its own packet (MS17 decides)\n",
         separate.samples);
}

void test_loop_with_a_long_tick_pass_still_gets_through_init_and_publishes() {
  // A tick pass of 1.5 ms before the IMU (config::kLoopBeforeImuUs: an AS5600 tick and a slow
  // spin): a 32 B chunk never fits after it. With chunks cut to the time left, INIT still ends
  // (the 276 B advertisement is read) and /imu/data keeps coming, never into a tick.
  LoopCosts heavy;
  heavy.tick_pass_us = config::kLoopBeforeImuUs;
  const LoopResult r = RunLoop(true, heavy);
  CHECK(r.state == ImuState::kRun);
  CHECK(r.faults == 0);
  CHECK(!r.step_into_tick);
  CHECK(r.samples > 0);
  CHECK(r.max_tick_gap_us <= config::kTickUs + 500);
  printf("  info: tick pass %u us: /imu/data %d Hz (one packet), longest pass %u us\n",
         heavy.tick_pass_us, r.samples, r.max_pass_us);
}

}  // namespace

int main() {
  RUN_TEST(test_header_length_continuation_channel_sequence);
  RUN_TEST(test_header_empty_too_long_and_all_ones);
  RUN_TEST(test_a_41_byte_packet_is_read_as_header_32_and_13);
  RUN_TEST(test_reports_cut_by_a_chunk_boundary_are_carried_over);
  RUN_TEST(test_q_points_and_accuracy);
  RUN_TEST(test_status_byte_gives_accuracy_and_a_14_bit_delay);
  RUN_TEST(test_unknown_id_stops_decoding_the_packet);
  RUN_TEST(test_a_report_cut_by_the_packet_end_is_dropped);
  RUN_TEST(test_known_unused_reports_are_skipped_by_length);
  RUN_TEST(test_other_channels_are_not_decoded_but_keep_their_head);
  RUN_TEST(test_two_orientations_in_one_packet_the_last_counts);
  RUN_TEST(test_sample_time_from_base_rebase_and_delay);
  RUN_TEST(test_every_axis_is_decoded_in_its_place);
  RUN_TEST(test_timebase_extremes_do_not_overflow);
  RUN_TEST(test_set_feature_bytes_match_bench_enable_report);
  RUN_TEST(test_product_id_request_bytes);
  RUN_TEST(test_product_id_and_feature_answers_are_recognised);
  RUN_TEST(test_step_worst_times_at_100_khz);
  RUN_TEST(test_a_step_fits_only_with_its_worst_time_plus_the_margin);
  RUN_TEST(test_max_bytes_that_fit_is_exactly_the_fit_boundary);
  RUN_TEST(test_init_is_one_transaction_per_step_in_order);
  RUN_TEST(test_every_step_asks_for_one_transaction_that_fits_or_none);
  RUN_TEST(test_drain_finishes_the_packet_in_progress);
  RUN_TEST(test_a_chunk_is_cut_to_the_time_left_but_never_below_header_plus_one);
  RUN_TEST(test_a_long_packet_gets_through_when_a_full_chunk_never_fits);
  RUN_TEST(test_init_that_cannot_finish_is_a_fault_after_its_bound_then_retries);
  RUN_TEST(test_no_product_id_in_1_s_is_a_fault);
  RUN_TEST(test_no_device_at_either_address_is_a_fault);
  RUN_TEST(test_fresh_gyro_and_accel_publish_once_with_the_header_time);
  RUN_TEST(test_every_axis_goes_to_its_own_sample_field);
  RUN_TEST(test_the_quaternion_is_normalised);
  RUN_TEST(test_a_stale_gyro_or_accel_skips_the_sample_without_a_fault);
  RUN_TEST(test_two_orientations_in_a_packet_publish_the_last_once);
  RUN_TEST(test_200_ms_without_orientation_is_a_fault_and_publishing_stops);
  RUN_TEST(test_header_ok_then_a_failed_chunk_is_a_fault);
  RUN_TEST(test_a_failed_header_or_write_is_a_fault);
  RUN_TEST(test_a_length_error_is_a_fault);
  RUN_TEST(test_a_reset_complete_in_run_is_a_fault);
  RUN_TEST(test_fault_retries_after_1_s_even_with_no_time_left);
  RUN_TEST(test_an_empty_header_waits_1_ms);
  RUN_TEST(test_imu_stamps_never_decrease_and_are_separate_from_status);
  RUN_TEST(test_loop_reaches_100_hz_without_stepping_into_a_tick);
  RUN_TEST(test_loop_with_a_long_tick_pass_still_gets_through_init_and_publishes);
  return TestSummary("test_imu");
}
