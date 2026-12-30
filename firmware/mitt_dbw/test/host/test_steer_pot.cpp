// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// The steering pot (team [POLICY] 2026-12-19, config::SteerSensor::kPot): core::PotSampleFromReads
// (the trimmed mean, the rails, the spread), then the pot through the decisions that did not
// change for it: SteerGeometry with vehicle 2's pot constants, ZeroGate's 0.5 s within 0.2 deg in
// pot counts, and AngleCheck / FAULT_ENCODER when the pot's wire comes off and back.
//   ./test/host/run_host_tests.sh

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "check.h"
#include "config/mitt_config.h"
#include "core/calibration/steer_geometry.h"
#include "core/calibration/zero_gate.h"
#include "core/input/pot_sample.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "sim/logic_rig.h"
#include "sim/vehicle_fixture.h"

namespace {

using mitt::config::kPotAdcMax;
using mitt::config::kPotRailMarginCounts;
using mitt::config::kPotSpreadMaxCounts;
using mitt::config::kTickUs;
using mitt::core::AngleSample;
using mitt::core::ComputeSteerGeometry;
using mitt::core::EstopPhase;
using mitt::core::I2cStatus;
using mitt::core::kFaultEncoder;
using mitt::core::kRadPerDeg;
using mitt::core::PotReads;
using mitt::core::PotSampleFromReads;
using mitt::core::SteerGeometry;
using mitt::core::VehicleParams;
using mitt::core::ZeroDecision;
using mitt::core::ZeroGate;
using mitt::core::ZeroReject;
using mitt::test::kPotC0;
using mitt::test::LogicRig;
using mitt::test::Vehicle2Pot;

constexpr uint32_t kReadUs = 150;

bool Near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

PotReads Flat(uint16_t value) {
  PotReads r;
  r.fill(value);
  return r;
}

// A pot sample whose reads all gave `value`.
AngleSample Pot(uint16_t value) {
  PotReads r = Flat(value);
  return PotSampleFromReads(r, kReadUs);
}

bool EncoderFault(const LogicRig& rig) { return (rig.out.status.faults & kFaultEncoder) != 0; }

// ---- PotSampleFromReads -----------------------------------------------------------------------

void test_flat_reads_give_their_value_and_sensor_ok() {
  const AngleSample s = Pot(kPotC0);
  CHECK(s.status == I2cStatus::kOk);
  CHECK(s.magnet_ok);
  CHECK(s.raw == kPotC0);
  CHECK(s.read_us == kReadUs);
}

void test_middle_reads_are_averaged_and_rounded() {
  PotReads r;
  for (size_t i = 0; i < r.size(); ++i) r[i] = (i % 2 == 0) ? 3461 : 3462;  // 16 of each
  CHECK(PotSampleFromReads(r, kReadUs).raw == 3462);                       // 3461.5 rounds up
  // Sorted: 20 x 3461, then 12 x 3462. The averaged reads [8, 24): 12 x 3461 and 4 x 3462.
  for (size_t i = 0; i < r.size(); ++i) r[i] = (i < 20) ? 3461 : 3462;
  CHECK(PotSampleFromReads(r, kReadUs).raw == 3461);  // 3461.25
  // Sorted: 4 x 3461, then 28 x 3462. The averaged reads: all 3462.
  for (size_t i = 0; i < r.size(); ++i) r[i] = (i < 4) ? 3461 : 3462;
  CHECK(PotSampleFromReads(r, kReadUs).raw == 3462);
}

void test_order_of_the_reads_does_not_matter() {
  PotReads up, down;
  for (size_t i = 0; i < up.size(); ++i) {
    up[i] = static_cast<uint16_t>(3440 + i);
    down[up.size() - 1 - i] = static_cast<uint16_t>(3440 + i);
  }
  // 3440..3471: the averaged reads are 3448..3463, mean 3455.5.
  CHECK(PotSampleFromReads(up, kReadUs).raw == 3456);
  CHECK(PotSampleFromReads(down, kReadUs).raw == 3456);
  CHECK(PotSampleFromReads(up, kReadUs).magnet_ok);  // spread 15
}

void test_spikes_at_either_end_are_dropped() {
  PotReads r = Flat(kPotC0);
  for (size_t i = 0; i < 8; ++i) {  // kPotTrimEach at each end
    r[i] = 0;
    r[r.size() - 1 - i] = kPotAdcMax;
  }
  AngleSample s = PotSampleFromReads(r, kReadUs);
  CHECK(s.magnet_ok);
  CHECK(s.raw == kPotC0);
  // A ninth spike on one side reaches the averaged reads: too wide.
  r = Flat(kPotC0);
  for (size_t i = 0; i < 9; ++i) r[i] = kPotAdcMax;
  s = PotSampleFromReads(r, kReadUs);
  CHECK(!s.magnet_ok);
}

void test_a_value_at_a_rail_is_a_wire_off_or_a_short() {
  CHECK(!Pot(0).magnet_ok);
  CHECK(!Pot(kPotRailMarginCounts).magnet_ok);
  CHECK(Pot(kPotRailMarginCounts + 1).magnet_ok);
  CHECK(Pot(kPotAdcMax - kPotRailMarginCounts - 1).magnet_ok);
  CHECK(!Pot(kPotAdcMax - kPotRailMarginCounts).magnet_ok);
  CHECK(!Pot(kPotAdcMax).magnet_ok);
  CHECK(Pot(0).status == I2cStatus::kOk);  // never a failed read, so reads never rest
}

void test_averaged_reads_further_apart_than_the_limit_are_not_steady() {
  constexpr uint16_t kLow = 3400;
  // Sorted: 16 x kLow, then 16 x high. The averaged reads are 8 of each.
  PotReads r = Flat(kLow);
  for (size_t i = 16; i < r.size(); ++i) r[i] = kLow + kPotSpreadMaxCounts;
  CHECK(PotSampleFromReads(r, kReadUs).magnet_ok);
  r = Flat(kLow);
  for (size_t i = 16; i < r.size(); ++i) r[i] = kLow + kPotSpreadMaxCounts + 1;
  CHECK(!PotSampleFromReads(r, kReadUs).magnet_ok);
}

// ---- SteerGeometry with vehicle 2's pot constants ----------------------------------------------

void test_vehicle_2_pot_constants_are_calibrated_for_c0_3224_to_3708() {
  const VehicleParams v = Vehicle2Pot();
  const SteerGeometry g = ComputeSteerGeometry(v, kPotC0);
  CHECK(g.valid);
  CHECK(Near(g.theta_left_deg, 15.55f, 0.01f));    // k (3709 - 3499)
  CHECK(Near(g.theta_right_deg, -20.43f, 0.01f));  // k (3223 - 3499)
  CHECK(ComputeSteerGeometry(v, 3224).valid);
  CHECK(ComputeSteerGeometry(v, 3708).valid);
  CHECK(!ComputeSteerGeometry(v, 3223).valid);
  CHECK(!ComputeSteerGeometry(v, 3709).valid);
  CHECK(!ComputeSteerGeometry(v, 2048).valid);  // a c0 saved for the AS5600: zero again
  // c0 where the placeholder end angles put straight ahead: the ends are those angles.
  const SteerGeometry e = ComputeSteerGeometry(v, 3499);
  CHECK(Near(e.theta_left_deg, 15.52f, 0.05f));
  CHECK(Near(e.theta_right_deg, -20.46f, 0.05f));
}

// ---- ZeroGate in pot counts -------------------------------------------------------------------

// 0.5 s within 0.2 deg (kZeroStableDeg): 2 counts with the pot k (0.148 deg), not 3 (0.222 deg).
// This is the per-tick noise the pot sample must stay under for the zero service.
void test_zero_takes_pot_noise_of_2_counts_but_not_3() {
  for (uint16_t noise : {uint16_t{2}, uint16_t{3}}) {
    ZeroGate gate(Vehicle2Pot());
    uint64_t now_us = 0;
    for (int i = 0; i < 125; ++i) {  // 600 ms
      now_us += kTickUs;
      const uint16_t raw = static_cast<uint16_t>(kPotC0 + (i % 2) * noise);
      gate.Update(Pot(raw), EstopPhase::kPressed, false, now_us);
    }
    const ZeroDecision d = gate.Decide(EstopPhase::kPressed, true, true, false);
    if (noise == 2) {
      CHECK(d.ok);
    } else {
      CHECK(d.reason == ZeroReject::kNotStable);
    }
  }
}

void test_zero_rejects_a_pot_at_a_rail_as_no_reading() {
  ZeroGate gate(Vehicle2Pot());
  uint64_t now_us = 0;
  for (int i = 0; i < 125; ++i) {
    now_us += kTickUs;
    gate.Update(Pot(0), EstopPhase::kPressed, true, now_us);
  }
  CHECK(gate.Decide(EstopPhase::kPressed, true, true, false).reason == ZeroReject::kNoReading);
}

// ---- The pot through DbwLogic, as app::Firmware drives it -------------------------------------

void test_pot_status_angle_is_k_times_the_counts_from_c0() {
  LogicRig rig(Vehicle2Pot());
  rig.angle = Pot(kPotC0);
  rig.Boot(kPotC0);
  rig.Run(250);
  CHECK(rig.logic.angle_check().ok());
  CHECK(!EncoderFault(rig));
  CHECK(Near(rig.out.status.steering_angle, 0.0f, 1e-6f));
  rig.angle = Pot(kPotC0 + 35);  // toward the left lock: + (calibration.md §1.2)
  rig.Run(50);
  const float expect_rad = 35.0f * rig.vehicle.k_deg_per_count * kRadPerDeg;  // ~2.58 deg
  CHECK(Near(rig.out.status.steering_angle, expect_rad, 1e-5f));
  CHECK(rig.logic.angle_check().ok());  // 35 counts in one tick is within the rate limit
}

void test_pot_wire_off_faults_at_once_and_back_in_place_recovers_after_200_ms() {
  LogicRig rig(Vehicle2Pot());
  rig.angle = Pot(kPotC0);
  rig.Boot(kPotC0);
  rig.Run(250);
  CHECK(rig.logic.angle_check().ok());
  rig.angle = Pot(0);  // OUT off and the pin at a rail
  rig.Tick();
  CHECK(!rig.logic.angle_check().ok());
  CHECK(EncoderFault(rig));
  rig.Run(100);
  rig.angle = Pot(kPotC0 + 2);  // back, within the noise
  rig.Run(150);
  CHECK(EncoderFault(rig));
  rig.Run(60);
  CHECK(rig.logic.angle_check().ok());
  CHECK(!EncoderFault(rig));
  CHECK(!rig.logic.angle_check().reference_latched());
}

void test_pot_back_more_than_1_deg_away_latches_the_reference() {
  LogicRig rig(Vehicle2Pot());
  rig.angle = Pot(kPotC0);
  rig.Boot(kPotC0);
  rig.Run(250);
  rig.angle = Pot(kPotAdcMax);  // GND off: the wiper at the top rail
  rig.Run(100);
  rig.angle = Pot(kPotC0 + 20);  // back 1.48 deg away: may have slipped on its shaft
  rig.Run(300);
  CHECK(rig.logic.angle_check().reference_latched());
  CHECK(!rig.logic.angle_check().ok());
  CHECK(EncoderFault(rig));
}

}  // namespace

int main() {
  RUN_TEST(test_flat_reads_give_their_value_and_sensor_ok);
  RUN_TEST(test_middle_reads_are_averaged_and_rounded);
  RUN_TEST(test_order_of_the_reads_does_not_matter);
  RUN_TEST(test_spikes_at_either_end_are_dropped);
  RUN_TEST(test_a_value_at_a_rail_is_a_wire_off_or_a_short);
  RUN_TEST(test_averaged_reads_further_apart_than_the_limit_are_not_steady);
  RUN_TEST(test_vehicle_2_pot_constants_are_calibrated_for_c0_3224_to_3708);
  RUN_TEST(test_zero_takes_pot_noise_of_2_counts_but_not_3);
  RUN_TEST(test_zero_rejects_a_pot_at_a_rail_as_no_reading);
  RUN_TEST(test_pot_status_angle_is_k_times_the_counts_from_c0);
  RUN_TEST(test_pot_wire_off_faults_at_once_and_back_in_place_recovers_after_200_ms);
  RUN_TEST(test_pot_back_more_than_1_deg_away_latches_the_reference);
  return TestSummary("test_steer_pot");
}
