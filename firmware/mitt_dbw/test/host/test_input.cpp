// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Input judgement (04 §4): AngleCheck (§4.1), WheelSpeed (§7), IbusDecoder and RcInput (§4.2),
// EstopSense (§4.3), CommandFreshness and the command mailbox (§4.4, 06 §5.6). The Stage 0 cases
// of test_sensors.cpp that still apply are here, rewritten for the 04 rules (the range is now
// theta_R - 3 .. theta_L + 3 deg, the rate limit scales with dt, time is 64-bit, no c0 is "not
// calibrated").
//   ./test/host/run_host_tests.sh

#include <math.h>
#include <stdint.h>

#include <limits>
#include <optional>
#include <vector>

#include "check.h"
#include "config/mitt_config.h"
#include "core/calibration/steer_geometry.h"
#include "core/input/angle_check.h"
#include "core/input/command_freshness.h"
#include "core/input/estop_sense.h"
#include "core/input/ibus_decoder.h"
#include "core/input/rc_input.h"
#include "core/input/wheel_speed.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "sim/drive_wheel.h"
#include "sim/ibus_frames.h"
#include "sim/vehicle_fixture.h"

namespace {

using mitt::config::kTickUs;
using mitt::core::AngleCheck;
using mitt::core::AngleOut;
using mitt::core::AngleSample;
using mitt::core::CommandFreshness;
using mitt::core::CommandMailbox;
using mitt::core::CommandOut;
using mitt::core::CommandSample;
using mitt::core::ComputeSteerGeometry;
using mitt::core::EstopOut;
using mitt::core::EstopPhase;
using mitt::core::EstopSense;
using mitt::core::I2cStatus;
using mitt::core::IbusDecoder;
using mitt::core::kRadPerDeg;
using mitt::core::LayerB;
using mitt::core::NextCommandSeq;
using mitt::core::RcInput;
using mitt::core::RcOut;
using mitt::core::SwcPos;
using mitt::core::VehicleParams;
using mitt::core::WheelOut;
using mitt::core::WheelSpeed;
using DriveWheelStuck = mitt::test::DriveWheel::Stuck;
using mitt::test::Failed;
using mitt::test::Good;
using mitt::test::IbusBytes;
using mitt::test::IbusFrame;
using mitt::test::kC0;
using mitt::test::MakeIbusFrame;
using mitt::test::NoMagnet;
using mitt::test::RawForDeg;
using mitt::test::RcSticks;
using mitt::test::Vehicle2Like;

constexpr uint32_t kRecoverUs = mitt::config::kAngleRecoverMs * 1000u;

// An AngleCheck driven tick by tick, 4.8 ms apart unless told otherwise.
struct AngleRig {
  explicit AngleRig(std::optional<uint16_t> c0 = kC0, VehicleParams vehicle = Vehicle2Like(),
                    uint64_t start_us = 0)
      : v(vehicle), now_us(start_us) {
    check.Reset(ComputeSteerGeometry(v, c0), /*end_check_ok=*/false);
  }

  AngleOut Step(const AngleSample& s, uint32_t dt_us = kTickUs) {
    now_us += dt_us;
    return check.Update(s, now_us, dt_us);
  }

  uint16_t Raw(float deg) const { return RawForDeg(v, kC0, deg); }

  // Good samples at one angle for `us`; returns the last output.
  AngleOut Hold(float deg, uint32_t us) {
    AngleOut out;
    for (uint32_t t = 0; t < us; t += kTickUs) out = Step(Good(Raw(deg)));
    return out;
  }

  // Good samples moving from `from` to `to` in steps of `step_deg` per tick (continuous motion).
  AngleOut Move(float from, float to, float step_deg) {
    AngleOut out;
    const float dir = to > from ? 1.0f : -1.0f;
    for (float deg = from; dir * (to - deg) > 0.0f; deg += dir * step_deg)
      out = Step(Good(Raw(deg)));
    return Step(Good(Raw(to)));
  }

  VehicleParams v;
  AngleCheck check;
  uint64_t now_us;
};

bool Near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

// One count of the fixture's k, in rad: the resolution of every angle below.
constexpr float kCountRad = 360.0f / 4096.0f * kRadPerDeg;

// ---- AngleCheck -------------------------------------------------------------------------------

void test_angle_is_not_trusted_at_boot() {
  AngleRig rig;
  const AngleOut out = rig.Step(Good(kC0));
  CHECK(!out.ok);
  CHECK(Near(out.angle_rad, 0.0f, 1e-6f));  // the live value is shown all the same (04 §9.4)
}

void test_angle_is_trusted_after_200_ms_of_good_samples() {
  AngleRig rig;
  const uint64_t first_us = rig.now_us + kTickUs;
  uint64_t ok_at_us = 0;
  for (int i = 0; i < 100 && ok_at_us == 0; ++i) {
    if (rig.Step(Good(kC0)).ok) ok_at_us = rig.now_us;
  }
  CHECK(ok_at_us != 0);
  CHECK(ok_at_us - first_us >= kRecoverUs);           // not before 200 ms
  CHECK(ok_at_us - first_us < kRecoverUs + kTickUs);  // on the first tick after
}

void test_failed_read_faults_at_once_and_shows_the_last_good_angle() {
  AngleRig rig;
  CHECK(rig.Hold(5.0f, kRecoverUs + kTickUs).ok);
  for (I2cStatus st : {I2cStatus::kNak, I2cStatus::kShort, I2cStatus::kBusStuck}) {
    AngleRig r;
    r.Hold(5.0f, kRecoverUs + kTickUs);
    const AngleOut out = r.Step(Failed(st));
    CHECK(!out.ok);
    CHECK(Near(out.angle_rad, 5.0f * kRadPerDeg, kCountRad));
  }
}

void test_lost_magnet_faults_at_once_and_shows_the_last_good_angle() {
  AngleRig rig;
  CHECK(rig.Hold(-4.0f, kRecoverUs + kTickUs).ok);
  const AngleOut out = rig.Step(NoMagnet(rig.Raw(12.0f)));  // the raw value is noise now
  CHECK(!out.ok);
  CHECK(Near(out.angle_rad, -4.0f * kRadPerDeg, kCountRad));
}

void test_one_bad_sample_restarts_the_200_ms() {
  AngleRig rig;
  CHECK(rig.Hold(0.0f, kRecoverUs + kTickUs).ok);
  CHECK(!rig.Step(Failed(I2cStatus::kShort)).ok);
  CHECK(!rig.Hold(0.0f, kRecoverUs - kTickUs).ok);  // a whole new 200 ms is needed
  CHECK(rig.Hold(0.0f, 2 * kTickUs).ok);
}

void test_range_is_theta_R_minus_3_to_theta_L_plus_3_deg() {
  const auto g = ComputeSteerGeometry(Vehicle2Like(), kC0);
  struct Case {
    float deg;
    bool in_range;
  };
  const Case cases[] = {
      {g.theta_left_deg + 2.8f, true},
      {g.theta_left_deg + 3.2f, false},
      {g.theta_right_deg - 2.8f, true},
      {g.theta_right_deg - 3.2f, false},
      {22.0f, false},  // inside the +-22.5 deg contract, but beyond this car's left end
  };
  for (const Case& c : cases) {
    AngleRig rig;
    CHECK(rig.Hold(c.deg, kRecoverUs + kTickUs).ok == c.in_range);
  }
}

void test_rate_limit_is_600_deg_per_s_times_the_real_dt() {
  // 600 deg/s x 4.8 ms = 2.88 deg per normal tick.
  AngleRig rig;
  rig.Hold(0.0f, kRecoverUs + kTickUs);
  CHECK(rig.Step(Good(rig.Raw(2.5f))).ok);
  CHECK(!rig.Step(Good(rig.Raw(6.0f))).ok);  // +3.5 deg in 4.8 ms
  // A late tick may move further: 600 deg/s x 10 ms = 6 deg.
  AngleRig late;
  late.Hold(0.0f, kRecoverUs + kTickUs);
  CHECK(late.Step(Good(late.Raw(3.5f)), 10000).ok);
}

void test_stuck_bus_rests_reads_for_100_ms_after_the_read() {
  AngleRig rig;
  rig.Hold(0.0f, kRecoverUs + kTickUs);
  const uint32_t took_us = 66000;  // stock Wire: 16 ms bus wait + 50 ms transfer timeout
  rig.Step(Failed(I2cStatus::kBusStuck, took_us));
  const uint64_t stuck_at = rig.now_us;
  const uint64_t rest_end = stuck_at + took_us + mitt::config::kAngleBusRestMs * 1000u;
  CHECK(!rig.check.ReadAllowed(stuck_at + kTickUs));
  CHECK(!rig.check.ReadAllowed(rest_end - 1));
  CHECK(rig.check.ReadAllowed(rest_end));
  // While resting the tick passes Skipped(): still bad, nothing restarts the rest.
  CHECK(!rig.Step(AngleSample::Skipped()).ok);
  CHECK(!rig.check.ReadAllowed(rig.now_us));
}

void test_short_failures_do_not_rest_reads() {
  AngleRig rig;
  rig.Step(Failed(I2cStatus::kNak));
  CHECK(rig.check.ReadAllowed(rig.now_us + kTickUs));
  rig.Step(Failed(I2cStatus::kShort));
  CHECK(rig.check.ReadAllowed(rig.now_us + kTickUs));
}

void test_no_c0_is_not_calibrated() {
  AngleRig rig(std::nullopt);
  const AngleOut out = rig.Hold(0.0f, 1000000);
  CHECK(!out.ok);
  CHECK(out.angle_rad == 0.0f);  // no c0, no angle: 0 (04 §9.4)
}

void test_centre_outside_the_travel_is_not_calibrated() {
  // A c0 beyond the left end: theta_L = k (c_L - c0) < 0. Never trusted, angle still shown.
  const uint16_t c0 = 2400;
  AngleRig rig(c0);
  AngleOut out;
  for (int i = 0; i < 300; ++i) out = rig.Step(Good(c0 + 20));
  CHECK(!out.ok);
  CHECK(Near(out.angle_rad, 20 * kCountRad, kCountRad / 2));
}

void test_live_angle_is_shown_even_when_a_check_fails() {
  AngleRig rig;
  const auto g = ComputeSteerGeometry(Vehicle2Like(), kC0);
  const float beyond = g.theta_left_deg + 5.0f;
  const AngleOut out = rig.Step(Good(rig.Raw(beyond)));
  CHECK(!out.ok);
  CHECK(Near(out.angle_rad, beyond * kRadPerDeg, kCountRad));
}

void test_rate_jump_that_stays_latches_the_reference() {
  AngleRig rig;
  rig.Hold(0.0f, kRecoverUs + kTickUs);
  rig.Step(Good(rig.Raw(5.0f)));  // the magnet cap slipped 5 deg in one tick
  const AngleOut out = rig.Hold(5.0f, 2 * kRecoverUs);
  CHECK(!out.ok);
  CHECK(rig.check.reference_latched());
}

// AngleOut::value_fault: a magnet, range or rate fault in this sample (ZeroGate starts its end
// check over at it, 04 §4.1, §9.2). Not a failed or skipped read (04 §12 X24), a missing c0 or a
// good sample.
void test_value_fault_marks_magnet_range_and_rate_faults_only() {
  AngleRig rig;
  CHECK(!rig.Hold(0.0f, kRecoverUs + kTickUs).value_fault);
  CHECK(rig.Step(NoMagnet(rig.Raw(0.0f))).value_fault);  // magnet
  CHECK(!rig.Step(Good(rig.Raw(0.0f))).value_fault);     // a reading again, after the gap
  CHECK(rig.Step(Good(rig.Raw(5.0f))).value_fault);      // rate: 5 deg in one tick
  rig.Hold(0.0f, kRecoverUs + kTickUs);
  const auto g = ComputeSteerGeometry(Vehicle2Like(), kC0);
  CHECK(!rig.Move(0.0f, g.theta_left_deg + 2.0f, 1.0f).value_fault);  // in range (theta_L + 3)
  CHECK(rig.Move(g.theta_left_deg + 2.0f, g.theta_left_deg + 5.0f, 1.0f).value_fault);  // range
  for (I2cStatus st : {I2cStatus::kNak, I2cStatus::kShort, I2cStatus::kBusStuck}) {
    AngleRig r;
    r.Hold(0.0f, kRecoverUs + kTickUs);
    CHECK(!r.Step(Failed(st)).value_fault);
  }
  CHECK(!rig.Step(AngleSample::Skipped()).value_fault);
  AngleRig no_c0(std::nullopt);
  CHECK(!no_c0.Step(Good(kC0)).value_fault);
}

void test_continuous_motion_through_a_range_fault_does_not_latch() {
  // The reference follows motion within the rate limit, also while out of range.
  AngleRig rig;
  const auto g = ComputeSteerGeometry(Vehicle2Like(), kC0);
  rig.Hold(g.theta_left_deg - 1.0f, kRecoverUs + kTickUs);
  rig.Move(g.theta_left_deg - 1.0f, g.theta_left_deg + 5.0f, 1.0f);  // out of range
  CHECK(!rig.check.ok());
  rig.Move(g.theta_left_deg + 5.0f, 0.0f, 1.0f);  // back, and on to the centre
  const AngleOut out = rig.Hold(0.0f, kRecoverUs + kTickUs);
  CHECK(out.ok);
  CHECK(!rig.check.reference_latched());
}

void test_magnet_fault_with_the_angle_back_in_place_recovers() {
  AngleRig rig;
  rig.Hold(2.0f, kRecoverUs + kTickUs);
  for (int i = 0; i < 5; ++i) rig.Step(NoMagnet(static_cast<uint16_t>(997 * i)));  // noise
  const AngleOut out = rig.Hold(2.0f, kRecoverUs + kTickUs);
  CHECK(out.ok);
  CHECK(!rig.check.reference_latched());
}

void test_magnet_fault_with_the_angle_moved_latches() {
  // Values across a magnet fault are never bridged: a change there may be the cap turning.
  AngleRig rig;
  rig.Hold(2.0f, kRecoverUs + kTickUs);
  for (int i = 0; i < 5; ++i) rig.Step(NoMagnet(rig.Raw(2.0f)));
  const AngleOut out = rig.Hold(3.5f, kRecoverUs + kTickUs);  // 1.5 deg > 1 deg
  CHECK(!out.ok);
  CHECK(rig.check.reference_latched());
}

void test_small_change_across_a_magnet_fault_is_accepted() {
  AngleRig rig;
  rig.Hold(2.0f, kRecoverUs + kTickUs);
  rig.Step(NoMagnet(rig.Raw(2.0f)));
  CHECK(rig.Hold(2.8f, kRecoverUs + kTickUs).ok);  // 0.8 deg <= 1 deg
}

void test_failed_reads_only_are_not_compared() {
  // 04 §12 X24: no value was read, so nothing to compare; good values for 200 ms recover.
  AngleRig rig;
  rig.Hold(0.0f, kRecoverUs + kTickUs);
  for (int i = 0; i < 10; ++i) rig.Step(Failed(I2cStatus::kNak));
  const AngleOut out = rig.Hold(6.0f, kRecoverUs + kTickUs);
  CHECK(out.ok);
  CHECK(!rig.check.reference_latched());
}

void test_value_fault_before_any_good_value_is_not_compared() {
  // A magnet fault right after boot: no good value yet, so no reference to compare with and no
  // episode (04 §4.1, core/input/angle_check.h). Good values for 200 ms recover, unlatched.
  AngleRig rig;
  for (int i = 0; i < 5; ++i) rig.Step(NoMagnet(static_cast<uint16_t>(997 * i)));  // noise
  const AngleOut out = rig.Hold(0.0f, kRecoverUs + kTickUs);
  CHECK(out.ok);
  CHECK(!rig.check.reference_latched());
}

void test_only_an_end_check_zero_clears_the_latch() {
  AngleRig rig;
  rig.Hold(0.0f, kRecoverUs + kTickUs);
  rig.Step(Good(rig.Raw(5.0f)));
  rig.Hold(5.0f, kRecoverUs + kTickUs);
  CHECK(rig.check.reference_latched());
  // A zero without the end check does not clear it (04 §4.1, §9.2).
  rig.check.Reset(ComputeSteerGeometry(rig.v, rig.Raw(5.0f)), /*end_check_ok=*/false);
  CHECK(!rig.Hold(5.0f, 3 * kRecoverUs).ok);
  CHECK(rig.check.reference_latched());
  // A zero that passed the end check does, and the 200 ms run from there.
  rig.check.Reset(ComputeSteerGeometry(rig.v, rig.Raw(5.0f)), /*end_check_ok=*/true);
  CHECK(!rig.check.reference_latched());
  CHECK(!rig.Hold(5.0f, kRecoverUs - kTickUs).ok);
  CHECK(rig.Hold(5.0f, 2 * kTickUs).ok);
}

void test_a_zero_restarts_the_200_ms() {
  AngleRig rig;
  CHECK(rig.Hold(1.0f, kRecoverUs + kTickUs).ok);
  rig.check.Reset(ComputeSteerGeometry(rig.v, rig.Raw(1.0f)), /*end_check_ok=*/false);
  CHECK(!rig.check.ok());
  CHECK(!rig.Hold(1.0f, kRecoverUs - kTickUs).ok);
  const AngleOut out = rig.Hold(1.0f, 2 * kTickUs);
  CHECK(out.ok);
  CHECK(Near(out.angle_rad, 0.0f, 1e-6f));  // the new zero
}

void test_angle_wraps_across_the_raw_seam() {
  // c0 near 0: raw 4090 is 16 counts right of it, not 4080 counts left.
  const uint16_t c0 = 10;
  VehicleParams v = Vehicle2Like();
  v.raw_left = c0 + 177;
  v.raw_right = static_cast<uint16_t>(4096 + c0 - 233);
  AngleRig rig(c0, v);
  AngleOut out;
  for (int i = 0; i < 50; ++i) out = rig.Step(Good(4090));
  CHECK(out.ok);
  CHECK(Near(out.angle_rad, -16 * kCountRad, kCountRad / 2));
}

void test_trust_survives_the_32_bit_micros_wrap() {
  AngleRig rig(kC0, Vehicle2Like(), (uint64_t{1} << 32) - 100000);  // 100 ms before the wrap
  CHECK(rig.Hold(0.0f, kRecoverUs + kTickUs).ok);
  CHECK(rig.now_us > (uint64_t{1} << 32));
  CHECK(rig.Hold(0.0f, kRecoverUs).ok);
}

void test_negative_k_still_reads_left_as_positive() {
  AngleRig rig(kC0, mitt::test::NegativeK());
  const auto g = ComputeSteerGeometry(rig.v, kC0);
  CHECK(g.valid);
  const AngleOut out = rig.Hold(10.0f, kRecoverUs + kTickUs);
  CHECK(out.ok);
  CHECK(Near(out.angle_rad, 10.0f * kRadPerDeg, kCountRad));
}

// ---- WheelSpeed -------------------------------------------------------------------------------

constexpr float kMetersPerTick = 0.643f / 36.0f;
constexpr float kOneTickSpeed = kMetersPerTick / 0.2f;  // ~0.089 m/s: one tick per window

// Runs a WheelSpeed for `ms` at 4.8 ms ticks with the count `ticks_at(t_s)`.
template <typename F>
WheelOut Run(WheelSpeed& wheel, uint64_t& now_us, uint32_t ms, F ticks_at) {
  WheelOut out;
  for (uint32_t t = 0; t < ms * 1000u; t += kTickUs) {
    now_us += kTickUs;
    out = wheel.Update(ticks_at(static_cast<double>(now_us) * 1e-6), now_us);
  }
  return out;
}

void test_one_wheel_rev_per_second_is_one_circumference_per_second() {
  WheelSpeed wheel(kMetersPerTick, 1);
  uint64_t now = 0;
  const WheelOut out = Run(wheel, now, 1000, [](double s) { return int32_t(floor(36.0 * s)); });
  CHECK(Near(out.speed_mps, 0.643f, kOneTickSpeed));  // within one tick per window (04 §7)
  CHECK(!out.stopped);
  CHECK(out.drive_ticks == int32_t(floor(36.0 * static_cast<double>(now) * 1e-6)));
}

void test_drive_ticks_sign_applies_to_count_and_speed() {
  WheelSpeed wheel(kMetersPerTick, -1);
  uint64_t now = 0;
  const WheelOut out = Run(wheel, now, 1000, [](double s) { return int32_t(floor(36.0 * s)); });
  CHECK(out.drive_ticks < 0);
  CHECK(Near(out.speed_mps, -0.643f, kOneTickSpeed));
}

void test_still_wheel_is_zero_and_stopped() {
  WheelSpeed wheel(kMetersPerTick, 1);
  uint64_t now = 0;
  const WheelOut out = Run(wheel, now, 500, [](double) { return int32_t{1234}; });
  CHECK(out.speed_mps == 0.0f);
  CHECK(out.net_ticks == 0);
  CHECK(out.stopped);
  CHECK(out.drive_ticks == 1234);
}

void test_stuck_channel_flicker_is_no_motion() {
  // One channel stuck: the other one's edges count +1, -1, +1 ... (04 §7). The edges follow the
  // wheel rocking on a magnet boundary, not the tick: a toggle on every tick has the same parity
  // 42 samples apart and never makes a net of +-1. So toggle on irregular ticks, check every tick.
  WheelSpeed wheel(kMetersPerTick, 1);
  uint64_t now = 0;
  uint32_t lcg = 12345u;
  int32_t level = 0;
  int net_one_ticks = 0;
  for (int i = 0; i < 2000; ++i) {
    now += kTickUs;
    lcg = lcg * 1103515245u + 12345u;
    if ((lcg >> 16) % 3u == 0u) level ^= 1;  // an edge on about one tick in three
    const WheelOut out = wheel.Update(level, now);
    CHECK(out.stopped);
    // The speed bound needs a full window: until then the span is shorter than 200 ms.
    if (now <= uint64_t{mitt::config::kDriveWindowMs} * 1000u + kTickUs) continue;
    if (out.net_ticks != 0) ++net_one_ticks;
    CHECK(fabsf(out.speed_mps) <= kOneTickSpeed);
  }
  CHECK(net_one_ticks > 0);  // a net of +-1 did happen
}

void test_net_motion_of_one_tick_is_stopped_two_is_not() {
  // 04 §7: stopped = net motion <= 1 tick (kDriveStillTicks) in the 200 ms window.
  const int32_t still = mitt::config::kDriveStillTicks;
  const int32_t steps[] = {still, -still, still + 1, -(still + 1)};
  for (int32_t step : steps) {
    WheelSpeed wheel(kMetersPerTick, 1);
    uint64_t now = 0;
    Run(wheel, now, 300, [](double) { return int32_t{100}; });
    now += kTickUs;
    const WheelOut out = wheel.Update(100 + step, now);
    CHECK(out.net_ticks == step);
    CHECK(out.stopped == (step == still || step == -still));
  }
}

void test_count_wrap_keeps_the_speed() {
  WheelSpeed wheel(kMetersPerTick, 1);
  uint64_t now = 0;
  // 36 ticks/s starting 10 ticks below INT32_MAX: the hardware counter wraps after ~0.3 s.
  const auto ticks = [](double s) {
    return static_cast<int32_t>(static_cast<uint32_t>(INT32_MAX - 10) +
                                static_cast<uint32_t>(floor(36.0 * s)));
  };
  const WheelOut out = Run(wheel, now, 1000, ticks);
  CHECK(Near(out.speed_mps, 0.643f, kOneTickSpeed));
  CHECK(out.drive_ticks < 0);  // wrapped, like the int32 message field
}

void test_speed_returns_to_zero_one_window_after_stopping() {
  WheelSpeed wheel(kMetersPerTick, 1);
  uint64_t now = 0;
  Run(wheel, now, 1000, [](double s) { return int32_t(floor(36.0 * s)); });
  const int32_t held = int32_t(floor(36.0 * static_cast<double>(now) * 1e-6));
  WheelOut out = Run(wheel, now, 100, [held](double) { return held; });
  CHECK(!out.stopped);  // half a window: the motion is still in it
  out = Run(wheel, now, 110, [held](double) { return held; });
  CHECK(out.speed_mps == 0.0f);
  CHECK(out.stopped);
}

void test_window_is_at_least_200_ms_with_late_ticks() {
  // Ticks 50 ms apart (the dt clamp limit): the window reaches back to the sample >= 200 ms old.
  WheelSpeed wheel(kMetersPerTick, 1);
  WheelOut out;
  for (int i = 0; i <= 10; ++i) out = wheel.Update(10 * i, 50000u * static_cast<uint64_t>(i));
  CHECK(out.net_ticks == 40);  // 200 ms back: 4 samples of 10 ticks
  CHECK(Near(out.speed_mps, 40 * kMetersPerTick / 0.2f, 1e-4f));
}

void test_first_samples_use_the_time_since_boot() {
  WheelSpeed wheel(kMetersPerTick, 1);
  WheelOut out = wheel.Update(5, 1000);
  CHECK(out.speed_mps == 0.0f);  // one sample: no time span yet
  out = wheel.Update(7, 1000 + kTickUs);
  CHECK(out.net_ticks == 2);
  CHECK(Near(out.speed_mps, 2 * kMetersPerTick / (kTickUs * 1e-6f), 1e-3f));
}

// The drive watches' two values (04 §7 watches 3 and 4). Ticks 50 ms apart, count i^2: at i = 10
// (500 ms) the window reaches back to i = 6 (300 ms) and the window before to i = 2 (100 ms).
void test_wheel_prev_window_net_ticks() {
  for (int8_t sign : {int8_t{1}, int8_t{-1}}) {
    WheelSpeed wheel(kMetersPerTick, sign);
    WheelOut out;
    for (int i = 0; i <= 10; ++i) out = wheel.Update(i * i, 50000u * static_cast<uint64_t>(i));
    CHECK(out.net_ticks == sign * (100 - 36));
    CHECK(out.prev_net_ticks == sign * (36 - 4));
  }
  // Too little history: the window before is empty until a sample one window older than the
  // window's start is stored.
  WheelSpeed fresh(kMetersPerTick, 1);
  WheelOut out = fresh.Update(5, 1000);
  CHECK(out.prev_net_ticks == 0);
  for (int i = 1; i <= 4; ++i) out = fresh.Update(5 + i, 1000 + 50000u * static_cast<uint64_t>(i));
  CHECK(out.net_ticks == 4);  // 200 ms back: the first sample
  CHECK(out.prev_net_ticks == 0);
  // At 36 ticks/s, then held: once this window is still, the one before still shows the run.
  WheelSpeed wheel(kMetersPerTick, 1);
  uint64_t now = 0;
  out = Run(wheel, now, 1000, [](double s) { return int32_t(floor(36.0 * s)); });
  CHECK(out.prev_net_ticks >= 6 && out.prev_net_ticks <= 8);  // ~7.2 ticks per 200 ms
  const int32_t held = int32_t(floor(36.0 * static_cast<double>(now) * 1e-6));
  out = Run(wheel, now, 210, [held](double) { return held; });
  CHECK(out.stopped);
  CHECK(out.net_ticks == 0);
  CHECK(out.prev_net_ticks >= 6 && out.prev_net_ticks <= 8);
  out = Run(wheel, now, 210, [held](double) { return held; });
  CHECK(out.prev_net_ticks == 0);
}

// One channel stuck (sim/drive_wheel.h): the count goes +1, -1, +1 ... while the wheel turns, so
// the direction changes at every edge of the other channel and the net stays within 1 tick.
void test_wheel_direction_changes_count_a_stuck_channel() {
  // By hand: up, up, down, up, still, down.
  WheelSpeed wheel(kMetersPerTick, 1);
  const int32_t counts[] = {0, 1, 2, 1, 2, 2, 1};
  WheelOut out;
  uint64_t now = 0;
  for (int32_t c : counts) {
    now += kTickUs;
    out = wheel.Update(c, now);
  }
  CHECK(out.dir_changes == 3);  // + + - + (0) -: the zero difference is not a direction
  // The other channel's edges come every 2 ticks: 1.0 m/s = 56 ticks/s gives ~5.6 edges per
  // window, more than K + 1 = 3 (watch 3 sees it); 0.5 m/s gives 2-3, so K = 2 is not passed
  // there and watches 1 and 4 catch that case instead (test_drive.cpp).
  for (float speed : {1.0f, 0.5f}) {
    for (DriveWheelStuck stuck :
         {DriveWheelStuck::kAHigh, DriveWheelStuck::kALow, DriveWheelStuck::kBHigh,
          DriveWheelStuck::kBLow, DriveWheelStuck::kNone}) {
      mitt::test::DriveWheel dw;
      dw.stuck = stuck;
      dw.forced_speed = speed;
      WheelSpeed ws(kMetersPerTick, 1);
      uint64_t t = 0;
      int min_changes = 1000;
      int max_changes = 0;
      bool always_stopped = true;
      for (int i = 0; i < 400; ++i) {
        dw.Step(0.0f, kTickUs * 1e-6f);
        t += kTickUs;
        const WheelOut w = ws.Update(dw.Count(), t);
        if (t < 400000u) continue;  // two full windows first
        if (w.dir_changes < min_changes) min_changes = w.dir_changes;
        if (w.dir_changes > max_changes) max_changes = w.dir_changes;
        always_stopped = always_stopped && w.stopped;
      }
      if (stuck == DriveWheelStuck::kNone) {
        CHECK(max_changes == 0);
        CHECK(!always_stopped);
      } else if (speed == 1.0f) {
        CHECK(min_changes > mitt::config::kDriveDirChanges);
        CHECK(always_stopped);
      } else {
        CHECK(min_changes >= 1 && max_changes <= mitt::config::kDriveDirChanges);
        CHECK(always_stopped);
      }
    }
  }
}

// The larger ring (two windows) leaves the window of 04 §7 as it was: net, speed and stopped
// against a brute-force reference over the whole history, with late ticks mixed in; the window
// before and the direction changes too.
void test_wheel_current_window_unchanged_by_the_larger_ring() {
  WheelSpeed wheel(kMetersPerTick, 1);
  std::vector<uint64_t> times;
  std::vector<int32_t> counts;
  const uint64_t window_us = uint64_t{mitt::config::kDriveWindowMs} * 1000u;
  const uint32_t dts[] = {kTickUs, kTickUs, kTickUs, kTickUs, 2 * kTickUs, 20000u, 50000u};
  uint32_t lcg = 777u;
  uint64_t now = 0;
  int32_t count = 1000;
  bool all_same = true;
  for (int i = 0; i < 3000; ++i) {
    lcg = lcg * 1103515245u + 12345u;
    now += dts[(lcg >> 16) % 7u];
    lcg = lcg * 1103515245u + 12345u;
    count += static_cast<int32_t>((lcg >> 16) % 6u) - 2;  // -2 .. +3 per tick
    times.push_back(now);
    counts.push_back(count);
    const WheelOut out = wheel.Update(count, now);
    // Reference: the newest sample at least a window old, else the oldest; then the same from it.
    const size_t newest = times.size() - 1;
    size_t ref = newest;
    for (size_t k = newest; k-- > 0;) {
      ref = k;
      if (now - times[k] >= window_us) break;
    }
    size_t ref2 = ref;
    for (size_t k = ref; k-- > 0;) {
      ref2 = k;
      if (times[ref] - times[k] >= window_us) break;
    }
    const int32_t net = counts[newest] - counts[ref];
    const uint64_t span = now - times[ref];
    const float speed =
        span > 0 ? static_cast<float>(net) * kMetersPerTick / (static_cast<float>(span) * 1e-6f)
                 : 0.0f;
    int32_t changes = 0;
    int32_t last_dir = 0;
    for (size_t k = ref + 1; k <= newest; ++k) {
      const int32_t d = counts[k] - counts[k - 1];
      const int32_t dir = d > 0 ? 1 : (d < 0 ? -1 : 0);
      if (dir != 0) {
        if (last_dir != 0 && dir != last_dir) ++changes;
        last_dir = dir;
      }
    }
    const bool same = out.net_ticks == net && out.speed_mps == speed &&
                      out.stopped == ((net < 0 ? -net : net) <= mitt::config::kDriveStillTicks) &&
                      out.prev_net_ticks == counts[ref] - counts[ref2] &&
                      out.dir_changes == changes;
    all_same = all_same && same;
  }
  CHECK(all_same);
  CHECK(WheelSpeed::kRing == 87u);
}

// ---- CommandFreshness (04 §4.4) ---------------------------------------------------------------

constexpr uint64_t kStaleUs = uint64_t{mitt::config::kCommandStaleMs} * 1000u;

CommandSample Cmd(uint32_t seq, float steer = 0.0f, float speed = 0.0f) {
  CommandSample c;
  c.seq = seq;
  c.steering_angle = steer;
  c.speed = speed;
  return c;
}

void test_command_never_received_is_stale() {
  CommandFreshness cf;
  for (uint64_t t = 0; t < 3000000u; t += kTickUs) {
    const CommandOut out = cf.Update(CommandSample{}, t);
    CHECK(!out.fresh);
    CHECK(out.stale);
  }
}

void test_command_is_fresh_until_500_ms_after_the_last_new_seq_and_stale_at_500() {
  CommandFreshness cf;
  const uint64_t t0 = 1234567;
  CHECK(cf.Update(Cmd(1), t0).fresh);
  CHECK(cf.Update(Cmd(1), t0 + kStaleUs - 1).fresh);
  CHECK(!cf.Update(Cmd(1), t0 + kStaleUs - 1).stale);
  const CommandOut at = cf.Update(Cmd(1), t0 + kStaleUs);  // exactly 500 ms: the stopping side
  CHECK(!at.fresh);
  CHECK(at.stale);
  // A new one: fresh again at once, for another 500 ms from it.
  CHECK(cf.Update(Cmd(2), t0 + 2 * kStaleUs).fresh);
  CHECK(cf.Update(Cmd(2), t0 + 3 * kStaleUs - 1).fresh);
  CHECK(!cf.Update(Cmd(2), t0 + 3 * kStaleUs).fresh);
  // seq wraps: the callback skips 0, and any change counts as new.
  CHECK(cf.Update(Cmd(0xFFFFFFFFu), t0 + 4 * kStaleUs).fresh);
  CHECK(cf.Update(Cmd(1), t0 + 5 * kStaleUs - 1000).fresh);
  CHECK(cf.Update(Cmd(1), t0 + 5 * kStaleUs + kStaleUs - 1001).fresh);
  CHECK(!cf.Update(Cmd(1), t0 + 6 * kStaleUs - 1000).fresh);
}

void test_same_seq_does_not_refresh() {
  CommandFreshness cf;
  CHECK(cf.Update(Cmd(7, 0.1f, 0.5f), 0).fresh);
  bool fresh_until = true;
  uint64_t t = 0;
  for (; t + kTickUs < kStaleUs; t += kTickUs)
    fresh_until = fresh_until && cf.Update(Cmd(7), t).fresh;
  CHECK(fresh_until);
  for (t = kStaleUs; t < 5 * kStaleUs; t += kTickUs) CHECK(!cf.Update(Cmd(7), t).fresh);
  // A board that never received one keeps "none": seq 0 is never new.
  CommandFreshness none;
  CHECK(!none.Update(Cmd(0, 0.3f, 1.0f), 100).fresh);
}

void test_command_values_pass_through() {
  CommandFreshness cf;
  CommandOut out = cf.Update(Cmd(1, 1.2f, -3.0f), 0);  // beyond the contract and the caps
  CHECK(out.steering_angle_rad == 1.2f);
  CHECK(out.speed_mps == -3.0f);
  out = cf.Update(Cmd(1, 1.2f, -3.0f), kStaleUs);  // stale: the values are still shown
  CHECK(out.stale);
  CHECK(out.steering_angle_rad == 1.2f);
  CHECK(out.speed_mps == -3.0f);
}

// ---- CommandMailbox (06 §5.6, the subscription callback's decision) ---------------------------

void test_mailbox_starts_as_none() {
  const CommandMailbox box;
  CHECK(box.sample().seq == 0);
  CHECK(box.sample().steering_angle == 0.0f);
  CHECK(box.sample().speed == 0.0f);
  CHECK(box.rejects() == 0);
  CommandFreshness cf;  // the tick sees "nothing received"
  CHECK(!cf.Update(box.sample(), 1000).fresh);
}

void test_finite_command_is_stored_and_raises_seq() {
  CommandMailbox box;
  CHECK(box.Offer(0.2f, -0.4f));
  CHECK(box.sample().seq == 1);
  CHECK(box.sample().steering_angle == 0.2f);
  CHECK(box.sample().speed == -0.4f);
  CHECK(box.Offer(5.0f, 9.0f));  // beyond the contract and the caps: the controllers clamp
  CHECK(box.sample().seq == 2);
  CHECK(box.sample().steering_angle == 5.0f);
  CHECK(box.sample().speed == 9.0f);
  CHECK(box.Offer(0.2f, -0.4f));  // the same values again are a new command
  CHECK(box.sample().seq == 3);
  CHECK(box.rejects() == 0);
}

void test_nan_or_inf_command_is_dropped_and_counted() {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  CommandMailbox box;
  CHECK(box.Offer(0.1f, 0.3f));
  CommandFreshness cf;
  const uint64_t t0 = 1000;
  CHECK(cf.Update(box.sample(), t0).fresh);
  struct Bad {
    float steer;
    float speed;
  };
  uint32_t n = 0;
  for (const Bad b :
       {Bad{nan, 0.3f}, Bad{0.1f, nan}, Bad{inf, 0.3f}, Bad{0.1f, -inf}, Bad{nan, inf}}) {
    CHECK(!box.Offer(b.steer, b.speed));
    CHECK(box.rejects() == ++n);
    CHECK(box.sample().seq == 1);  // nothing stored: the old values, the old seq
    CHECK(box.sample().steering_angle == 0.1f);
    CHECK(box.sample().speed == 0.3f);
  }
  // A stream of rejected commands is no stream: stale 500 ms after the last good one.
  CHECK(!cf.Update(box.sample(), t0 + kStaleUs).fresh);
  // A good one after them is stored as usual.
  CHECK(box.Offer(-0.2f, 0.0f));
  CHECK(box.sample().seq == 2);
  CHECK(box.rejects() == n);
  CHECK(cf.Update(box.sample(), t0 + kStaleUs + 1).fresh);
}

void test_seq_skips_0_on_wrap() {
  // Offer() takes its next seq from NextCommandSeq(); 2^32 Offer() calls (~2.7 years at 50 Hz)
  // would take too long here, so the step is checked on its own.
  CHECK(NextCommandSeq(0) == 1);
  CHECK(NextCommandSeq(1) == 2);
  CHECK(NextCommandSeq(0xFFFFFFFEu) == 0xFFFFFFFFu);
  CHECK(NextCommandSeq(0xFFFFFFFFu) == 1);  // never 0: 0 is "none since boot"
  CommandMailbox box;
  for (uint32_t i = 1; i <= 1000; ++i) {
    CHECK(box.Offer(0.0f, 0.0f));
    CHECK(box.sample().seq == i);
  }
  // Across the wrap the tick still sees a new command: 0xFFFFFFFF -> 1 is a change, and a
  // freshness that had seen 0xFFFFFFFF stays fresh for 500 ms from the next one.
  CommandFreshness cf;
  CHECK(cf.Update(Cmd(0xFFFFFFFFu), 0).fresh);
  CHECK(cf.Update(Cmd(NextCommandSeq(0xFFFFFFFFu)), kStaleUs - 1).fresh);
  CHECK(cf.Update(Cmd(NextCommandSeq(0xFFFFFFFFu)), 2 * kStaleUs - 2).fresh);
  CHECK(!cf.Update(Cmd(NextCommandSeq(0xFFFFFFFFu)), 2 * kStaleUs - 1).fresh);
}

// ---- IbusDecoder ------------------------------------------------------------------------------
// The first three cases are TestIbus of firmware/bench/test/test_drive_mode_demo.cpp (branch
// origin/firmware/closedloop, commit 1255b270c0d8, Jeong-dahun), ported with fixed arrays.

// Channel words 1000, 1050, ... with CH5 = 2000, as in TestIbus.
void FillTestChannels(uint16_t (&ch)[mitt::test::kIbusChannels]) {
  for (size_t c = 0; c < mitt::test::kIbusChannels; ++c)
    ch[c] = static_cast<uint16_t>(1000 + 50 * c);
  ch[4] = 2000;
}

int FeedAll(IbusDecoder& d, const uint8_t* bytes, size_t n) {
  int good = 0;
  for (size_t i = 0; i < n; ++i) good += d.Feed(bytes[i]) ? 1 : 0;
  return good;
}

void test_ibus_resyncs_on_the_header_after_junk() {
  IbusDecoder d;
  const uint8_t junk[] = {0x00, 0x40, 0x20, 0x13, 0x55, 0x20};
  uint16_t ch[mitt::test::kIbusChannels];
  FillTestChannels(ch);
  const IbusFrame f = MakeIbusFrame(ch);
  int good = FeedAll(d, junk, sizeof(junk));
  good += FeedAll(d, f.bytes, sizeof(f.bytes));
  CHECK(good == 1);
  CHECK(d.good_frames() == 1);
  CHECK(d.bad_frames() == 0);
  for (uint8_t c = 1; c <= 14; ++c) CHECK(d.channel(c) == ch[c - 1]);
}

void test_ibus_bad_checksum_is_counted_and_keeps_the_last_channels() {
  IbusDecoder d;
  uint16_t ch[mitt::test::kIbusChannels];
  FillTestChannels(ch);
  const IbusFrame good = MakeIbusFrame(ch);
  FeedAll(d, good.bytes, sizeof(good.bytes));
  uint16_t other[mitt::test::kIbusChannels];
  for (uint16_t& v : other) v = 1500;
  IbusFrame bad = MakeIbusFrame(other);
  bad.bytes[10] ^= 0x01;  // one bit of a channel byte
  CHECK(FeedAll(d, bad.bytes, sizeof(bad.bytes)) == 0);
  CHECK(d.bad_frames() == 1);
  CHECK(d.good_frames() == 1);
  for (uint8_t c = 1; c <= 14; ++c) CHECK(d.channel(c) == ch[c - 1]);
}

void test_ibus_fresh_decoder_has_no_channels() {
  const IbusDecoder d;
  for (uint8_t c = 1; c <= 14; ++c) CHECK(d.channel(c) == 0);
  CHECK(d.channel(0) == 0);  // no CH0 or CH15: 0 fails every range check
  CHECK(d.channel(15) == 0);
}

void test_ibus_checksum_is_0xffff_minus_the_sum_of_30_bytes() {
  uint8_t frame[32] = {0x20, 0x40};  // all channels 0
  CHECK(mitt::core::IbusChecksum(frame) == 0xFFFF - 0x60);
  uint16_t ch[mitt::test::kIbusChannels];
  FillTestChannels(ch);
  const IbusFrame f = MakeIbusFrame(ch);  // the generator's own checksum code
  CHECK(mitt::core::IbusChecksum(f.bytes) == static_cast<uint16_t>(f.bytes[30] | f.bytes[31] << 8));
}

void test_ibus_frame_split_across_ticks_is_decoded() {
  IbusDecoder d;
  const IbusFrame f = MakeIbusFrame(RcSticks{});
  CHECK(FeedAll(d, f.bytes, 13) == 0);
  CHECK(FeedAll(d, f.bytes + 13, sizeof(f.bytes) - 13) == 1);
  CHECK(d.channel(6) == mitt::test::kSwcKillUs);
}

void test_ibus_reset_drops_a_partial_frame() {
  RcSticks a;
  a.steer_us = 1100;
  RcSticks b;
  b.steer_us = 1900;
  const IbusFrame fa = MakeIbusFrame(a);
  const IbusFrame fb = MakeIbusFrame(b);
  // Without Reset(): the tail of the partial frame is taken from the next one -> bad.
  IbusDecoder kept;
  FeedAll(kept, fa.bytes, 20);
  CHECK(FeedAll(kept, fb.bytes, sizeof(fb.bytes)) == 0);
  CHECK(kept.bad_frames() == 1);
  // With Reset(): the next frame is assembled from its own bytes only.
  IbusDecoder reset;
  FeedAll(reset, fa.bytes, 20);
  reset.Reset();
  CHECK(FeedAll(reset, fb.bytes, sizeof(fb.bytes)) == 1);
  CHECK(reset.bad_frames() == 0);
  CHECK(reset.channel(1) == 1900);
}

void test_ibus_channel_value_is_the_low_12_bits_of_the_word() {
  // As dmd::Ibus and bench ibus_monitor (& 0x0FFF): a receiver with more than 14 channels uses
  // the top nibbles for the extra ones, and the checksum still covers the whole word.
  uint16_t ch[mitt::test::kIbusChannels];
  for (uint16_t& v : ch) v = 1500;
  ch[0] = 0x1000 | 1500;
  ch[5] = 0xF000 | 1000;
  IbusDecoder d;
  const IbusFrame f = MakeIbusFrame(ch);
  CHECK(FeedAll(d, f.bytes, sizeof(f.bytes)) == 1);
  CHECK(d.channel(1) == 1500);
  CHECK(d.channel(6) == 1000);
  CHECK(d.channel(2) == 1500);
}

// ---- RcInput ----------------------------------------------------------------------------------

// An RcInput fed as DbwLogic feeds it: a tick every 4.8 ms with the frames sent since the last
// one, the transmitter sending `sticks` every 7.7 ms while tx_on.
struct RcRig {
  RcOut Tick(uint32_t dt_us = kTickUs) {
    now_us += dt_us;
    bytes.Clear();
    while (next_frame_us <= now_us) {
      if (tx_on) bytes.Add(MakeIbusFrame(sticks));
      next_frame_us += mitt::test::kIbusFramePeriodUs;
    }
    if (bytes.size > 0) last_rx_us = now_us;
    out = rc.Update(bytes.Span(), now_us);
    return out;
  }
  // One tick with exactly these frames (no schedule).
  RcOut TickWith(const RcSticks* frames, size_t n, uint32_t dt_us = kTickUs) {
    now_us += dt_us;
    next_frame_us = now_us + mitt::test::kIbusFramePeriodUs;
    bytes.Clear();
    for (size_t i = 0; i < n; ++i) bytes.Add(MakeIbusFrame(frames[i]));
    out = rc.Update(bytes.Span(), now_us);
    return out;
  }
  RcOut Run(uint32_t ms) {
    const uint64_t end = now_us + uint64_t{ms} * 1000u;
    while (now_us < end) Tick();
    return out;
  }
  // Ticks for `ms`, counting the ticks that showed an arm or autonomous edge.
  void Count(uint32_t ms, int& arm_edges, int& auto_edges) {
    const uint64_t end = now_us + uint64_t{ms} * 1000u;
    while (now_us < end) {
      Tick();
      arm_edges += out.arm_edge ? 1 : 0;
      auto_edges += out.auto_edge ? 1 : 0;
    }
  }

  RcInput rc;
  uint64_t now_us = 0;
  uint64_t last_rx_us = 0;  // the last tick that received frames
  uint64_t next_frame_us = 0;
  bool tx_on = true;
  RcSticks sticks;
  IbusBytes bytes;
  RcOut out;
};

void test_rc_is_lost_until_the_first_valid_frame() {
  RcRig rig;
  rig.tx_on = false;
  RcOut out = rig.Run(50);
  CHECK(!out.ok);
  CHECK(out.lost);  // FAULT_RC_LOSS from boot until the first frame
  CHECK(out.swc == SwcPos::kUnknown);
  CHECK(out.layer_b == LayerB::kUnknown);
  CHECK(!out.sticks_centered);
  rig.tx_on = true;
  out = rig.Run(20);
  CHECK(out.ok);
  CHECK(!out.lost);
  CHECK(out.swc == SwcPos::kKill);
  CHECK(out.layer_b == LayerB::kOff);
  CHECK(out.sticks_centered);
}

void test_rc_is_lost_100_ms_after_the_last_valid_frame() {
  RcRig rig;
  rig.Run(200);
  rig.tx_on = false;
  while (rig.Tick().ok) {
  }
  const uint64_t age = rig.now_us - rig.last_rx_us;
  CHECK(age >= 100000u);  // lost at 100 ms, not before
  CHECK(age < 100000u + kTickUs);
  CHECK(rig.out.lost);
  CHECK(rig.out.swc == SwcPos::kUnknown);  // forgotten
  CHECK(!rig.out.sticks_centered);
  CHECK(!rig.out.arm_edge);
}

void test_rc_is_lost_at_exactly_100_ms_the_stopped_side() {
  // 04 says "more than 100 ms"; at exactly 100 ms the RC is already lost (rc_input.h).
  RcRig rig;
  const RcSticks kill;
  const RcSticks two[] = {kill, kill};
  CHECK(rig.TickWith(two, 2).ok);
  RcOut out = rig.TickWith(nullptr, 0, 99999);
  CHECK(out.ok);
  CHECK(!out.lost);
  out = rig.TickWith(nullptr, 0, 1);
  CHECK(!out.ok);
  CHECK(out.lost);
}

void test_used_channel_outside_900_2100_us_is_a_bad_frame() {
  const uint16_t bad_values[] = {899, 2101, 0, 0x4000 | 2500};
  for (int ch = 0; ch < 4; ++ch) {
    for (uint16_t v : bad_values) {
      RcRig rig;
      if (ch == 0) rig.sticks.steer_us = v;
      if (ch == 1) rig.sticks.throttle_us = v;
      if (ch == 2) rig.sticks.swa_us = v;
      if (ch == 3) rig.sticks.swc_us = v;
      const RcOut out = rig.Run(50);
      CHECK(!out.ok);
      CHECK(rig.rc.valid_frames() == 0);
      CHECK(rig.rc.bad_frames() > 0);
    }
  }
  // 900 and 2100 are inside; an unused channel (CH3) is not checked.
  uint16_t ch[mitt::test::kIbusChannels];
  for (uint16_t& v : ch) v = 1500;
  ch[0] = 900;
  ch[1] = 2100;
  ch[2] = 0;
  ch[4] = 900;
  ch[5] = 2100;
  RcInput rc;
  IbusBytes bytes;
  bytes.Add(MakeIbusFrame(ch));
  const RcOut out = rc.Update(bytes.Span(), 1000);
  CHECK(out.ok);
  CHECK(rc.valid_frames() == 1);
}

void test_bad_frames_do_not_hold_off_rc_loss() {
  RcRig rig;
  rig.Run(100);
  rig.sticks.steer_us = 2500;  // every frame now bad
  rig.Run(95);
  CHECK(rig.out.ok);  // the last valid frame is < 100 ms old
  rig.Run(15);
  CHECK(!rig.out.ok);
  CHECK(rig.out.lost);
}

// RcOut::kill_frame (the Supervisor's "KILL seen after RELEASED", 04 §5.1): a valid frame came
// this tick, the last one shows KILL, and KILL is confirmed. Old evidence does not count.
void test_kill_frame_is_a_valid_kill_frame_of_this_tick_with_kill_confirmed() {
  RcRig rig;
  RcSticks kill;
  RcSticks manual;
  manual.swc_us = mitt::test::kSwcManualUs;
  CHECK(!rig.TickWith(&kill, 1).kill_frame);  // KILL not confirmed yet
  CHECK(rig.TickWith(&kill, 1).kill_frame);
  CHECK(!rig.TickWith(&kill, 0).kill_frame);    // no frame this tick
  CHECK(!rig.TickWith(&manual, 1).kill_frame);  // the last frame shows MANUAL (KILL confirmed)
  CHECK(rig.out.swc == SwcPos::kKill);
  const RcSticks kill_then_manual[] = {kill, manual};
  CHECK(!rig.TickWith(kill_then_manual, 2).kill_frame);
  RcSticks bad = kill;
  bad.steer_us = 2500;  // a bad frame (out of range) shows nothing
  CHECK(!rig.TickWith(&bad, 1).kill_frame);
}

void test_swc_is_confirmed_by_2_frames_in_a_row() {
  RcRig rig;
  RcSticks kill;
  RcOut out = rig.TickWith(&kill, 1);
  CHECK(out.ok);
  CHECK(out.swc == SwcPos::kUnknown);  // one frame
  out = rig.TickWith(&kill, 1);
  CHECK(out.swc == SwcPos::kKill);
}

void test_swc_thresholds_are_those_of_bench_ibus_monitor() {
  struct Case {
    uint16_t us;
    SwcPos pos;
  };
  const Case cases[] = {{900, SwcPos::kKill},    {1249, SwcPos::kKill},   {1250, SwcPos::kManual},
                        {1500, SwcPos::kManual}, {1750, SwcPos::kManual}, {1751, SwcPos::kAuto},
                        {2100, SwcPos::kAuto}};
  for (const Case& c : cases) {
    RcRig rig;
    rig.sticks.swc_us = c.us;
    CHECK(rig.Run(30).swc == c.pos);
  }
}

void test_one_frame_flicker_does_not_change_swc() {
  RcRig rig;
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  rig.Run(50);
  RcSticks manual = rig.sticks;
  RcSticks kill = rig.sticks;
  kill.swc_us = mitt::test::kSwcKillUs;
  const RcSticks flicker[] = {manual, kill, manual, manual};
  const RcOut out = rig.TickWith(flicker, 4);
  CHECK(out.swc == SwcPos::kManual);
  CHECK(!out.arm_edge);
}

void test_kill_to_manual_is_one_arm_request() {
  RcRig rig;
  rig.Run(50);  // KILL confirmed
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  int arm = 0;
  int autonomous = 0;
  rig.Count(200, arm, autonomous);
  CHECK(arm == 1);
  CHECK(autonomous == 0);
  CHECK(rig.out.swc == SwcPos::kManual);
}

void test_manual_at_boot_is_no_arm_request() {
  RcRig rig;
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  int arm = 0;
  int autonomous = 0;
  rig.Count(500, arm, autonomous);
  CHECK(arm == 0);
  CHECK(rig.out.swc == SwcPos::kManual);
}

void test_rc_loss_forgets_swc_so_kill_is_needed_again() {
  RcRig rig;
  rig.Run(50);
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  rig.Run(50);
  rig.tx_on = false;  // the transmitter goes off
  rig.Run(150);
  rig.tx_on = true;  // ... and comes back still in MANUAL: no arm request
  int arm = 0;
  int autonomous = 0;
  rig.Count(300, arm, autonomous);
  CHECK(arm == 0);
  rig.sticks.swc_us = mitt::test::kSwcKillUs;  // KILL, then MANUAL: the explicit re-arm
  rig.Count(50, arm, autonomous);
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  rig.Count(50, arm, autonomous);
  CHECK(arm == 1);
}

void test_a_gap_that_no_tick_saw_still_forgets_swc() {
  RcRig rig;
  rig.Run(50);  // KILL confirmed
  RcSticks manual;
  manual.swc_us = mitt::test::kSwcManualUs;
  const RcSticks two[] = {manual, manual};
  const RcOut out = rig.TickWith(two, 2, 120000);  // one late tick, 120 ms after the last frame
  CHECK(out.ok);
  CHECK(out.swc == SwcPos::kManual);
  CHECK(!out.arm_edge);  // the KILL before the gap does not count
}

void test_manual_to_auto_is_an_autonomous_request() {
  RcRig rig;
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  rig.Run(50);
  rig.sticks.swc_us = mitt::test::kSwcAutoUs;
  int arm = 0;
  int autonomous = 0;
  rig.Count(100, arm, autonomous);
  CHECK(autonomous == 1);
  CHECK(arm == 0);
  // KILL -> AUTO directly is neither request
  RcRig skip;
  skip.Run(50);
  skip.sticks.swc_us = mitt::test::kSwcAutoUs;
  arm = autonomous = 0;
  skip.Count(100, arm, autonomous);
  CHECK(arm == 0);
  CHECK(autonomous == 0);
}

void test_edge_taken_back_in_the_same_tick_is_no_edge() {
  RcRig rig;
  rig.Run(50);  // KILL confirmed
  RcSticks manual;
  manual.swc_us = mitt::test::kSwcManualUs;
  const RcSticks kill;
  const RcSticks back[] = {manual, manual, kill, kill};
  const RcOut out = rig.TickWith(back, 4);
  CHECK(out.swc == SwcPos::kKill);
  CHECK(!out.arm_edge);
  const RcSticks forward[] = {manual, manual};
  CHECK(rig.TickWith(forward, 2).arm_edge);
}

void test_kill_confirmed_inside_one_tick_is_reported_even_if_taken_back() {
  RcRig rig;
  rig.Run(50);  // KILL confirmed
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  rig.Run(50);  // MANUAL confirmed: armed and driving
  const RcSticks manual = rig.sticks;
  RcSticks kill = rig.sticks;
  kill.swc_us = mitt::test::kSwcKillUs;
  // A late tick carries KILL, KILL, MANUAL, MANUAL: the KILL still reaches the Supervisor.
  const RcSticks blip[] = {kill, kill, manual, manual};
  RcOut out = rig.TickWith(blip, 4);
  CHECK(out.ok);
  CHECK(out.swc == SwcPos::kKill);
  CHECK(!out.arm_edge);
  CHECK(!out.auto_edge);
  // The MANUAL after it is no arm request, in this tick or the next ones.
  const RcSticks still_manual[] = {manual, manual};
  out = rig.TickWith(still_manual, 2);
  CHECK(out.swc == SwcPos::kManual);
  CHECK(!out.arm_edge);
  int arm = 0;
  int autonomous = 0;
  rig.Count(100, arm, autonomous);
  CHECK(arm == 0);
  // A new KILL -> MANUAL is.
  rig.sticks.swc_us = mitt::test::kSwcKillUs;
  rig.Count(50, arm, autonomous);
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  rig.Count(50, arm, autonomous);
  CHECK(arm == 1);
}

void test_sticks_are_centered_strictly_inside_the_5_percent_deadband() {
  struct Case {
    uint16_t steer;
    uint16_t throttle;
    bool centered;
  };
  const Case cases[] = {{1500, 1500, true},  {1524, 1476, true},  {1476, 1524, true},
                        {1525, 1500, false}, {1500, 1475, false}, {1600, 1500, false}};
  for (const Case& c : cases) {
    RcRig rig;
    rig.sticks.steer_us = c.steer;
    rig.sticks.throttle_us = c.throttle;
    CHECK(rig.Run(30).sticks_centered == c.centered);
  }
}

void test_override_is_a_stick_at_30_percent_or_more() {
  struct Case {
    uint16_t steer;
    uint16_t throttle;
    bool override_;
  };
  const Case cases[] = {{1649, 1500, false}, {1650, 1500, true}, {1351, 1500, false},
                        {1350, 1500, true},  {1500, 1650, true}, {1500, 1351, false}};
  for (const Case& c : cases) {
    RcRig rig;
    rig.sticks.steer_us = c.steer;
    rig.sticks.throttle_us = c.throttle;
    CHECK(rig.Run(30).stick_override == c.override_);
  }
}

void test_sticks_are_minus_1_to_plus_1_and_0_in_the_deadband() {
  struct Case {
    uint16_t us;
    float value;
  };
  const Case cases[] = {{2000, 1.0f}, {2100, 1.0f}, {1000, -1.0f}, {900, -1.0f},
                        {1520, 0.0f}, {1600, 0.2f}, {1250, -0.5f}};
  for (const Case& c : cases) {
    RcRig rig;
    rig.sticks.steer_us = c.us;
    rig.sticks.throttle_us = c.us;
    const RcOut out = rig.Run(30);
    CHECK(Near(out.steer, c.value, 1e-6f));
    CHECK(Near(out.throttle, c.value, 1e-6f));
  }
}

void test_layer_b_uses_the_mux_thresholds_and_hysteresis() {
  RcRig rig;
  rig.sticks.swa_us = 1700;  // inside the band from the start: not known
  CHECK(rig.Run(30).layer_b == LayerB::kUnknown);
  const struct {
    uint16_t us;
    LayerB expect;
  } steps[] = {{1765, LayerB::kOn},  {1700, LayerB::kOn},  {1636, LayerB::kOn},
               {1635, LayerB::kOff}, {1764, LayerB::kOff}, {1765, LayerB::kOn}};
  for (const auto& s : steps) {
    rig.sticks.swa_us = s.us;
    CHECK(rig.Run(30).layer_b == s.expect);
  }
}

void test_layer_b_is_kept_when_the_rc_is_lost() {
  RcRig rig;
  rig.sticks.swa_us = mitt::test::kSwaOnUs;
  rig.Run(50);
  rig.tx_on = false;
  const RcOut out = rig.Run(500);
  CHECK(out.lost);
  CHECK(out.layer_b == LayerB::kOn);
  rig.tx_on = true;
  rig.sticks.swa_us = mitt::test::kSwaOffUs;
  rig.Run(50);
  rig.tx_on = false;
  CHECK(rig.Run(500).layer_b == LayerB::kOff);
}

void test_fresh_frame_is_needed_after_an_eeprom_write() {
  RcRig rig;
  rig.sticks.swa_us = mitt::test::kSwaOnUs;
  rig.Run(100);
  // Part of a frame arrived before the write; the zero service saves and asks for a new frame.
  const IbusFrame partial = MakeIbusFrame(rig.sticks);
  rig.bytes.Clear();
  rig.bytes.Add(partial.bytes, 20);
  rig.now_us += kTickUs;
  rig.rc.Update(rig.bytes.Span(), rig.now_us);
  rig.rc.RequireFreshFrame();
  const uint32_t bad_before = rig.rc.bad_frames();
  const uint32_t valid_before = rig.rc.valid_frames();

  RcSticks fresh = rig.sticks;
  fresh.swc_us = mitt::test::kSwcKillUs;
  RcOut out = rig.TickWith(nullptr, 0);
  CHECK(!out.ok);    // not judged before a new frame
  CHECK(!out.lost);  // but it is not a loss (FAULT_RC_LOSS stays off)
  CHECK(out.swc == SwcPos::kUnknown);
  CHECK(out.layer_b == LayerB::kOn);  // kept
  // The rest of the old frame, then one new frame: the old bytes never make a frame.
  rig.bytes.Clear();
  rig.bytes.Add(partial.bytes + 20, sizeof(partial.bytes) - 20);
  rig.bytes.Add(MakeIbusFrame(fresh));
  rig.now_us += kTickUs;
  out = rig.rc.Update(rig.bytes.Span(), rig.now_us);
  CHECK(out.ok);
  CHECK(rig.rc.valid_frames() == valid_before + 1);
  CHECK(rig.rc.bad_frames() == bad_before);
  CHECK(out.swc == SwcPos::kUnknown);  // one frame: SwC needs two
  CHECK(rig.TickWith(&fresh, 1).swc == SwcPos::kKill);
}

void test_rc_frame_counts() {
  RcRig rig;
  rig.Run(77);  // frames at 0, 7.7, ... 77 ms
  CHECK(rig.rc.valid_frames() == 11);
  CHECK(rig.rc.bad_frames() == 0);
  IbusFrame broken = MakeIbusFrame(rig.sticks);
  broken.bytes[31] ^= 0xFF;
  rig.bytes.Clear();
  rig.bytes.Add(broken);
  rig.now_us += kTickUs;
  rig.rc.Update(rig.bytes.Span(), rig.now_us);
  CHECK(rig.rc.bad_frames() == 1);
}

// ---- EstopSense -------------------------------------------------------------------------------

struct EstopRig {
  explicit EstopRig(bool pin_high_at_boot) { es.Begin(pin_high_at_boot); }

  EstopOut Step(bool high, uint32_t dt_us = kTickUs) {
    now_us += dt_us;
    out = es.Update(high, now_us);
    return out;
  }
  // The pin at one level for `ms`.
  EstopOut Hold(bool high, uint32_t ms) {
    const uint64_t end = now_us + uint64_t{ms} * 1000u;
    while (now_us < end) Step(high);
    return out;
  }
  // Ticks at HIGH until RELEASED (at most 3 s); the time it took.
  uint64_t ReleaseUs() {
    const uint64_t start = now_us;
    while (Step(true).phase != EstopPhase::kReleased && now_us - start < 3000000u) {
    }
    return now_us - start;
  }

  EstopSense es;
  uint64_t now_us = 0;
  EstopOut out;
};

// A boot with the pin HIGH starts the hold-off, and RELEASED follows 1 s later with no E-stop
// cycle (no driver-zero latch since 2026-12-19: the crew checks the power-up, 04 §4.3).
void test_boot_with_the_pin_high_is_holdoff_then_released() {
  EstopRig rig(/*pin_high_at_boot=*/true);
  CHECK(rig.es.phase() == EstopPhase::kHoldoff);
  CHECK(rig.Hold(true, 990).phase == EstopPhase::kHoldoff);  // 1 s from the first tick
  CHECK(rig.Hold(true, 20).phase == EstopPhase::kReleased);
}

void test_boot_with_the_pin_low_is_pressed() {
  EstopRig rig(/*pin_high_at_boot=*/false);
  CHECK(rig.es.phase() == EstopPhase::kPressed);
  CHECK(rig.Hold(false, 100).phase == EstopPhase::kPressed);
}

void test_low_is_pressed_in_the_same_tick_from_every_phase() {
  EstopRig rig(true);
  CHECK(rig.Step(false).phase == EstopPhase::kPressed);  // from HOLDOFF
  rig.ReleaseUs();
  CHECK(rig.out.phase == EstopPhase::kReleased);
  CHECK(rig.Step(false).phase == EstopPhase::kPressed);  // from RELEASED, one sample
}

void test_high_must_last_20_ms_to_leave_pressed() {
  EstopRig rig(false);
  rig.Hold(false, 100);
  rig.Hold(true, 15);
  CHECK(rig.out.phase == EstopPhase::kPressed);
  rig.Step(false);  // a bounce: the 20 ms start over
  for (int i = 0; i < 4; ++i) CHECK(rig.Step(true).phase == EstopPhase::kPressed);  // 0..14.4 ms
  CHECK(rig.Step(true).phase == EstopPhase::kPressed);                              // 19.2 ms
  CHECK(rig.Step(true).phase == EstopPhase::kHoldoff);                              // 24 ms
}

void test_low_in_holdoff_starts_the_holdoff_over() {
  EstopRig rig(false);
  rig.Hold(false, 100);
  rig.Hold(true, 900);
  CHECK(rig.out.phase == EstopPhase::kHoldoff);
  rig.Step(false);
  CHECK(rig.out.phase == EstopPhase::kPressed);
  const uint64_t us = rig.ReleaseUs();
  CHECK(us >= 1020000u);  // 20 ms of HIGH, then the whole 1 s again
  CHECK(us <= 1020000u + 3 * kTickUs);
}

void test_released_1_s_after_holdoff_begins() {
  EstopRig rig(false);
  rig.Hold(false, 100);
  while (rig.Step(true).phase != EstopPhase::kHoldoff) {
  }
  const uint64_t holdoff_at = rig.now_us;
  while (rig.Step(true).phase != EstopPhase::kReleased) {
  }
  CHECK(rig.now_us - holdoff_at >= 1000000u);
  CHECK(rig.now_us - holdoff_at < 1000000u + kTickUs);
}

}  // namespace

int main() {
  RUN_TEST(test_angle_is_not_trusted_at_boot);
  RUN_TEST(test_angle_is_trusted_after_200_ms_of_good_samples);
  RUN_TEST(test_failed_read_faults_at_once_and_shows_the_last_good_angle);
  RUN_TEST(test_lost_magnet_faults_at_once_and_shows_the_last_good_angle);
  RUN_TEST(test_one_bad_sample_restarts_the_200_ms);
  RUN_TEST(test_range_is_theta_R_minus_3_to_theta_L_plus_3_deg);
  RUN_TEST(test_rate_limit_is_600_deg_per_s_times_the_real_dt);
  RUN_TEST(test_stuck_bus_rests_reads_for_100_ms_after_the_read);
  RUN_TEST(test_short_failures_do_not_rest_reads);
  RUN_TEST(test_no_c0_is_not_calibrated);
  RUN_TEST(test_centre_outside_the_travel_is_not_calibrated);
  RUN_TEST(test_live_angle_is_shown_even_when_a_check_fails);
  RUN_TEST(test_rate_jump_that_stays_latches_the_reference);
  RUN_TEST(test_value_fault_marks_magnet_range_and_rate_faults_only);
  RUN_TEST(test_continuous_motion_through_a_range_fault_does_not_latch);
  RUN_TEST(test_magnet_fault_with_the_angle_back_in_place_recovers);
  RUN_TEST(test_magnet_fault_with_the_angle_moved_latches);
  RUN_TEST(test_small_change_across_a_magnet_fault_is_accepted);
  RUN_TEST(test_failed_reads_only_are_not_compared);
  RUN_TEST(test_value_fault_before_any_good_value_is_not_compared);
  RUN_TEST(test_only_an_end_check_zero_clears_the_latch);
  RUN_TEST(test_a_zero_restarts_the_200_ms);
  RUN_TEST(test_angle_wraps_across_the_raw_seam);
  RUN_TEST(test_trust_survives_the_32_bit_micros_wrap);
  RUN_TEST(test_negative_k_still_reads_left_as_positive);
  RUN_TEST(test_one_wheel_rev_per_second_is_one_circumference_per_second);
  RUN_TEST(test_drive_ticks_sign_applies_to_count_and_speed);
  RUN_TEST(test_still_wheel_is_zero_and_stopped);
  RUN_TEST(test_stuck_channel_flicker_is_no_motion);
  RUN_TEST(test_net_motion_of_one_tick_is_stopped_two_is_not);
  RUN_TEST(test_count_wrap_keeps_the_speed);
  RUN_TEST(test_speed_returns_to_zero_one_window_after_stopping);
  RUN_TEST(test_window_is_at_least_200_ms_with_late_ticks);
  RUN_TEST(test_first_samples_use_the_time_since_boot);
  RUN_TEST(test_wheel_prev_window_net_ticks);
  RUN_TEST(test_wheel_direction_changes_count_a_stuck_channel);
  RUN_TEST(test_wheel_current_window_unchanged_by_the_larger_ring);
  RUN_TEST(test_ibus_resyncs_on_the_header_after_junk);
  RUN_TEST(test_ibus_bad_checksum_is_counted_and_keeps_the_last_channels);
  RUN_TEST(test_ibus_fresh_decoder_has_no_channels);
  RUN_TEST(test_ibus_checksum_is_0xffff_minus_the_sum_of_30_bytes);
  RUN_TEST(test_ibus_frame_split_across_ticks_is_decoded);
  RUN_TEST(test_ibus_reset_drops_a_partial_frame);
  RUN_TEST(test_ibus_channel_value_is_the_low_12_bits_of_the_word);
  RUN_TEST(test_rc_is_lost_until_the_first_valid_frame);
  RUN_TEST(test_rc_is_lost_100_ms_after_the_last_valid_frame);
  RUN_TEST(test_rc_is_lost_at_exactly_100_ms_the_stopped_side);
  RUN_TEST(test_used_channel_outside_900_2100_us_is_a_bad_frame);
  RUN_TEST(test_bad_frames_do_not_hold_off_rc_loss);
  RUN_TEST(test_swc_is_confirmed_by_2_frames_in_a_row);
  RUN_TEST(test_kill_frame_is_a_valid_kill_frame_of_this_tick_with_kill_confirmed);
  RUN_TEST(test_swc_thresholds_are_those_of_bench_ibus_monitor);
  RUN_TEST(test_one_frame_flicker_does_not_change_swc);
  RUN_TEST(test_kill_to_manual_is_one_arm_request);
  RUN_TEST(test_manual_at_boot_is_no_arm_request);
  RUN_TEST(test_rc_loss_forgets_swc_so_kill_is_needed_again);
  RUN_TEST(test_a_gap_that_no_tick_saw_still_forgets_swc);
  RUN_TEST(test_manual_to_auto_is_an_autonomous_request);
  RUN_TEST(test_edge_taken_back_in_the_same_tick_is_no_edge);
  RUN_TEST(test_kill_confirmed_inside_one_tick_is_reported_even_if_taken_back);
  RUN_TEST(test_sticks_are_centered_strictly_inside_the_5_percent_deadband);
  RUN_TEST(test_override_is_a_stick_at_30_percent_or_more);
  RUN_TEST(test_sticks_are_minus_1_to_plus_1_and_0_in_the_deadband);
  RUN_TEST(test_layer_b_uses_the_mux_thresholds_and_hysteresis);
  RUN_TEST(test_layer_b_is_kept_when_the_rc_is_lost);
  RUN_TEST(test_fresh_frame_is_needed_after_an_eeprom_write);
  RUN_TEST(test_rc_frame_counts);
  RUN_TEST(test_boot_with_the_pin_high_is_holdoff_then_released);
  RUN_TEST(test_boot_with_the_pin_low_is_pressed);
  RUN_TEST(test_low_is_pressed_in_the_same_tick_from_every_phase);
  RUN_TEST(test_high_must_last_20_ms_to_leave_pressed);
  RUN_TEST(test_low_in_holdoff_starts_the_holdoff_over);
  RUN_TEST(test_released_1_s_after_holdoff_begins);
  RUN_TEST(test_command_never_received_is_stale);
  RUN_TEST(test_command_is_fresh_until_500_ms_after_the_last_new_seq_and_stale_at_500);
  RUN_TEST(test_same_seq_does_not_refresh);
  RUN_TEST(test_command_values_pass_through);
  RUN_TEST(test_mailbox_starts_as_none);
  RUN_TEST(test_finite_command_is_stored_and_raises_seq);
  RUN_TEST(test_nan_or_inf_command_is_dropped_and_counted);
  RUN_TEST(test_seq_skips_0_on_wrap);
  return TestSummary("test_input");
}
