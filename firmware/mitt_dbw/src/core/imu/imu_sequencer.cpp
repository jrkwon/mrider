// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// The INIT sequence is bench imu_check setup() (firmware/bench/src/imu_check.cpp: address,
// Drain(1000), ProductId(), EnableReport() with delay(10)) cut into loop steps; its Wire scan on
// pins 18/19 is left out on purpose (pin 18 is the steering pot on vehicle 2).

#include "core/imu/imu_sequencer.h"

#include <math.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/imu/shtp_parser.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {
namespace {

constexpr uint64_t kUsPerMs = 1000;

uint64_t AbsDiff(uint64_t a, uint64_t b) { return a > b ? a - b : b - a; }

// x came within max_ms of the orientation sample o (either side: a gyro later in the same packet
// counts as fresh too).
bool Fresh(const Sh2Reading& o, const Sh2Reading& x, uint32_t max_ms) {
  return x.valid && AbsDiff(o.sample_us, x.sample_us) <= uint64_t{max_ms} * kUsPerMs;
}

}  // namespace

ImuState ImuSequencer::state() const {
  if (phase_ == Phase::kRun) return ImuState::kRun;
  if (phase_ == Phase::kFault) return ImuState::kFault;
  return ImuState::kInit;
}

uint8_t ImuSequencer::accuracy() const {
  return static_cast<uint8_t>(parser_.orientation().accuracy | (parser_.gyro().accuracy << 2) |
                              (parser_.accel().accuracy << 4));
}

uint32_t ImuSequencer::granted_interval_us(uint8_t report_id) const {
  if (report_id == config::kImuOrientationReportId) return granted_orientation_us_;
  if (report_id == ShtpParser::kReportGyroscope) return granted_gyro_us_;
  if (report_id == ShtpParser::kReportAccelerometer) return granted_accel_us_;
  return 0;
}

ImuOp ImuSequencer::Next(uint64_t now_us, uint32_t remaining_us) {
  ApplyTimeRules(now_us);
  pending_ = Op(now_us, remaining_us);
  return pending_;
}

// No I2C here: these run whether or not a transaction fits before the next tick.
void ImuSequencer::ApplyTimeRules(uint64_t now_us) {
  if (state() == ImuState::kInit) {
    if (!init_started_) {
      init_start_us_ = now_us;  // the boot INIT starts at the first step (StartInit() for retries)
      init_started_ = true;
    } else if (now_us >= init_start_us_ + config::kImuInitMaxMs * kUsPerMs) {
      ++counters_.init_timeouts;  // a packet or a write that never got through
      Fault(now_us);
      return;
    }
  }
  switch (phase_) {
    case Phase::kFault:
      if (now_us >= fault_us_ + config::kImuRetryMs * kUsPerMs) StartInit(now_us);
      break;
    case Phase::kRun:
      if (now_us >= last_orientation_us_ + config::kImuNoReportFaultMs * kUsPerMs) {
        ++counters_.report_timeouts;
        Fault(now_us);
      }
      break;
    case Phase::kProductIdWait:
      if (now_us >= deadline_us_) {
        ++counters_.product_id_timeouts;
        Fault(now_us);
      }
      break;
    case Phase::kDrain:
      // Whole packets only: one in progress is read to its end first. Bounded: chunks always
      // get on (Op()), and kImuInitMaxMs ends INIT in any case.
      if (!parser_.in_packet() && now_us >= deadline_us_) {
        phase_ = Phase::kProductIdRequest;
        not_before_us_ = 0;
      }
      break;
    default:
      break;
  }
}

ImuOp ImuSequencer::Op(uint64_t now_us, uint32_t remaining_us) {
  ImuOp op;
  pending_header_ = false;
  if (phase_ == Phase::kFault || now_us < not_before_us_) return op;
  op.address = address_;
  switch (phase_) {
    case Phase::kProbePrimary:
      op.kind = ImuOpKind::kProbe;
      op.address = config::kImuAddressPrimary;
      break;
    case Phase::kProbeSecondary:
      op.kind = ImuOpKind::kProbe;
      op.address = config::kImuAddressSecondary;
      break;
    case Phase::kProductIdRequest:
      op.kind = ImuOpKind::kWrite;
      op.bytes = BuildProductIdRequest(tx_, seq_[ShtpParser::kChannelControl]);
      break;
    case Phase::kFeatureOrientation:
      op.kind = ImuOpKind::kWrite;
      op.bytes = BuildSetFeature(tx_, seq_[ShtpParser::kChannelControl],
                                 config::kImuOrientationReportId, config::kImuReportIntervalUs);
      break;
    case Phase::kFeatureGyro:
      op.kind = ImuOpKind::kWrite;
      op.bytes = BuildSetFeature(tx_, seq_[ShtpParser::kChannelControl],
                                 ShtpParser::kReportGyroscope, config::kImuReportIntervalUs);
      break;
    case Phase::kFeatureAccel:
      op.kind = ImuOpKind::kWrite;
      op.bytes = BuildSetFeature(tx_, seq_[ShtpParser::kChannelControl],
                                 ShtpParser::kReportAccelerometer, config::kImuAccelIntervalUs);
      break;
    case Phase::kDrain:
    case Phase::kProductIdWait:
    case Phase::kRun:
      op.kind = ImuOpKind::kRead;
      pending_header_ = !parser_.in_packet();
      if (pending_header_) {
        op.bytes = ShtpParser::kHeaderBytes;
      } else {
        // As much of the packet as fits before the tick (<= kImuChunkBytes), at least its header
        // + 1 byte. A shorter read is fine for SHTP: the rest comes in the next read, behind a
        // fresh header (ShtpParser). If even the smallest does not fit, ImuStepFits() says so.
        constexpr uint32_t kMinChunk = ShtpParser::kHeaderBytes + 1u;
        const uint32_t fit = ImuMaxBytesThatFit(remaining_us);
        const uint32_t want = parser_.NextReadBytes();
        op.bytes = static_cast<uint8_t>(want <= fit ? want : (fit < kMinChunk ? kMinChunk : fit));
      }
      break;
    case Phase::kFault:
      break;
  }
  if (op.kind == ImuOpKind::kWrite) op.tx = tx_;
  op.worst_us = op.kind == ImuOpKind::kNone ? 0 : ImuStepWorstUs(op.bytes);
  return op;
}

bool ImuSequencer::Report(I2cStatus status, const uint8_t* rx, uint64_t now_us) {
  const ImuOp op = pending_;
  pending_ = ImuOp{};
  if (op.kind == ImuOpKind::kNone) return false;
  // Every write attempt uses up its sequence number, as bench imu_check SendPacket() does.
  if (op.kind == ImuOpKind::kWrite) ++seq_[ShtpParser::kChannelControl];
  if (status != I2cStatus::kOk) {
    if (op.kind == ImuOpKind::kProbe && phase_ == Phase::kProbePrimary &&
        status == I2cStatus::kNak) {
      phase_ = Phase::kProbeSecondary;  // nobody at 0x4A: try 0x4B
      return false;
    }
    ++counters_.i2c_failures;
    if (status == I2cStatus::kBusStuck) ++counters_.bus_stuck;
    Fault(now_us);
    return false;
  }
  switch (op.kind) {
    case ImuOpKind::kProbe:
      address_ = op.address;
      parser_.Reset();
      phase_ = Phase::kDrain;
      deadline_us_ = now_us + config::kImuDrainMs * kUsPerMs;
      not_before_us_ = 0;
      return false;
    case ImuOpKind::kWrite:
      AfterWrite(now_us, op.worst_us);
      return false;
    case ImuOpKind::kRead:
      return AfterRead(rx, op.bytes, now_us);
    case ImuOpKind::kNone:
      break;
  }
  return false;
}

// start_us is when the write started; it ended by start_us + worst_us (its normal worst time).
// The command gap counts from that end, like bench imu_check's delay(10) after
// endTransmission().
void ImuSequencer::AfterWrite(uint64_t start_us, uint32_t worst_us) {
  const uint64_t gap_end_us = start_us + worst_us + config::kImuCommandGapMs * kUsPerMs;
  switch (phase_) {
    case Phase::kProductIdRequest:
      phase_ = Phase::kProductIdWait;
      deadline_us_ = start_us + config::kImuProductIdTimeoutMs * kUsPerMs;
      break;
    case Phase::kFeatureOrientation:
      phase_ = Phase::kFeatureGyro;
      not_before_us_ = gap_end_us;
      break;
    case Phase::kFeatureGyro:
      phase_ = Phase::kFeatureAccel;
      not_before_us_ = gap_end_us;
      break;
    case Phase::kFeatureAccel:
      EnterRun(start_us);
      not_before_us_ = gap_end_us;  // the bench's delay(10) after the last write too
      break;
    default:
      break;
  }
}

bool ImuSequencer::AfterRead(const uint8_t* rx, uint8_t n, uint64_t now_us) {
  if (pending_header_) {
    pending_header_ = false;
    switch (parser_.OnHeader(rx, now_us)) {
      case ShtpParser::Start::kError:
        ++counters_.protocol_errors;
        Fault(now_us);
        return false;
      case ShtpParser::Start::kEmpty:
        not_before_us_ = now_us + config::kImuIdlePollUs;  // from this read's start: a period
        return false;
      case ShtpParser::Start::kPacket:
        return false;  // its chunks follow, one per step
    }
    return false;
  }
  if (!parser_.OnChunk(rx, n)) return false;
  return OnPacket(now_us);
}

// A complete packet, read in `phase_`, its last chunk at now_us: the 200 ms rule counts from
// there (a read, not a sample time).
bool ImuSequencer::OnPacket(uint64_t now_us) {
  const uint8_t channel = parser_.channel();
  const uint8_t* head = parser_.head();
  const uint8_t head_len = parser_.head_bytes();
  switch (phase_) {
    case Phase::kDrain:
      return false;  // dropped
    case Phase::kProductIdWait:
      if (channel == ShtpParser::kChannelControl && DecodeProductId(head, head_len, &product_id_)) {
        phase_ = Phase::kFeatureOrientation;
        not_before_us_ = 0;
      }
      return false;  // anything else is ignored while waiting
    case Phase::kRun:
      break;
    default:
      return false;
  }
  if (channel == ShtpParser::kChannelExecutable && head_len > 0 &&
      head[0] == ShtpParser::kResetComplete) {
    ++counters_.device_resets;  // the BNO085 restarted: the features it ran are gone
    Fault(now_us);
    return false;
  }
  if (channel == ShtpParser::kChannelControl) {
    uint8_t id = 0;
    uint32_t interval_us = 0;
    if (DecodeFeatureResponse(head, head_len, &id, &interval_us)) {
      if (id == config::kImuOrientationReportId) granted_orientation_us_ = interval_us;
      if (id == ShtpParser::kReportGyroscope) granted_gyro_us_ = interval_us;
      if (id == ShtpParser::kReportAccelerometer) granted_accel_us_ = interval_us;
    }
    return false;
  }
  if (channel != ShtpParser::kChannelReports || parser_.orientations() == 0) return false;
  last_orientation_us_ = now_us;
  counters_.superseded += parser_.orientations() - 1u;
  return BuildSample();
}

bool ImuSequencer::BuildSample() {
  const Sh2Reading& o = parser_.orientation();
  const Sh2Reading& g = parser_.gyro();
  const Sh2Reading& a = parser_.accel();
  if (!Fresh(o, g, config::kImuGyroMaxAgeMs) || !Fresh(o, a, config::kImuAccelMaxAgeMs)) {
    ++counters_.stale_skips;
    return false;
  }
  // The four Q14 values of a unit quaternion: the norm is 1 up to rounding. A norm far from 1
  // is a corrupt report (04 §10: "a unit quaternion"). Written so that NaN fails it too.
  const float norm = sqrtf(o.v[0] * o.v[0] + o.v[1] * o.v[1] + o.v[2] * o.v[2] + o.v[3] * o.v[3]);
  if (!(fabsf(norm - 1.0f) <= config::kImuQuatNormTol)) {
    ++counters_.bad_quaternions;
    return false;
  }
  ImuSample s;
  s.stamp_us = o.sample_us;
  s.qx = o.v[0] / norm;  // (i, j, k, real) -> (x, y, z, w)
  s.qy = o.v[1] / norm;
  s.qz = o.v[2] / norm;
  s.qw = o.v[3] / norm;
  s.gx = g.v[0];
  s.gy = g.v[1];
  s.gz = g.v[2];
  s.ax = a.v[0];
  s.ay = a.v[1];
  s.az = a.v[2];
  s.accuracy = accuracy();
  sample_ = s;
  ++counters_.samples;
  return true;
}

// INIT from the start: a fresh probe. The sequence numbers go on (SHTP counts per channel).
void ImuSequencer::StartInit(uint64_t now_us) {
  phase_ = Phase::kProbePrimary;
  address_ = 0;
  parser_.Reset();
  not_before_us_ = 0;
  init_start_us_ = now_us;
  init_started_ = true;
}

void ImuSequencer::EnterRun(uint64_t now_us) {
  phase_ = Phase::kRun;
  parser_.Reset();  // nothing read in INIT counts as fresh
  last_orientation_us_ = now_us;
}

void ImuSequencer::Fault(uint64_t now_us) {
  phase_ = Phase::kFault;
  fault_us_ = now_us;
  parser_.Reset();
  not_before_us_ = 0;
  ++counters_.faults;
}

}  // namespace mitt::core
