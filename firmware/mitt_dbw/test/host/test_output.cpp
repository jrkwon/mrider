// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Output (04 §8, §2): the default-constructed ActuatorOut is the safe output -- both pulses
// neutral, gate LOW -- and OutputArbiter is the last gate before the pins: the neutral constant
// where 04 §8.1 asks for it, 1500 + effort x 500 us within 1000-2000 us and the effort ceilings
// otherwise, and the relay gate order of 04 §8.2 (LOW at boot, HIGH only by arm, LOW in the same
// tick when the E-stop sense leaves RELEASED, DROP then LOW after 40 ms of neutral).
//   ./test/host/run_host_tests.sh

#include <math.h>
#include <stdint.h>

#include <limits>
#include <optional>

#include "check.h"
#include "config/mitt_config.h"
#include "core/control/gains.h"
#include "core/dbw_logic.h"
#include "core/output_arbiter.h"
#include "core/supervisor.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "sim/vehicle_fixture.h"

namespace {

using mitt::config::kTickUs;
using mitt::core::ActuatorOut;
using mitt::core::BootInputs;
using mitt::core::DbwLogic;
using mitt::core::EffortPulse;
using mitt::core::EstopPhase;
using mitt::core::GateState;
using mitt::core::I2cStatus;
using mitt::core::LayerB;
using mitt::core::OutputArbiter;
using mitt::core::Pulse;
using mitt::core::SupervisorState;
using mitt::core::SupOut;
using mitt::core::TickInputs;
using mitt::core::TickOutputs;

constexpr uint32_t kDropUs = mitt::config::kGateDropAfterNeutralUs;

bool IsSafe(const ActuatorOut& a) {
  return a.steer.neutral && a.drive.neutral && a.gate == GateState::kLow && !a.gate_pin_high();
}

bool Near(float a, float b) { return fabsf(a - b) <= 1e-3f; }

void test_default_pulse_is_neutral_at_1500_us() {
  const Pulse p;
  CHECK(p.neutral);
  CHECK(p.us == mitt::config::kPulseNeutralUs);
  CHECK(p.us == 1500.0f);  // 04 §8.1, the MDDS30 RC neutral
}

void test_default_actuator_out_is_both_pulses_neutral_and_gate_low() {
  const ActuatorOut a;
  CHECK(a.steer.neutral);
  CHECK(a.drive.neutral);
  CHECK(a.gate == GateState::kLow);
  CHECK(!a.gate_pin_high());  // pin 21 LOW = STOCK
  CHECK(IsSafe(a));
}

void test_gate_pin_is_high_in_high_and_drop() {
  ActuatorOut a;
  a.gate = GateState::kHigh;
  CHECK(a.gate_pin_high());
  a.gate = GateState::kDrop;  // still DBW while centering before the drop (04 §8.2)
  CHECK(a.gate_pin_high());
  a.gate = GateState::kLow;
  CHECK(!a.gate_pin_high());
}

void test_default_tick_outputs_are_the_safe_output() {
  const TickOutputs out;
  CHECK(IsSafe(out.actuator));
}

void test_default_tick_inputs_are_the_safe_side() {
  const TickInputs in;
  CHECK(in.now_us == 0);
  CHECK(in.dt_us == mitt::config::kTickUs);
  CHECK(in.angle.status == I2cStatus::kSkipped);  // no read unless the tick makes one
  CHECK(in.wheel_ticks == 0);
  CHECK(!in.estop_high);  // pressed
  CHECK(in.ibus.size == 0);
  CHECK(!in.link_up);
  CHECK(in.command.seq == 0);      // no command: CommandFreshness says stale
  CHECK(BootInputs{}.estop_high);  // the hold-off: the side that waits
}

// ---- the pulse of one line ----------------------------------------------------------------------

void test_pulse_is_1500_plus_effort_times_500_within_1000_2000_us() {
  CHECK(!EffortPulse(0.0f, 1.0f).neutral);  // computed, not the neutral constant
  CHECK(Near(EffortPulse(0.0f, 1.0f).us, 1500.0f));
  CHECK(Near(EffortPulse(0.5f, 1.0f).us, 1750.0f));
  CHECK(Near(EffortPulse(-0.5f, 1.0f).us, 1250.0f));
  CHECK(Near(EffortPulse(1.0f, 1.0f).us, 2000.0f));
  CHECK(Near(EffortPulse(-1.0f, 1.0f).us, 1000.0f));
  CHECK(Near(EffortPulse(2.0f, 3.0f).us, 2000.0f));  // the pulse range holds past any ceiling
  CHECK(Near(EffortPulse(-2.0f, 3.0f).us, 1000.0f));
}

void test_effort_is_limited_to_its_ceiling() {
  CHECK(Near(EffortPulse(0.8f, 0.3f).us, 1650.0f));
  CHECK(Near(EffortPulse(-0.8f, 0.3f).us, 1350.0f));
  CHECK(Near(EffortPulse(0.2f, 0.3f).us, 1600.0f));
}

void test_effort_that_is_not_a_number_gives_the_neutral_constant() {
  CHECK(EffortPulse(std::numeric_limits<float>::quiet_NaN(), 1.0f).neutral);
  CHECK(EffortPulse(std::numeric_limits<float>::infinity(), 1.0f).neutral);
  CHECK(EffortPulse(-std::numeric_limits<float>::infinity(), 1.0f).neutral);
  CHECK(EffortPulse(0.5f, std::numeric_limits<float>::quiet_NaN()).neutral);
}

// ---- OutputArbiter -----------------------------------------------------------------------------

SupOut Sup(SupervisorState state, bool arm = false, bool drop = false) {
  SupOut s;
  s.state = state;
  s.arm = arm;
  s.drop = drop;
  return s;
}

// An OutputArbiter driven tick by tick.
struct ArbiterRig {
  ActuatorOut Step(const SupOut& sup, EstopPhase estop = EstopPhase::kReleased,
                   LayerB layer_b = LayerB::kOff, float steer = 0.0f, float drive = 0.0f) {
    now_us += kTickUs;
    out = arbiter.Update(sup, estop, layer_b, steer, drive, now_us);
    return out;
  }
  // Armed: the arm tick, then MANUAL_RC for `ms`.
  void Arm(uint32_t ms = 200) {
    Step(Sup(SupervisorState::kArming, /*arm=*/true));
    for (uint32_t t = 0; t < ms * 1000u; t += kTickUs) Step(Sup(SupervisorState::kManualRc));
  }

  OutputArbiter arbiter;
  uint64_t now_us = 0;
  ActuatorOut out;
};

// The ceilings are [MEASURE] fractions of the pulse swing (04 §6, §7, §8.1); the default steering
// gains never exceed them, and the arbiter holds any effort to them. True with the shipped 0 and
// with a bench value alike.
void test_ceilings_are_fractions_and_default_gains_stay_below_them() {
  using mitt::config::kDriveEffortCeiling;
  using mitt::config::kSteerEffortCeiling;
  CHECK(kSteerEffortCeiling >= 0.0f && kSteerEffortCeiling <= 1.0f);
  CHECK(kDriveEffortCeiling >= 0.0f && kDriveEffortCeiling <= 1.0f);
  CHECK(mitt::core::DefaultGains().steer.effort_max <= kSteerEffortCeiling);
  CHECK(mitt::core::DefaultGains().drive.effort_max <= kDriveEffortCeiling);
  // 0 < effort_max only once the bench raised the ceiling; with 0 the loop is disabled.
  CHECK(mitt::core::DefaultGains().steer.effort_max ==
        (kSteerEffortCeiling < mitt::config::kSteerEffortMaxDefault
             ? kSteerEffortCeiling
             : mitt::config::kSteerEffortMaxDefault));
  CHECK(mitt::core::DefaultGains().drive.effort_max ==
        (kDriveEffortCeiling < mitt::config::kDriveEffortMaxDefault
             ? kDriveEffortCeiling
             : mitt::config::kDriveEffortMaxDefault));
  ArbiterRig rig;
  rig.Arm();
  const ActuatorOut a =
      rig.Step(Sup(SupervisorState::kManualRc), EstopPhase::kReleased, LayerB::kOff, 1.0f, -1.0f);
  CHECK(!a.steer.neutral);  // computed ...
  CHECK(!a.drive.neutral);
  CHECK(Near(a.steer.us, 1500.0f + kSteerEffortCeiling * 500.0f));  // ... and held to the ceiling
  CHECK(Near(a.drive.us, 1500.0f - kDriveEffortCeiling * 500.0f));
}

void test_pulses_are_the_neutral_constant_when_04_8_1_says_so() {
  struct Case {
    SupervisorState state;
    EstopPhase estop;
    LayerB layer_b;
  };
  const Case cases[] = {
      {SupervisorState::kManualRc, EstopPhase::kPressed, LayerB::kOff},  // E-stop not RELEASED
      {SupervisorState::kManualRc, EstopPhase::kHoldoff, LayerB::kOff},
      {SupervisorState::kEstopNeutral, EstopPhase::kReleased, LayerB::kOff},  // ESTOP-NEUTRAL
      {SupervisorState::kArming, EstopPhase::kReleased, LayerB::kOff},        // ARMING
      {SupervisorState::kManualRc, EstopPhase::kReleased, LayerB::kOn},       // Layer B
      {SupervisorState::kManualRc, EstopPhase::kReleased, LayerB::kUnknown},  // not known: as on
      {SupervisorState::kEstopCentering, EstopPhase::kPressed, LayerB::kOff},
  };
  for (const Case& c : cases) {
    OutputArbiter arbiter;
    const ActuatorOut a = arbiter.Update(Sup(c.state), c.estop, c.layer_b, 0.5f, 0.5f, kTickUs);
    CHECK(a.steer.neutral);
    CHECK(a.drive.neutral);
  }
  OutputArbiter running;
  const ActuatorOut a = running.Update(Sup(SupervisorState::kManualRc), EstopPhase::kReleased,
                                       LayerB::kOff, 0.0f, 0.0f, kTickUs);
  CHECK(!a.steer.neutral);
  CHECK(!a.drive.neutral);
}

void test_centering_computes_steering_and_holds_drive_neutral() {
  OutputArbiter arbiter;
  const ActuatorOut a = arbiter.Update(Sup(SupervisorState::kEstopCentering), EstopPhase::kReleased,
                                       LayerB::kOff, 0.4f, 0.4f, kTickUs);
  CHECK(!a.steer.neutral);
  CHECK(a.drive.neutral);  // drive 0 at once on any ESTOP (04 §5.2)
}

void test_gate_is_low_at_boot_and_goes_high_only_by_arm() {
  ArbiterRig rig;
  CHECK(rig.arbiter.gate() == GateState::kLow);
  for (int i = 0; i < 50; ++i) rig.Step(Sup(SupervisorState::kManualRc));
  CHECK(rig.out.gate == GateState::kLow);  // a state is not an arm
  rig.Step(Sup(SupervisorState::kArming, /*arm=*/true));
  CHECK(rig.out.gate == GateState::kHigh);
  CHECK(rig.out.steer.neutral && rig.out.drive.neutral);  // ARMING keeps the neutral constant
  CHECK(rig.arbiter.gate() == GateState::kHigh);
}

void test_estop_sense_not_released_drops_the_gate_in_the_same_tick() {
  ArbiterRig rig;
  rig.Arm();
  ActuatorOut a = rig.Step(Sup(SupervisorState::kManualRc), EstopPhase::kPressed);
  CHECK(a.gate == GateState::kLow);
  CHECK(a.steer.neutral && a.drive.neutral);  // in the same tick
  // an arm cannot raise it while the sense is not RELEASED
  a = rig.Step(Sup(SupervisorState::kArming, /*arm=*/true), EstopPhase::kHoldoff);
  CHECK(a.gate == GateState::kLow);
  // from DROP too
  ArbiterRig dropping;
  dropping.Arm();
  dropping.Step(Sup(SupervisorState::kEstopNeutral, false, /*drop=*/true));
  CHECK(dropping.out.gate == GateState::kDrop);
  CHECK(
      dropping.Step(Sup(SupervisorState::kEstopNeutral, false, true), EstopPhase::kPressed).gate ==
      GateState::kLow);
}

// 04 §8.2: LOW two PWM periods after the neutral constant was written. The app writes the pins
// after Update(), so the count starts at the next tick's now_us, the first time stamp after the
// write: normally one tick after the tick that decided the neutral.
void test_drop_goes_low_40_ms_after_the_neutral_constant_was_written() {
  ArbiterRig rig;
  rig.Arm();
  rig.Step(Sup(SupervisorState::kEstopNeutral, false, /*drop=*/true));  // SwC KILL
  // The pins of that tick are written after it: the 40 ms count from the next tick's now_us.
  const uint64_t written_by = rig.now_us + kTickUs;
  CHECK(rig.out.gate == GateState::kDrop);
  CHECK(rig.out.gate_pin_high());  // still DBW
  CHECK(rig.out.steer.neutral && rig.out.drive.neutral);
  while (rig.Step(Sup(SupervisorState::kEstopNeutral, false, true)).gate == GateState::kDrop) {
  }
  CHECK(rig.out.gate == GateState::kLow);
  CHECK(rig.now_us - written_by >= kDropUs);
  CHECK(rig.now_us - written_by < kDropUs + kTickUs);
  // the drop is an event: it goes on to LOW even if the cause is gone
  ArbiterRig gone;
  gone.Arm();
  gone.Step(Sup(SupervisorState::kEstopNeutral, false, true));
  for (int i = 0; i < 20; ++i) gone.Step(Sup(SupervisorState::kEstopNeutral));
  CHECK(gone.out.gate == GateState::kLow);
}

// The tick that decided the neutral can be long: its pins are written after its AS5600 read, up
// to ~66 ms with a stuck bus (stock Wire, 04 §3.2), and the late tick after it runs at once. That
// time is not neutral on the pins, so it does not count toward the 40 ms.
void test_a_long_tick_before_the_neutral_write_does_not_count_toward_the_40_ms() {
  ArbiterRig rig;
  rig.Arm();
  rig.Step(Sup(SupervisorState::kEstopNeutral));  // a software ESTOP (angle fault): gate kept
  CHECK(rig.out.gate == GateState::kHigh);
  CHECK(rig.out.steer.neutral && rig.out.drive.neutral);
  rig.now_us += 66000;  // the stuck read of that tick; the pins are written after it
  rig.Step(Sup(SupervisorState::kEstopNeutral, false, /*drop=*/true));  // SwC KILL
  CHECK(rig.out.gate == GateState::kDrop);  // not LOW: no neutral has been on the pins for 40 ms
  const uint64_t written_by = rig.now_us;
  while (rig.Step(Sup(SupervisorState::kEstopNeutral, false, true)).gate == GateState::kDrop) {
  }
  CHECK(rig.out.gate == GateState::kLow);
  CHECK(rig.now_us - written_by >= kDropUs);
  CHECK(rig.now_us - written_by < kDropUs + kTickUs);
}

void test_drop_after_40_ms_of_neutral_already_is_low_at_once() {
  ArbiterRig rig;
  rig.Arm();
  for (int i = 0; i < 20; ++i) rig.Step(Sup(SupervisorState::kEstopNeutral));  // software ESTOP
  CHECK(rig.out.gate == GateState::kHigh);
  rig.Step(Sup(SupervisorState::kEstopNeutral, false, /*drop=*/true));
  CHECK(rig.out.gate == GateState::kLow);
}

void test_a_computed_1500_is_not_the_neutral_constant() {
  // MANUAL_RC with zero effort writes a computed 1500 us: the 40 ms start at the drop.
  ArbiterRig rig;
  rig.Arm(500);
  rig.Step(Sup(SupervisorState::kEstopNeutral, false, /*drop=*/true));
  CHECK(rig.out.gate == GateState::kDrop);
}

void test_layer_b_on_or_unknown_while_dropping_is_low_in_the_same_tick() {
  for (LayerB layer_b : {LayerB::kOn, LayerB::kUnknown}) {
    ArbiterRig rig;
    rig.Arm();
    rig.Step(Sup(SupervisorState::kEstopNeutral, false, /*drop=*/true), EstopPhase::kReleased,
             layer_b);
    CHECK(rig.out.gate == GateState::kLow);
  }
  ArbiterRig later;  // Layer B switched on during the drop
  later.Arm();
  later.Step(Sup(SupervisorState::kEstopNeutral, false, true));
  CHECK(later.out.gate == GateState::kDrop);
  later.Step(Sup(SupervisorState::kEstopNeutral, false, true), EstopPhase::kReleased, LayerB::kOn);
  CHECK(later.out.gate == GateState::kLow);
}

void test_arm_while_dropping_cancels_the_drop() {
  ArbiterRig rig;
  rig.Arm();
  rig.Step(Sup(SupervisorState::kEstopNeutral, false, /*drop=*/true));
  rig.Step(Sup(SupervisorState::kEstopNeutral, false, true));
  CHECK(rig.out.gate == GateState::kDrop);
  rig.Step(Sup(SupervisorState::kArming, /*arm=*/true));
  CHECK(rig.out.gate == GateState::kHigh);
  for (int i = 0; i < 30; ++i) rig.Step(Sup(SupervisorState::kArming));
  CHECK(rig.out.gate == GateState::kHigh);
}

void test_software_estop_keeps_the_gate() {
  // Layer B, an angle fault, a lost session: ESTOP without the drop event (04 §8.2, 12 X4).
  ArbiterRig rig;
  rig.Arm();
  for (int i = 0; i < 300; ++i) {
    rig.Step(Sup(SupervisorState::kEstopNeutral), EstopPhase::kReleased,
             i < 150 ? LayerB::kOff : LayerB::kOn);
  }
  CHECK(rig.out.gate == GateState::kHigh);
  CHECK(rig.out.steer.neutral && rig.out.drive.neutral);
}

// ---- DbwLogic --------------------------------------------------------------------------------

void test_logic_without_a_transmitter_never_leaves_the_safe_output() {
  // No i-BUS frames: no arm, whatever the sensors say; the pin may be released or pressed.
  for (bool with_c0 : {true, false}) {
    DbwLogic logic(mitt::test::Vehicle2Like());
    logic.Begin(BootInputs{with_c0 ? std::optional<uint16_t>(mitt::test::kC0) : std::nullopt,
                           /*estop_high=*/false});
    bool all_safe = true;
    TickInputs in;
    for (int i = 0; i < 1000; ++i) {
      in.now_us += mitt::config::kTickUs;
      in.dt_us = (i % 3 == 0) ? mitt::config::kDtMinUs : mitt::config::kDtMaxUs;
      in.angle = (i % 7 == 0) ? mitt::test::Failed(I2cStatus::kNak)
                              : mitt::test::Good(static_cast<uint16_t>(2048 + i % 50));
      in.wheel_ticks = 3 * i;
      in.estop_high = i > 100;
      in.link_up = i % 200 < 100;
      if (!IsSafe(logic.Update(in).actuator)) all_safe = false;
    }
    CHECK(all_safe);
    CHECK(logic.EstopNeutral());
    in.now_us = UINT64_MAX;  // past the 2^32 us wrap
    CHECK(IsSafe(logic.Update(in).actuator));
  }
}

void test_logic_starts_in_estop_neutral_with_the_gate_low() {
  DbwLogic logic(mitt::test::Vehicle2Like());
  CHECK(logic.EstopNeutral());
  CHECK(logic.gate() == GateState::kLow);
  logic.Begin(BootInputs{mitt::test::kC0, /*estop_high=*/true});
  CHECK(logic.EstopNeutral());
  CHECK(logic.state() == SupervisorState::kEstopNeutral);
  CHECK(IsSafe(logic.Update(TickInputs{}).actuator));
  CHECK(logic.EstopNeutral());
}

}  // namespace

int main() {
  RUN_TEST(test_default_pulse_is_neutral_at_1500_us);
  RUN_TEST(test_default_actuator_out_is_both_pulses_neutral_and_gate_low);
  RUN_TEST(test_gate_pin_is_high_in_high_and_drop);
  RUN_TEST(test_default_tick_outputs_are_the_safe_output);
  RUN_TEST(test_default_tick_inputs_are_the_safe_side);
  RUN_TEST(test_pulse_is_1500_plus_effort_times_500_within_1000_2000_us);
  RUN_TEST(test_effort_is_limited_to_its_ceiling);
  RUN_TEST(test_effort_that_is_not_a_number_gives_the_neutral_constant);
  RUN_TEST(test_ceilings_are_fractions_and_default_gains_stay_below_them);
  RUN_TEST(test_pulses_are_the_neutral_constant_when_04_8_1_says_so);
  RUN_TEST(test_centering_computes_steering_and_holds_drive_neutral);
  RUN_TEST(test_gate_is_low_at_boot_and_goes_high_only_by_arm);
  RUN_TEST(test_estop_sense_not_released_drops_the_gate_in_the_same_tick);
  RUN_TEST(test_drop_goes_low_40_ms_after_the_neutral_constant_was_written);
  RUN_TEST(test_a_long_tick_before_the_neutral_write_does_not_count_toward_the_40_ms);
  RUN_TEST(test_drop_after_40_ms_of_neutral_already_is_low_at_once);
  RUN_TEST(test_a_computed_1500_is_not_the_neutral_constant);
  RUN_TEST(test_layer_b_on_or_unknown_while_dropping_is_low_in_the_same_tick);
  RUN_TEST(test_arm_while_dropping_cancels_the_drop);
  RUN_TEST(test_software_estop_keeps_the_gate);
  RUN_TEST(test_logic_without_a_transmitter_never_leaves_the_safe_output);
  RUN_TEST(test_logic_starts_in_estop_neutral_with_the_gate_low);
  return TestSummary("test_output");
}
