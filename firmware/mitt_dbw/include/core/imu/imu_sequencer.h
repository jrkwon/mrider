// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// ImuSequencer (04 §10, 06 §4.2): the decisions of the BNO085 reader, without I2C. The SessionFsm
// shape: hal::ImuReader asks Next() for this step's I2C transaction, does it only when it fits
// before the next tick (ImuStepFits), and hands the result to Report(). One step per loop pass
// (06 §5.1).
//
//   INIT   one transaction per step, from the loop only -- never in setup(), where bench
//          imu_check's 1-2 s of waiting would trip the watchdog (04 §2, §10):
//            probe 0x4A (NAK: probe 0x4B) -> drain the start-up packets for kImuDrainMs, whole
//            packets only -> product ID request -> its answer (F8) within kImuProductIdTimeoutMs ->
//            Set Feature orientation (0x08) and gyro (0x02) every kImuReportIntervalUs and accel
//            (0x01) every kImuAccelIntervalUs, each write followed by kImuCommandGapMs without
//            I2C -> RUN. Not in RUN kImuInitMaxMs after INIT began: FAULT.
//   RUN    a 4 B header read, then the packet's chunks (ShtpParser). A chunk is as long as the
//          packet wants (<= kImuChunkBytes) but no longer than fits the time left before the
//          tick, and never under its header + 1 byte: a packet always gets on, so a long one is
//          never stuck waiting for a gap a 32 B read fits into. After an empty header the next
//          one starts kImuIdlePollUs after it. At the end of a channel 3 packet with an orientation
//          report: a new sample to publish ONCE, if the gyro is within kImuGyroMaxAgeMs and the
//          accel within kImuAccelMaxAgeMs of it (sample times) and the quaternion is sound;
//          otherwise that sample is skipped, counted, no fault (04 §10 publish rule). Several
//          orientation reports in one packet: the last one, the others counted as superseded
//          (one step, one publish: 06 §5.1).
//   FAULT  any I2C failure (kNak, kShort, kBusStuck; only the 0x4A probe's NAK is not one), an
//          SHTP length error, a reset complete from the BNO085 while in RUN (its features are
//          gone), kImuNoReportFaultMs without an orientation report in RUN, no product ID in
//          time, or INIT not done in kImuInitMaxMs. No I2C; INIT again after kImuRetryMs, from
//          the probe. INIT and FAULT publish nothing, so a stale sample is never sent again
//          (04-firmware.md "On a fault").
// Next() applies the time rules first, without I2C. So FAULT -> INIT runs with no time left
// before the tick (06 §9 trap 1), and the transaction Next() returns is the one ImuStepFits()
// measures and ImuReader does (trap 2): no separate CanStartStep().
// The IMU informs nobody else: no Supervisor input, no ESTOP from the IMU (04 §10).

#pragma once

#include <stdint.h>

#include "config/mitt_config.h"
#include "core/imu/shtp_parser.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {

// imu_state (04 §9.3).
enum class ImuState : uint8_t { kInit = 0, kRun = 1, kFault = 2 };

enum class ImuOpKind : uint8_t {
  kNone,   // nothing this step (FAULT, a wait, or nothing fits)
  kProbe,  // address only, then STOP (I2cBus::Probe)
  kWrite,  // `bytes` from `tx`, then STOP (I2cBus::Write)
  kRead,   // `bytes` into the reader's buffer, then STOP (I2cBus::Read)
};

// One step's I2C transaction.
struct ImuOp {
  ImuOpKind kind = ImuOpKind::kNone;
  uint8_t address = 0;
  uint8_t bytes = 0;            // data bytes read or written; the address byte not counted
  const uint8_t* tx = nullptr;  // kWrite: the bytes, valid until the next Next()
  uint32_t worst_us = 0;        // normal worst time, ImuStepWorstUs(bytes); 0 for kNone
};

// One SCL bit [ns] in the worst case: the nominal period at kImuI2cHz (at most 1e9 / kImuI2cHz,
// config) plus the SCL rise time, which LPI2C adds to every bit (config kImuSclRiseNs).
constexpr uint32_t ImuBitNs() {
  return (1000000000u + config::kImuI2cHz - 1) / config::kImuI2cHz + config::kImuSclRiseNs;
}

// Normal worst time of a transaction with data_bytes plus the address byte, 9 bits each of
// ImuBitNs(), plus the fixed part (04 §10 step table, with the rise time): at 100 kHz a probe
// 0.21 ms, a header 0.64 ms, a 21 B Set Feature 2.48 ms, a 32 B chunk 3.66 ms.
constexpr uint32_t ImuStepWorstUs(uint32_t data_bytes) {
  return ((data_bytes + 1) * config::kI2cBitsPerByte * ImuBitNs() + 999u) / 1000u +
         config::kImuStepOverheadUs;
}

// 04 §3.1: a step starts only when its normal worst time + kImuStepMarginUs fits before the
// next tick.
constexpr bool ImuStepFits(const ImuOp& op, uint32_t remaining_us) {
  return op.kind != ImuOpKind::kNone && remaining_us >= op.worst_us + config::kImuStepMarginUs;
}

// The most data bytes of a transaction that still fits with remaining_us before the next tick:
// ImuStepFits() holds for this many and fails for one more. 0 also when not even the address
// byte fits. Capped at 255 (ImuOp::bytes).
constexpr uint32_t ImuMaxBytesThatFit(uint32_t remaining_us) {
  const uint32_t fixed_us = config::kImuStepOverheadUs + config::kImuStepMarginUs;
  if (remaining_us <= fixed_us) return 0;
  // ceil(x) <= b for an integer b exactly when x <= b: (n + 1) bytes fit while
  // (n + 1) * 9 * bit_ns <= (remaining - fixed) * 1000.
  const uint64_t with_address = uint64_t{remaining_us - fixed_us} * 1000u /
                                (uint64_t{config::kI2cBitsPerByte} * ImuBitNs());
  if (with_address == 0) return 0;
  return with_address - 1 > UINT8_MAX ? UINT8_MAX : static_cast<uint32_t>(with_address - 1);
}

// 04 §3.1: the IMU gets what a tick pass leaves after the tick, the session step and the status
// publish (config::kLoopBeforeImuUs). The smallest chunk (its header + 1 byte) must fit there,
// or a packet could stop half read; and so must the longest INIT write, or INIT would never end
// (kImuInitMaxMs would then turn it into FAULT, again and again). A full 32 B chunk need not:
// shorter chunks take its place (ImuSequencer::Op()).
static_assert(config::kLoopBeforeImuUs + ImuStepWorstUs(ShtpParser::kHeaderBytes + 1) +
                      config::kImuStepMarginUs <=
                  config::kTickUs,
              "the smallest chunk must fit in a tick pass after the tick, or a packet can stall");
static_assert(config::kLoopBeforeImuUs + ImuStepWorstUs(ShtpParser::kSetFeatureWriteBytes) +
                      config::kImuStepMarginUs <=
                  config::kTickUs,
              "a Set Feature write must fit in a tick pass after the tick, or INIT never ends");

struct ImuCounters {
  uint32_t samples = 0;          // handed out for publishing
  uint32_t stale_skips = 0;      // orientation without a fresh gyro or accel: not published
  uint32_t bad_quaternions = 0;  // norm off by more than kImuQuatNormTol: not published
  uint32_t superseded = 0;       // earlier orientation reports of a packet
  uint32_t faults = 0;           // entries into FAULT, of which:
  uint32_t i2c_failures = 0;     //   an I2C result other than kOk
  uint32_t bus_stuck = 0;        //     ... kBusStuck (the X25 case)
  uint32_t protocol_errors = 0;  //   an SHTP length above kImuPacketMaxBytes
  uint32_t device_resets = 0;    //   a reset complete in RUN
  uint32_t report_timeouts = 0;  //   no orientation report for kImuNoReportFaultMs
  uint32_t product_id_timeouts = 0;
  uint32_t init_timeouts = 0;  //   INIT not in RUN within kImuInitMaxMs
};

class ImuSequencer {
 public:
  enum class Phase : uint8_t {
    kProbePrimary,  // INIT ...
    kProbeSecondary,
    kDrain,
    kProductIdRequest,
    kProductIdWait,
    kFeatureOrientation,
    kFeatureGyro,
    kFeatureAccel,  // ... INIT
    kRun,
    kFault,
  };

  // This step's transaction at now_us with remaining_us before the next tick, after the time
  // rules (which need no time left). kNone: nothing to do now. A chunk read is cut to what fits
  // remaining_us; the caller still checks ImuStepFits() (a header, a write or the smallest
  // chunk may not fit).
  ImuOp Next(uint64_t now_us, uint32_t remaining_us);

  // The result of the transaction the last Next() returned, started at that now_us. rx holds the
  // bytes of a kRead (op.bytes; read only when status is kOk). True: sample() is a new sample,
  // to be published once.
  bool Report(I2cStatus status, const uint8_t* rx, uint64_t now_us);

  ImuState state() const;
  Phase phase() const { return phase_; }
  uint8_t address() const { return address_; }  // the BNO085 that answered; 0 before
  const ImuSample& sample() const { return sample_; }
  uint8_t accuracy() const;  // packed like ImuSample::accuracy, from the latest reports
  const Sh2ProductId& product_id() const { return product_id_; }
  // The interval the BNO085 granted for report_id (its Get Feature Response); 0 before one came.
  uint32_t granted_interval_us(uint8_t report_id) const;
  const ImuCounters& counters() const { return counters_; }
  const ShtpParser& parser() const { return parser_; }

 private:
  void ApplyTimeRules(uint64_t now_us);
  ImuOp Op(uint64_t now_us, uint32_t remaining_us);
  bool AfterRead(const uint8_t* rx, uint8_t n, uint64_t now_us);
  void AfterWrite(uint64_t start_us, uint32_t worst_us);
  bool OnPacket(uint64_t now_us);
  bool BuildSample();
  void StartInit(uint64_t now_us);
  void EnterRun(uint64_t now_us);
  void Fault(uint64_t now_us);

  Phase phase_ = Phase::kProbePrimary;
  ImuOp pending_;                // the last Next()'s transaction
  bool pending_header_ = false;  // that kRead is a 4 B header read
  uint8_t address_ = 0;
  uint64_t not_before_us_ = 0;               // no transaction before (command gap, idle poll)
  uint64_t deadline_us_ = 0;                 // drain end, or the product ID deadline
  uint64_t fault_us_ = 0;                    // FAULT entry
  uint64_t init_start_us_ = 0;               // INIT began (kImuInitMaxMs)
  bool init_started_ = false;                // init_start_us_ is set: false until the first
                                             // Next() after boot, which starts the boot INIT
  uint64_t last_orientation_us_ = 0;         // RUN: when the last orientation report was read
  uint8_t seq_[ShtpParser::kChannels] = {};  // host -> device sequence numbers, per channel
  uint8_t tx_[ShtpParser::kSetFeatureWriteBytes] = {};
  ShtpParser parser_;
  ImuSample sample_;
  Sh2ProductId product_id_;
  uint32_t granted_orientation_us_ = 0;
  uint32_t granted_gyro_us_ = 0;
  uint32_t granted_accel_us_ = 0;
  ImuCounters counters_;
};

}  // namespace mitt::core
