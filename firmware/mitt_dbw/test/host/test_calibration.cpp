// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Calibration (04 §4.1, §9.2, 06 §8): steer_geometry (c0 -> end angles, limits, AngleCheck range),
// c0_record (the Stage 0 EEPROM format, a missing or corrupt record = "not calibrated") and
// ZeroGate (the zero service checks: E-stop PRESSED, ESTOP-NEUTRAL, gate LOW, 0.5 s within
// 0.2 deg, and the end check when the angle reference latch is set).
//   ./test/host/run_host_tests.sh

#include <math.h>
#include <stdint.h>
#include <string.h>

#include <optional>

#include "check.h"
#include "config/mitt_config.h"
#include "core/calibration/c0_record.h"
#include "core/calibration/steer_geometry.h"
#include "core/calibration/zero_gate.h"
#include "core/dbw_logic.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "sim/logic_rig.h"
#include "sim/vehicle_fixture.h"

namespace {

using mitt::config::kTickUs;
using mitt::core::AngleSample;
using mitt::core::BootInputs;
using mitt::core::C0Record;
using mitt::core::ComputeSteerGeometry;
using mitt::core::DbwLogic;
using mitt::core::EstopPhase;
using mitt::core::I2cStatus;
using mitt::core::MakeC0Record;
using mitt::core::ParseC0Record;
using mitt::core::SteerGeometry;
using mitt::core::TickInputs;
using mitt::core::VehicleParams;
using mitt::core::WrapCounts;
using mitt::core::ZeroDecision;
using mitt::core::ZeroGate;
using mitt::core::ZeroReject;
using mitt::test::Failed;
using mitt::test::Good;
using mitt::test::kC0;
using mitt::test::LogicRig;
using mitt::test::NegativeK;
using mitt::test::NoMagnet;
using mitt::test::Vehicle2Like;

constexpr float kK = 360.0f / 4096.0f;

bool Near(float a, float b, float tol = 1e-4f) { return fabsf(a - b) <= tol; }

// ---- steer_geometry ---------------------------------------------------------------------------

void test_end_angles_come_from_the_raw_ends_and_c0() {
  const SteerGeometry g = ComputeSteerGeometry(Vehicle2Like(), kC0);
  CHECK(g.valid);
  CHECK(Near(g.theta_left_deg, kK * (2225 - 2048)));   // +15.56 deg
  CHECK(Near(g.theta_right_deg, kK * (1815 - 2048)));  // -20.48 deg
}

void test_lines_lie_inside_each_end() {
  const SteerGeometry g = ComputeSteerGeometry(Vehicle2Like(), kC0);
  // 04 §6: target limit end - 1.5 deg, LIM end - 1 deg, runaway end - 0.5 deg; 04 §4.1: +-3 deg.
  CHECK(Near(g.target_left_deg, g.theta_left_deg - 1.5f));
  CHECK(Near(g.target_right_deg, g.theta_right_deg + 1.5f));
  CHECK(Near(g.lim_left_deg, g.theta_left_deg - 1.0f));
  CHECK(Near(g.lim_right_deg, g.theta_right_deg + 1.0f));
  CHECK(Near(g.runaway_left_deg, g.theta_left_deg - 0.5f));
  CHECK(Near(g.runaway_right_deg, g.theta_right_deg + 0.5f));
  CHECK(Near(g.check_max_deg, g.theta_left_deg + 3.0f));
  CHECK(Near(g.check_min_deg, g.theta_right_deg - 3.0f));
}

void test_rezero_moves_limits() {
  // A zero 10 counts to the left moves every line 10 counts to the right: the limits follow the
  // real ends instead of staying at stored angles (04 §4.1).
  const SteerGeometry a = ComputeSteerGeometry(Vehicle2Like(), kC0);
  const SteerGeometry b = ComputeSteerGeometry(Vehicle2Like(), uint16_t{kC0 + 10});
  const float shift = -10 * kK;
  CHECK(Near(b.theta_left_deg - a.theta_left_deg, shift));
  CHECK(Near(b.theta_right_deg - a.theta_right_deg, shift));
  CHECK(Near(b.target_left_deg - a.target_left_deg, shift));
  CHECK(Near(b.target_right_deg - a.target_right_deg, shift));
  CHECK(Near(b.lim_left_deg - a.lim_left_deg, shift));
  CHECK(Near(b.check_min_deg - a.check_min_deg, shift));
}

// K1 default (04 §6, §11): full stick = the smaller target limit, the same angle both ways. It
// follows a re-zero like every other line.
void test_stick_scale_is_the_smaller_target_limit_and_follows_a_rezero() {
  const SteerGeometry g = ComputeSteerGeometry(Vehicle2Like(), kC0);
  CHECK(Near(g.stick_scale_deg, g.target_left_deg));  // 14.057 < 18.979
  CHECK(Near(g.stick_scale_deg, kK * 177 - 1.5f));
  const SteerGeometry left = ComputeSteerGeometry(Vehicle2Like(), kC0 + 40);  // ends 3.5 deg right
  CHECK(Near(left.stick_scale_deg, left.target_left_deg));
  CHECK(Near(left.stick_scale_deg, kK * (177 - 40) - 1.5f));  // 10.54 deg
  const SteerGeometry right = ComputeSteerGeometry(Vehicle2Like(), kC0 - 40);
  CHECK(Near(right.stick_scale_deg, -right.target_right_deg));  // now the right one is smaller
  CHECK(Near(right.stick_scale_deg, kK * (233 - 40) - 1.5f));   // 15.46 deg
  CHECK(ComputeSteerGeometry(Vehicle2Like(), std::nullopt).stick_scale_deg == 0.0f);
  CHECK(ComputeSteerGeometry(Vehicle2Like(), 2400).stick_scale_deg == 0.0f);  // not calibrated
  // A board that booted without c0 gets it with its first zero, through DbwLogic::ApplyC0.
  DbwLogic logic(Vehicle2Like());
  logic.Begin(BootInputs{std::nullopt, false});
  CHECK(logic.geometry().stick_scale_deg == 0.0f);
  logic.ApplyC0(kC0 + 40, false);
  CHECK(Near(logic.geometry().stick_scale_deg, left.stick_scale_deg));
}

void test_first_zero_creates_the_limits() {
  const SteerGeometry none = ComputeSteerGeometry(Vehicle2Like(), std::nullopt);
  CHECK(!none.has_c0);
  CHECK(!none.valid);
  CHECK(none.k_deg_per_count == kK);  // differences still work without c0
  const SteerGeometry first = ComputeSteerGeometry(Vehicle2Like(), kC0);
  CHECK(first.valid);
  CHECK(first.target_left_deg > 0.0f && first.target_right_deg < 0.0f);
}

void test_centre_outside_the_travel_is_not_calibrated() {
  CHECK(!ComputeSteerGeometry(Vehicle2Like(), uint16_t{2300}).valid);  // beyond c_L = 2225
  CHECK(!ComputeSteerGeometry(Vehicle2Like(), uint16_t{1700}).valid);  // beyond c_R = 1815
  CHECK(ComputeSteerGeometry(Vehicle2Like(), uint16_t{2200}).valid);
}

void test_negative_k_vehicle_has_theta_L_positive() {
  const SteerGeometry g = ComputeSteerGeometry(mitt::test::NegativeK(), kC0);
  CHECK(g.valid);
  CHECK(g.theta_left_deg > 0.0f && g.theta_right_deg < 0.0f);
}

void test_raw_differences_wrap_at_half_a_turn() {
  CHECK(WrapCounts(0) == 0);
  CHECK(WrapCounts(2047) == 2047);
  CHECK(WrapCounts(2048) == -2048);
  CHECK(WrapCounts(-2048) == -2048);
  CHECK(WrapCounts(-2049) == 2047);
  CHECK(WrapCounts(4090 - 10) == -16);
  CHECK(WrapCounts(10 - 4090) == 16);
  CHECK(WrapCounts(-4095) == 1);
}

// ---- c0_record --------------------------------------------------------------------------------

void test_c0_record_round_trips() {
  for (uint16_t c0 : {uint16_t{0}, uint16_t{2048}, uint16_t{4095}}) {
    const std::optional<uint16_t> back = ParseC0Record(MakeC0Record(c0));
    CHECK(back.has_value() && *back == c0);
  }
}

void test_record_saved_by_stage0_is_read_as_is() {
  // The bytes Stage 0 src/calibration.cpp wrote for c0 = 0x0123: magic "MDZ0" = 0x4D445A30, c0,
  // ~c0, little-endian (EEPROM.put of its Record).
  const uint8_t bytes[8] = {0x30, 0x5A, 0x44, 0x4D, 0x23, 0x01, 0xDC, 0xFE};
  C0Record r;
  memcpy(&r, bytes, sizeof(r));
  const std::optional<uint16_t> c0 = ParseC0Record(r);
  CHECK(c0.has_value() && *c0 == 0x0123);
  CHECK(mitt::config::kC0RecordAddress == 0);
}

void test_broken_record_is_not_calibrated() {
  C0Record erased;
  memset(&erased, 0xFF, sizeof(erased));  // never written: erased flash
  CHECK(!ParseC0Record(erased).has_value());

  C0Record wrong_magic = MakeC0Record(2048);
  wrong_magic.magic = 0x4D445A31;
  CHECK(!ParseC0Record(wrong_magic).has_value());

  C0Record half_written = MakeC0Record(2048);
  half_written.check = 0;
  CHECK(!ParseC0Record(half_written).has_value());

  C0Record out_of_range{mitt::config::kC0RecordMagic, 4096, static_cast<uint16_t>(~4096u)};
  CHECK(!ParseC0Record(out_of_range).has_value());
}

// ---- DbwLogic: the one ApplyC0 path -------------------------------------------------------------

// angle_ok after `ms` of good samples, as FAULT_ENCODER shows it (FAULT_RC_LOSS is set too: no
// transmitter in these tests).
bool TrustedAfter(DbwLogic& logic, uint16_t raw, uint32_t ms, uint64_t& now_us) {
  bool ok = false;
  for (uint32_t t = 0; t < ms * 1000u; t += mitt::config::kTickUs) {
    TickInputs in;
    now_us += mitt::config::kTickUs;
    in.now_us = now_us;
    in.angle = Good(raw);
    ok = (logic.Update(in).status.faults & mitt::core::kFaultEncoder) == 0;
  }
  return ok;
}

void test_boot_without_c0_is_not_calibrated() {
  DbwLogic logic(Vehicle2Like());
  logic.Begin(BootInputs{std::nullopt});
  uint64_t now = 0;
  CHECK(!TrustedAfter(logic, kC0, 1000, now));
  CHECK(!logic.geometry().valid);
}

void test_first_zero_after_boot_without_c0_makes_the_angle_usable() {
  DbwLogic logic(Vehicle2Like());
  logic.Begin(BootInputs{std::nullopt});
  uint64_t now = 0;
  TrustedAfter(logic, kC0, 300, now);
  logic.ApplyC0(kC0, /*end_check_ok=*/false);
  CHECK(logic.geometry().valid);
  CHECK(!TrustedAfter(logic, kC0, 190, now));  // the 200 ms start at the zero
  CHECK(TrustedAfter(logic, kC0, 20, now));
}

void test_rezero_restarts_the_200_ms_recovery() {
  DbwLogic logic(Vehicle2Like());
  logic.Begin(BootInputs{kC0});
  uint64_t now = 0;
  CHECK(TrustedAfter(logic, kC0, 300, now));
  logic.ApplyC0(uint16_t{kC0 + 5}, /*end_check_ok=*/false);
  TickInputs in;
  in.now_us = now + mitt::config::kTickUs;
  in.angle = Good(kC0);
  CHECK((logic.Update(in).status.faults & mitt::core::kFaultEncoder) != 0);
}

// ---- ZeroGate ---------------------------------------------------------------------------------

uint16_t Wrap(int32_t raw) { return static_cast<uint16_t>(((raw % 4096) + 4096) % 4096); }

// The middle of c_L and c_R as a raw value (the steering straight ahead, roughly).
uint16_t MidRaw(const VehicleParams& v) {
  return Wrap(v.raw_right + WrapCounts(static_cast<int32_t>(v.raw_left) - v.raw_right) / 2);
}

// A ZeroGate fed one sample per tick, 4.8 ms apart.
struct ZeroRig {
  explicit ZeroRig(const VehicleParams& vehicle = Vehicle2Like()) : v(vehicle), gate(vehicle) {}

  // `value_fault`: AngleCheck found a magnet, range or rate fault in the sample.
  void Step(const AngleSample& s, EstopPhase phase = EstopPhase::kPressed,
            bool value_fault = false) {
    now_us += kTickUs;
    gate.Update(s, phase, value_fault, now_us);
  }
  // The same raw value for `ms`.
  void Hold(uint16_t raw, uint32_t ms, EstopPhase phase = EstopPhase::kPressed) {
    for (uint32_t t = 0; t < ms * 1000u; t += kTickUs) Step(Good(raw), phase);
  }
  // Turning the steering by hand from `from` to `to`, 10 counts per tick, the short way round.
  void Turn(uint16_t from, uint16_t to, EstopPhase phase = EstopPhase::kPressed) {
    const int32_t total = WrapCounts(static_cast<int32_t>(to) - from);
    int32_t moved = 0;
    while (moved != total) {
      const int32_t left = total - moved;
      moved += left > 10 ? 10 : (left < -10 ? -10 : left);
      Step(Good(Wrap(from + moved)), phase);
    }
  }
  // With the E-stop pressed: to c_L + left_off, to c_R + right_off (counts), back to the middle,
  // then still for 0.52 s.
  void EndCheckTurn(int32_t left_off, int32_t right_off) {
    const uint16_t mid = MidRaw(v);
    const uint16_t left = Wrap(v.raw_left + left_off);
    const uint16_t right = Wrap(v.raw_right + right_off);
    Hold(mid, 50);
    Turn(mid, left);
    Turn(left, right);
    Turn(right, mid);
    Hold(mid, 520);
  }
  // A request with everything else in order: PRESSED, ESTOP-NEUTRAL, gate LOW.
  ZeroDecision Decide(bool latched = false) const {
    return gate.Decide(EstopPhase::kPressed, true, true, latched);
  }

  VehicleParams v;
  ZeroGate gate;
  uint64_t now_us = 0;
};

void test_zero_is_accepted_after_half_a_second_still_with_the_estop_pressed() {
  ZeroRig rig;
  rig.Hold(kC0 + 3, 480);
  CHECK(rig.Decide().reason == ZeroReject::kNotStable);
  CHECK(!rig.Decide().ok);
  rig.Hold(kC0 + 3, 30);
  const ZeroDecision d = rig.Decide();
  CHECK(d.ok);
  CHECK(d.reason == ZeroReject::kNone);
  CHECK(d.raw == kC0 + 3);  // the value to save is the latest reading
}

void test_zero_needs_the_estop_pressed() {
  ZeroRig rig;
  rig.Hold(kC0, 600);
  CHECK(rig.gate.Decide(EstopPhase::kHoldoff, true, true, false).reason == ZeroReject::kNotPressed);
  CHECK(rig.gate.Decide(EstopPhase::kReleased, true, true, false).reason ==
        ZeroReject::kNotPressed);
}

void test_still_time_counts_only_while_the_estop_is_pressed() {
  // The press cuts the motor power and may move the wheel: the 0.5 s start at the press.
  ZeroRig rig;
  rig.Hold(kC0, 1000, EstopPhase::kReleased);
  rig.Hold(kC0, 240);
  CHECK(rig.Decide().reason == ZeroReject::kNotStable);
  rig.Hold(kC0, 280);
  CHECK(rig.Decide().ok);
}

void test_zero_needs_estop_neutral_and_the_gate_low() {
  ZeroRig rig;
  rig.Hold(kC0, 600);
  CHECK(rig.gate.Decide(EstopPhase::kPressed, false, true, false).reason ==
        ZeroReject::kNotEstopNeutral);
  CHECK(rig.gate.Decide(EstopPhase::kPressed, true, false, false).reason ==
        ZeroReject::kGateNotLow);
  // the first failing check is the reason
  CHECK(rig.gate.Decide(EstopPhase::kReleased, false, false, true).reason ==
        ZeroReject::kNotPressed);
}

void test_zero_needs_a_reading_now_and_a_gap_restarts_the_half_second() {
  ZeroRig rig;
  rig.Hold(kC0, 600);
  rig.Step(NoMagnet(kC0));
  CHECK(rig.Decide().reason == ZeroReject::kNoReading);
  rig.Step(Failed(I2cStatus::kNak));
  CHECK(rig.Decide().reason == ZeroReject::kNoReading);
  rig.Step(AngleSample::Skipped());
  CHECK(rig.Decide().reason == ZeroReject::kNoReading);
  rig.Step(Good(kC0));
  CHECK(rig.Decide().reason == ZeroReject::kNotStable);
  rig.Hold(kC0, 510);
  CHECK(rig.Decide().ok);
}

void test_motion_over_0_2_deg_restarts_the_half_second() {
  // k = 360/4096 = 0.088 deg/count: 2 counts (0.18 deg) are still, 3 counts (0.26 deg) are not.
  ZeroRig jitter;
  for (int i = 0; i < 120; ++i) jitter.Step(Good(static_cast<uint16_t>(kC0 + (i % 3 ? 0 : 2))));
  CHECK(jitter.Decide().ok);

  ZeroRig moved;
  moved.Hold(kC0, 400);
  moved.Hold(kC0 + 3, 300);
  CHECK(moved.Decide().reason == ZeroReject::kNotStable);  // started over at +3, 300 ms ago
  moved.Hold(kC0 + 3, 210);
  CHECK(moved.Decide().ok);
}

void test_still_band_is_0_2_deg_in_counts_of_k() {
  VehicleParams fine = Vehicle2Like();
  fine.k_deg_per_count = 0.04f;  // a finer scale: 4 counts = 0.16 deg, 6 counts = 0.24 deg
  ZeroRig four(fine);
  for (int i = 0; i < 120; ++i) four.Step(Good(static_cast<uint16_t>(kC0 + (i % 2) * 4)));
  CHECK(four.Decide().ok);
  ZeroRig six(fine);
  for (int i = 0; i < 120; ++i) six.Step(Good(static_cast<uint16_t>(kC0 + (i % 2) * 6)));
  CHECK(six.Decide().reason == ZeroReject::kNotStable);
  // only |k| counts
  ZeroRig negative(NegativeK());
  for (int i = 0; i < 120; ++i) negative.Step(Good(static_cast<uint16_t>(kC0 + (i % 2) * 2)));
  CHECK(negative.Decide().ok);
}

void test_still_is_judged_across_the_raw_seam() {
  ZeroRig rig;
  for (int i = 0; i < 120; ++i) rig.Step(Good(i % 2 == 0 ? 4095 : 0));  // one count apart
  const ZeroDecision d = rig.Decide();
  CHECK(d.ok);
  CHECK(d.raw == 0 || d.raw == 4095);
}

void test_end_check_rejects_ends_1_deg_off() {
  // 04 §9.2 PC test. 1 deg = 11.4 counts of k = 360/4096; 11 counts = 0.97 deg.
  ZeroRig beyond;
  beyond.EndCheckTurn(+11, -11);  // both ends ~1 deg beyond c_L and c_R
  const ZeroDecision d = beyond.Decide(/*latched=*/true);
  CHECK(!d.ok);
  CHECK(d.reason == ZeroReject::kEndCheckFailed);
  CHECK(!d.end_check_ok);
  ZeroRig short_of;
  short_of.EndCheckTurn(-11, +11);  // both ends ~1 deg short of c_L and c_R
  CHECK(short_of.Decide(true).reason == ZeroReject::kEndCheckFailed);
  ZeroRig one_side;
  one_side.EndCheckTurn(0, -11);  // the left end right, the right end ~1 deg off
  CHECK(one_side.Decide(true).reason == ZeroReject::kEndCheckFailed);
}

void test_end_check_passes_within_0_5_deg() {
  ZeroRig rig;
  rig.EndCheckTurn(+5, -5);  // 0.44 deg beyond each end
  const ZeroDecision d = rig.Decide(/*latched=*/true);
  CHECK(d.ok);
  CHECK(d.end_check_ok);
  CHECK(d.raw == MidRaw(rig.v));
}

void test_rezero_without_the_latch_needs_no_end_check() {
  // 04 §9.2 PC test: the steering is not turned to the ends.
  ZeroRig rig;
  rig.Hold(kC0 + 4, 520);
  const ZeroDecision d = rig.Decide(/*latched=*/false);
  CHECK(d.ok);
  CHECK(!d.end_check_ok);  // so ApplyC0(raw, false) leaves any latch alone
  CHECK(rig.Decide(/*latched=*/true).reason == ZeroReject::kEndCheckFailed);
}

void test_ends_are_recorded_only_while_pressed() {
  ZeroRig rig;
  const uint16_t mid = MidRaw(rig.v);
  rig.Turn(mid, rig.v.raw_left, EstopPhase::kReleased);  // before the press: not recorded
  rig.Turn(rig.v.raw_left, rig.v.raw_right, EstopPhase::kReleased);
  rig.Turn(rig.v.raw_right, mid, EstopPhase::kReleased);
  rig.Hold(mid, 520);
  CHECK(rig.Decide(true).reason == ZeroReject::kEndCheckFailed);

  rig.EndCheckTurn(0, 0);
  CHECK(rig.Decide(true).ok);
  // a new press starts the ends over
  rig.Hold(mid, 50, EstopPhase::kHoldoff);
  rig.Hold(mid, 520);
  CHECK(rig.Decide(true).reason == ZeroReject::kEndCheckFailed);
}

// 04 §4.1, §9.2: the angle reference latch says the magnet may have turned on the shaft, so the
// ends count only since the last magnet, range or rate fault (AngleCheck's value fault). A faulty
// sample is not an end. A failed read alone keeps them (04 §12 X24).
void test_end_check_starts_over_at_a_value_fault_but_not_at_a_failed_read() {
  ZeroRig rig;
  const uint16_t mid = MidRaw(rig.v);
  rig.EndCheckTurn(0, 0);
  CHECK(rig.Decide(true).ok);
  rig.Step(Failed(I2cStatus::kNak));  // a failed read: the ends stay
  rig.Hold(mid, 520);
  CHECK(rig.gate.end_check_ok());
  CHECK(rig.Decide(true).ok);

  rig.Step(Good(mid), EstopPhase::kPressed, /*value_fault=*/true);  // e.g. a rate fault
  rig.Hold(mid, 520);
  CHECK(!rig.gate.end_check_ok());
  CHECK(rig.Decide(true).reason == ZeroReject::kEndCheckFailed);
  CHECK(rig.Decide(false).ok);  // without the latch no end check is needed

  // A faulty sample at c_L does not count as the left end; only the right end is reached.
  rig.Step(Good(rig.v.raw_left), EstopPhase::kPressed, /*value_fault=*/true);
  rig.Turn(mid, rig.v.raw_right);
  rig.Turn(rig.v.raw_right, mid);
  rig.Hold(mid, 520);
  CHECK(rig.Decide(true).reason == ZeroReject::kEndCheckFailed);

  rig.EndCheckTurn(0, 0);  // both ends turned again after the fault
  CHECK(rig.gate.end_check_ok());
  CHECK(rig.Decide(true).ok);
}

void test_end_check_finds_c_L_on_its_side_with_negative_k() {
  ZeroRig rig(NegativeK());  // c_L = 1871 below c_R = 2281
  rig.EndCheckTurn(0, 0);
  CHECK(rig.Decide(true).ok);
  ZeroRig off(NegativeK());
  off.EndCheckTurn(-11, +11);  // ~1 deg beyond each end, on its own side
  CHECK(off.Decide(true).reason == ZeroReject::kEndCheckFailed);
}

void test_end_check_works_across_the_raw_seam() {
  VehicleParams seam = Vehicle2Like();  // the travel crosses raw 0/4095
  seam.raw_right = 4000;
  seam.raw_left = 314;  // 4000 + 410, wrapped
  ZeroRig rig(seam);
  rig.EndCheckTurn(0, 0);
  CHECK(rig.Decide(true).ok);
  ZeroRig off(seam);
  off.EndCheckTurn(+11, 0);
  CHECK(off.Decide(true).reason == ZeroReject::kEndCheckFailed);
}

void test_reject_reasons_have_distinct_short_texts() {
  const ZeroReject all[] = {
      ZeroReject::kNone,           ZeroReject::kNotPressed, ZeroReject::kNotEstopNeutral,
      ZeroReject::kGateNotLow,     ZeroReject::kNoReading,  ZeroReject::kNotStable,
      ZeroReject::kEndCheckFailed, ZeroReject::kStoreFailed};
  const size_t n = sizeof(all) / sizeof(all[0]);
  for (size_t i = 0; i < n; ++i) {
    const char* text = mitt::core::ToText(all[i]);
    CHECK(text != nullptr);
    CHECK(strlen(text) > 0 && strlen(text) < 80);
    for (size_t j = 0; j < i; ++j) CHECK(strcmp(text, mitt::core::ToText(all[j])) != 0);
  }
}

// ---- DbwLogic: the zero request ----------------------------------------------------------------

// Turning the steering by hand in a LogicRig, 10 counts per tick.
void TurnLogic(LogicRig& rig, uint16_t from, uint16_t to) {
  const int32_t total = WrapCounts(static_cast<int32_t>(to) - from);
  int32_t moved = 0;
  while (moved != total) {
    const int32_t left = total - moved;
    moved += left > 10 ? 10 : (left < -10 ? -10 : left);
    rig.angle = Good(Wrap(from + moved));
    rig.Tick();
  }
}

void test_first_zero_without_c0_is_judged_on_raw_values() {
  LogicRig rig;
  rig.Boot(std::nullopt, /*pin20_high=*/false);  // no c0, E-stop pressed
  rig.angle = Good(2050);
  rig.Run(600);
  CHECK((rig.out.status.faults & mitt::core::kFaultEncoder) != 0);  // not calibrated
  const ZeroDecision d = rig.logic.CheckZeroRequest();
  CHECK(d.ok);
  CHECK(d.raw == 2050);
  rig.logic.ApplyC0(d.raw, d.end_check_ok);
  CHECK(rig.logic.geometry().valid);  // the limits exist from the first zero on
}

void test_zero_request_follows_the_live_state() {
  LogicRig rig;
  rig.Boot(kC0, /*pin20_high=*/false);
  rig.Run(600);
  CHECK(rig.logic.CheckZeroRequest().ok);
  rig.estop_high = true;  // released: the motor may be powered again
  rig.Run(30);
  CHECK(rig.logic.CheckZeroRequest().reason == ZeroReject::kNotPressed);
}

void test_only_an_end_check_zero_clears_the_reference_latch() {
  LogicRig rig;
  rig.Boot(kC0, /*pin20_high=*/false);
  rig.Run(300);
  // A magnet fault, then the value back 2 deg away: the angle reference latch (04 §4.1).
  rig.angle = NoMagnet(kC0);
  rig.Tick();
  const uint16_t moved = mitt::test::RawForDeg(rig.vehicle, kC0, 2.0f);
  rig.angle = Good(moved);
  rig.Run(520);  // still for 0.5 s, so the end check is the reason left
  CHECK(rig.logic.angle_check().reference_latched());
  CHECK(rig.logic.CheckZeroRequest().reason == ZeroReject::kEndCheckFailed);
  // A plain re-zero is refused while latched; turning to both ends while pressed passes.
  TurnLogic(rig, moved, rig.vehicle.raw_left);
  TurnLogic(rig, rig.vehicle.raw_left, rig.vehicle.raw_right);
  TurnLogic(rig, rig.vehicle.raw_right, moved);
  rig.Run(520);
  const ZeroDecision d = rig.logic.CheckZeroRequest();
  CHECK(d.ok);
  CHECK(d.end_check_ok);
  rig.logic.ApplyC0(d.raw, d.end_check_ok);
  CHECK(!rig.logic.angle_check().reference_latched());
  rig.Run(250);
  CHECK((rig.out.status.faults & mitt::core::kFaultEncoder) == 0);
}

// 04 §4.1, §9.2: the latch says the magnet may have turned on the shaft, so only ends read with
// the magnet where it is now may clear it. Ends turned before the fault, in the same press, are
// not: the end check starts over at every magnet, range or rate fault.
void test_ends_turned_before_a_magnet_fault_do_not_clear_the_reference_latch() {
  LogicRig rig;
  rig.Boot(kC0, /*pin20_high=*/false);  // the E-stop pressed all along
  rig.Run(300);
  TurnLogic(rig, kC0, rig.vehicle.raw_left);  // both ends, the magnet still right
  TurnLogic(rig, rig.vehicle.raw_left, rig.vehicle.raw_right);
  TurnLogic(rig, rig.vehicle.raw_right, kC0);
  rig.Run(100);
  rig.angle = NoMagnet(kC0);  // the cap is knocked: it turns 3 deg on the shaft
  rig.Tick();
  const uint16_t shifted = mitt::test::RawForDeg(rig.vehicle, kC0, -3.0f);
  rig.angle = Good(shifted);
  rig.Run(600);
  CHECK(rig.logic.angle_check().reference_latched());
  ZeroDecision d = rig.logic.CheckZeroRequest();
  CHECK(d.reason == ZeroReject::kEndCheckFailed);
  CHECK(!d.end_check_ok);
  // Turned to both ends again: c_L and c_R now read 3 deg off, so it is still refused.
  const int32_t off = WrapCounts(static_cast<int32_t>(shifted) - kC0);
  TurnLogic(rig, shifted, Wrap(rig.vehicle.raw_left + off));
  TurnLogic(rig, Wrap(rig.vehicle.raw_left + off), Wrap(rig.vehicle.raw_right + off));
  TurnLogic(rig, Wrap(rig.vehicle.raw_right + off), shifted);
  rig.Run(520);
  d = rig.logic.CheckZeroRequest();
  CHECK(d.reason == ZeroReject::kEndCheckFailed);
  CHECK(rig.logic.angle_check().reference_latched());
}

}  // namespace

int main() {
  RUN_TEST(test_end_angles_come_from_the_raw_ends_and_c0);
  RUN_TEST(test_lines_lie_inside_each_end);
  RUN_TEST(test_rezero_moves_limits);
  RUN_TEST(test_stick_scale_is_the_smaller_target_limit_and_follows_a_rezero);
  RUN_TEST(test_first_zero_creates_the_limits);
  RUN_TEST(test_centre_outside_the_travel_is_not_calibrated);
  RUN_TEST(test_negative_k_vehicle_has_theta_L_positive);
  RUN_TEST(test_raw_differences_wrap_at_half_a_turn);
  RUN_TEST(test_c0_record_round_trips);
  RUN_TEST(test_record_saved_by_stage0_is_read_as_is);
  RUN_TEST(test_broken_record_is_not_calibrated);
  RUN_TEST(test_boot_without_c0_is_not_calibrated);
  RUN_TEST(test_first_zero_after_boot_without_c0_makes_the_angle_usable);
  RUN_TEST(test_rezero_restarts_the_200_ms_recovery);
  RUN_TEST(test_zero_is_accepted_after_half_a_second_still_with_the_estop_pressed);
  RUN_TEST(test_zero_needs_the_estop_pressed);
  RUN_TEST(test_still_time_counts_only_while_the_estop_is_pressed);
  RUN_TEST(test_zero_needs_estop_neutral_and_the_gate_low);
  RUN_TEST(test_zero_needs_a_reading_now_and_a_gap_restarts_the_half_second);
  RUN_TEST(test_motion_over_0_2_deg_restarts_the_half_second);
  RUN_TEST(test_still_band_is_0_2_deg_in_counts_of_k);
  RUN_TEST(test_still_is_judged_across_the_raw_seam);
  RUN_TEST(test_end_check_rejects_ends_1_deg_off);
  RUN_TEST(test_end_check_passes_within_0_5_deg);
  RUN_TEST(test_rezero_without_the_latch_needs_no_end_check);
  RUN_TEST(test_ends_are_recorded_only_while_pressed);
  RUN_TEST(test_end_check_starts_over_at_a_value_fault_but_not_at_a_failed_read);
  RUN_TEST(test_end_check_finds_c_L_on_its_side_with_negative_k);
  RUN_TEST(test_end_check_works_across_the_raw_seam);
  RUN_TEST(test_reject_reasons_have_distinct_short_texts);
  RUN_TEST(test_first_zero_without_c0_is_judged_on_raw_values);
  RUN_TEST(test_zero_request_follows_the_live_state);
  RUN_TEST(test_only_an_end_check_zero_clears_the_reference_latch);
  RUN_TEST(test_ends_turned_before_a_magnet_fault_do_not_clear_the_reference_latch);
  return TestSummary("test_calibration");
}
