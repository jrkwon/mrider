// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Supervisor (04 §5) at stage 5 (06 §8): the arm conditions (with the S1 and A1 defaults of
// 04 §11; Z1 taken out 2026-12-19), arm as an edge that is never queued, ARMING for 100 ms, every
// stop condition straight to ESTOP-NEUTRAL without a steering loop, CHOOSE with one (CENTERING
// unless a neutral reason, and how CENTERING ends), AUTONOMOUS only on the SwC edge with a fresh
// command and left on a stale one (CHOOSE) or for MANUAL_RC on SwC MANUAL or a stick override,
// the fault bits (the steering ones from the previous tick, SETPOINT_STALE in every state, STALL
// for drive watches 1, 3 and 4), EstopNeutral() false in CENTERING, ARMING and the driving
// states, and latches that arm, NEUTRAL and a long E-stop cycle do not clear (the angle reference
// latch, the steering runaway, the drive watches).
//   ./test/host/run_host_tests.sh

#include <stdint.h>

#include <optional>

#include "check.h"
#include "config/mitt_config.h"
#include "core/control/drive_control.h"
#include "core/input/angle_check.h"
#include "core/input/command_freshness.h"
#include "core/input/estop_sense.h"
#include "core/input/rc_input.h"
#include "core/input/wheel_speed.h"
#include "core/supervisor.h"
#include "core/types.h"
#include "sim/logic_rig.h"
#include "sim/vehicle_fixture.h"

namespace {

using mitt::config::kTickUs;
using mitt::core::AngleOut;
using mitt::core::CommandOut;
using mitt::core::DriveWatch;
using mitt::core::EstopOut;
using mitt::core::EstopPhase;
using mitt::core::FromLastTick;
using mitt::core::GateState;
using mitt::core::LayerB;
using mitt::core::RcOut;
using mitt::core::Supervisor;
using mitt::core::SupervisorState;
using mitt::core::SupOut;
using mitt::core::SwcPos;
using mitt::core::WheelOut;
using mitt::test::Good;
using mitt::test::kC0;
using mitt::test::LogicRig;
using mitt::test::NoMagnet;

// A Supervisor fed hand-made block results, every condition for an arm in place except the edge.
struct SupRig {
  // angle_required false = a vehicle whose steering sensor is not used; can_center true = a
  // steering loop that can center (Supervisor(bool, bool)).
  explicit SupRig(bool angle_required = true, bool can_center = false)
      : sup(angle_required, can_center) {
    angle.ok = true;
    rc.ok = true;
    rc.lost = false;
    rc.swc = SwcPos::kManual;
    rc.sticks_centered = true;
    rc.layer_b = LayerB::kOff;
    estop.phase = EstopPhase::kReleased;
    wheel.stopped = true;
  }

  SupOut Step(uint32_t dt_us = kTickUs) {
    now_us += dt_us;
    out = sup.Update(angle, wheel, rc, estop, cmd, link_up, last, now_us);
    rc.arm_edge = false;  // an edge lasts one tick
    rc.auto_edge = false;
    return out;
  }
  // SwC held at KILL for a tick (in the E-stop phase set now), then KILL -> MANUAL (04 §5.1).
  SupOut ArmEdge() {
    const SwcPos swc = rc.swc;
    rc.swc = SwcPos::kKill;
    rc.kill_frame = true;
    Step();
    rc.swc = swc;
    rc.kill_frame = false;
    rc.arm_edge = true;
    return Step();
  }
  // Armed and in MANUAL_RC.
  void Arm() {
    ArmEdge();
    for (int i = 0; i < 30; ++i) Step();
  }

  Supervisor sup;
  AngleOut angle;
  WheelOut wheel;
  RcOut rc;
  EstopOut estop;
  CommandOut cmd;  // stale: no command since boot
  bool link_up = false;
  FromLastTick last;
  uint64_t now_us = 0;
  SupOut out;
};

void test_boot_state_is_estop_neutral() {
  const Supervisor sup;
  CHECK(sup.state() == SupervisorState::kEstopNeutral);
  CHECK(sup.EstopNeutral());
}

void test_arm_with_every_condition_goes_to_arming() {
  SupRig rig;
  const SupOut out = rig.ArmEdge();
  CHECK(out.arm);
  CHECK(out.state == SupervisorState::kArming);
  CHECK(!rig.sup.EstopNeutral());
}

void test_arming_becomes_manual_rc_after_100_ms() {
  SupRig rig;
  rig.ArmEdge();
  const uint64_t armed_at = rig.now_us;
  while (rig.Step().state == SupervisorState::kArming) {
  }
  CHECK(rig.out.state == SupervisorState::kManualRc);
  CHECK(rig.now_us - armed_at >= 100000u);
  CHECK(rig.now_us - armed_at < 100000u + kTickUs);
  CHECK(!rig.out.arm);  // the arm event was the one tick
  CHECK(!rig.sup.EstopNeutral());
}

void test_arm_needs_every_condition() {
  // 04 §5.1: each condition alone, broken, refuses the arm.
  for (int broken = 0; broken < 10; ++broken) {
    SupRig rig;
    switch (broken) {
      case 0:
        rig.rc.sticks_centered = false;
        break;
      case 1:
        rig.rc.ok = false;
        break;
      case 2:
        rig.angle.ok = false;
        break;  // sensor fault, no c0, reference latch
      case 3:
        rig.estop.phase = EstopPhase::kHoldoff;
        break;
      case 4:
        rig.estop.phase = EstopPhase::kPressed;
        break;
      case 5:
        rig.rc.layer_b = LayerB::kOn;
        break;
      case 6:
        rig.rc.layer_b = LayerB::kUnknown;
        break;
      case 7:
        rig.wheel.stopped = false;
        break;  // A1: still rolling
      case 8:  // S1: connected, then lost
        rig.link_up = true;
        rig.Step();
        rig.link_up = false;
        break;
      case 9:
        break;  // no edge at all
    }
    const SupOut out = broken == 9 ? rig.Step() : rig.ArmEdge();
    CHECK(!out.arm);
    CHECK(out.state == SupervisorState::kEstopNeutral);
  }
}

void test_arm_request_is_an_edge_and_never_queued() {
  SupRig rig;
  rig.estop.phase = EstopPhase::kHoldoff;  // the switch is flipped during the hold-off
  rig.ArmEdge();
  rig.estop.phase = EstopPhase::kReleased;
  for (int i = 0; i < 100; ++i) rig.Step();
  CHECK(rig.out.state == SupervisorState::kEstopNeutral);  // the request is gone
  CHECK(rig.ArmEdge().arm);                                // KILL -> MANUAL again
}

// 04 §5.1: a switch raised during the hold-off is a lost request; KILL -> MANUAL again. An edge
// counts only after a KILL frame came in a tick since the E-stop became RELEASED.
void test_arm_edge_counts_only_after_a_kill_frame_since_released() {
  SupRig rig;
  rig.rc.arm_edge = true;  // no KILL seen at all
  CHECK(!rig.Step().arm);
  rig.estop.phase = EstopPhase::kHoldoff;  // KILL held only during the hold-off
  rig.rc.swc = SwcPos::kKill;
  rig.rc.kill_frame = true;
  rig.Step();
  rig.estop.phase = EstopPhase::kReleased;
  rig.rc.swc = SwcPos::kManual;
  rig.rc.kill_frame = false;
  rig.rc.arm_edge = true;
  CHECK(!rig.Step().arm);
  rig.rc.swc = SwcPos::kKill;  // held in RELEASED, then the E-stop is pressed again
  rig.rc.kill_frame = true;
  rig.Step();
  rig.estop.phase = EstopPhase::kPressed;
  rig.Step();
  rig.estop.phase = EstopPhase::kReleased;
  rig.rc.swc = SwcPos::kManual;
  rig.rc.kill_frame = false;
  rig.rc.arm_edge = true;
  CHECK(!rig.Step().arm);
  CHECK(rig.ArmEdge().arm);  // held at KILL in RELEASED, then up
}

void test_estop_neutral_is_false_in_arming_and_driving_states() {
  SupRig rig;
  rig.ArmEdge();
  CHECK(rig.out.state == SupervisorState::kArming);
  CHECK(!rig.sup.EstopNeutral());
  for (int i = 0; i < 30; ++i) rig.Step();
  CHECK(rig.out.state == SupervisorState::kManualRc);
  CHECK(!rig.sup.EstopNeutral());
}

void test_every_stop_condition_goes_straight_to_estop_neutral() {
  // 04 §5.2 rows, without a steering loop (can_center false): no CENTERING, as at stage 3 and in
  // the shipped config. From ARMING and MANUAL_RC.
  for (int from_arming = 0; from_arming < 2; ++from_arming) {
    for (int cause = 0; cause < 9; ++cause) {
      SupRig rig;
      rig.link_up = true;  // connected, so a lost session can stop it
      if (from_arming) {
        rig.ArmEdge();
      } else {
        rig.Arm();
      }
      switch (cause) {
        case 0:
          rig.estop.phase = EstopPhase::kPressed;
          break;
        case 1:
          rig.estop.phase = EstopPhase::kHoldoff;
          break;
        case 2:
          rig.rc.swc = SwcPos::kKill;
          break;
        case 3:
          rig.rc.ok = false;
          rig.rc.lost = true;
          rig.rc.swc = SwcPos::kUnknown;
          break;
        case 4:
          rig.rc.layer_b = LayerB::kOn;
          break;
        case 5:
          rig.rc.layer_b = LayerB::kUnknown;
          break;
        case 6:
          rig.angle.ok = false;
          break;
        case 7:
          rig.link_up = false;
          break;
        case 8:
          rig.rc.ok = false;
          rig.rc.swc = SwcPos::kUnknown;
          break;  // no fresh frame yet
      }
      const SupOut out = rig.Step();
      CHECK(out.state == SupervisorState::kEstopNeutral);
      CHECK(rig.sup.EstopNeutral());
      CHECK(!out.arm);
    }
  }
}

void test_drop_is_swc_kill_or_the_rc_not_ok() {
  struct Case {
    int cause;
    bool drop;
  };
  const Case cases[] = {{0, true}, {1, true}, {2, false}, {3, false}, {4, false}};
  for (const Case& c : cases) {
    SupRig rig;
    rig.link_up = true;
    rig.Arm();
    switch (c.cause) {
      case 0:
        rig.rc.swc = SwcPos::kKill;
        break;  // the deliberate STOCK path
      case 1:
        rig.rc.ok = false;
        rig.rc.swc = SwcPos::kUnknown;
        break;  // RC lost
      case 2:
        rig.rc.layer_b = LayerB::kOn;
        break;  // software ESTOPs keep the gate
      case 3:
        rig.angle.ok = false;
        break;
      case 4:
        rig.link_up = false;
        break;
    }
    const SupOut out = rig.Step();
    CHECK(out.state == SupervisorState::kEstopNeutral);
    CHECK(out.drop == c.drop);
  }
}

void test_autonomous_cannot_be_reached_without_commands() {
  SupRig rig;
  rig.Arm();
  rig.rc.swc = SwcPos::kAuto;
  rig.rc.auto_edge = true;
  CHECK(rig.Step().state == SupervisorState::kManualRc);  // no fresh command
  for (int i = 0; i < 200; ++i) CHECK(rig.Step().state == SupervisorState::kManualRc);
}

void test_faults_show_the_angle_and_rc_loss_in_every_state() {
  // No command in this rig: SETPOINT_STALE is on throughout (04 §5.4, every state).
  constexpr uint16_t kStale = mitt::core::kFaultSetpointStale;
  SupRig rig;
  CHECK(rig.Step().faults == kStale);
  rig.angle.ok = false;
  CHECK(rig.Step().faults == (mitt::core::kFaultEncoder | kStale));
  rig.rc.ok = false;
  rig.rc.lost = true;
  CHECK(rig.Step().faults == (mitt::core::kFaultEncoder | mitt::core::kFaultRcLoss | kStale));
  rig.angle.ok = true;
  CHECK(rig.Step().faults == (mitt::core::kFaultRcLoss | kStale));
  rig.rc.lost = false;  // waiting for a fresh frame after a zero: not a loss
  CHECK(rig.Step().faults == kStale);
  SupRig driving;
  driving.Arm();
  CHECK(driving.out.state == SupervisorState::kManualRc);
  CHECK(driving.out.faults == kStale);
}

void test_session_never_connected_allows_arm() {
  // S1 default: safety.md §4.4 step 3 runs with the laptop off.
  SupRig rig;
  rig.link_up = false;
  CHECK(rig.ArmEdge().arm);
}

void test_session_lost_stops_and_blocks_arm_until_it_reconnects() {
  SupRig rig;
  rig.link_up = true;
  rig.Arm();
  CHECK(rig.out.state == SupervisorState::kManualRc);
  rig.link_up = false;
  CHECK(rig.Step().state == SupervisorState::kEstopNeutral);
  CHECK(!rig.out.drop);  // the gate stays (04 §5.2)
  for (int i = 0; i < 100; ++i) rig.Step();
  CHECK(!rig.ArmEdge().arm);
  rig.link_up = true;  // reconnected
  rig.Step();
  CHECK(rig.ArmEdge().arm);
}

// A vehicle whose steering sensor is not used (config::kSteerSensorUsed false, team decision
// 2026-12-19): angle_ok neither arms nor stops, the fault bit is still shown, and every other
// arm and stop condition is as before.
void test_unused_steering_sensor_arms_and_runs_without_angle_ok() {
  SupRig rig(/*angle_required=*/false);
  rig.angle.ok = false;
  CHECK(rig.ArmEdge().arm);
  for (int i = 0; i < 30; ++i) rig.Step();
  CHECK(rig.out.state == SupervisorState::kManualRc);  // not a stop condition either
  CHECK(rig.out.faults == (mitt::core::kFaultEncoder | mitt::core::kFaultSetpointStale));
  rig.estop.phase = EstopPhase::kPressed;  // the E-stop still stops
  CHECK(rig.Step().state == SupervisorState::kEstopNeutral);
}

void test_unused_steering_sensor_keeps_every_other_arm_condition() {
  for (int broken = 0; broken < 7; ++broken) {
    SupRig rig(/*angle_required=*/false);
    rig.angle.ok = false;
    switch (broken) {
      case 0:
        rig.rc.sticks_centered = false;
        break;
      case 1:
        rig.rc.ok = false;
        break;
      case 2:
        rig.estop.phase = EstopPhase::kHoldoff;
        break;
      case 3:
        rig.estop.phase = EstopPhase::kPressed;
        break;
      case 4:
        rig.rc.layer_b = LayerB::kOn;
        break;
      case 5:
        rig.rc.layer_b = LayerB::kUnknown;
        break;
      case 6:
        rig.wheel.stopped = false;
        break;
    }
    const SupOut out = rig.ArmEdge();
    CHECK(!out.arm);
    CHECK(out.state == SupervisorState::kEstopNeutral);
  }
}

void test_last_tick_gate_does_not_change_stage_3_decisions() {
  // Without a steering loop (can_center false, the stage 3 behaviour) the last gate changes
  // nothing: every stop is ESTOP-NEUTRAL anyway.
  for (int g = 0; g < 3; ++g) {
    SupRig rig;
    rig.last.gate = static_cast<mitt::core::GateState>(g);
    CHECK(rig.ArmEdge().arm);
    rig.rc.swc = SwcPos::kKill;
    CHECK(rig.Step().state == SupervisorState::kEstopNeutral);
  }
}

// ---- CHOOSE and CENTERING (04 §5.1, §5.2), with a steering loop ---------------------------------

// Armed with a steering loop that can center, the gate HIGH as the arbiter left it.
SupRig ArmedWithLoop(bool from_arming = false) {
  SupRig rig(/*angle_required=*/true, /*can_center=*/true);
  rig.link_up = true;  // connected, so a lost session can stop it
  if (from_arming) {
    rig.ArmEdge();
  } else {
    rig.Arm();
  }
  rig.last.gate = GateState::kHigh;
  return rig;
}

void test_stop_without_a_neutral_reason_goes_to_centering() {
  // KILL, RC lost, session lost, a drive watch: the motor has power and the angle is good
  // (04 §5.2; a drive latch is not a neutral reason, the steering can still center).
  for (int from_arming = 0; from_arming < 2; ++from_arming) {
    for (int cause = 0; cause < 4; ++cause) {
      SupRig rig = ArmedWithLoop(from_arming != 0);
      switch (cause) {
        case 0:
          rig.rc.swc = SwcPos::kKill;
          break;
        case 1:
          rig.rc.ok = false;
          rig.rc.lost = true;
          rig.rc.swc = SwcPos::kUnknown;
          break;
        case 2:
          rig.link_up = false;
          break;
        case 3:
          rig.last.drive.watch = DriveWatch::kSign;
          break;
      }
      const SupOut out = rig.Step();
      CHECK(out.state == SupervisorState::kEstopCentering);
      CHECK(!rig.sup.EstopNeutral());
      CHECK(out.drop == (cause <= 1));  // KILL and RC loss drop the gate after centering
    }
  }
}

void test_neutral_reasons_go_straight_to_neutral() {
  // 04 §5.2: E-stop not RELEASED, angle_ok false, Layer B on or unknown, the gate LOW in the
  // previous tick, a latched runaway; and no loop that could center.
  for (int reason = 0; reason < 8; ++reason) {
    SupRig rig = ArmedWithLoop();
    switch (reason) {
      case 0:
        rig.estop.phase = EstopPhase::kPressed;
        break;
      case 1:
        rig.angle.ok = false;
        break;
      case 2:
        rig.rc.layer_b = LayerB::kOn;
        break;
      case 3:
        rig.rc.layer_b = LayerB::kUnknown;
        break;
      case 4:  // KILL, but the gate was already LOW: Teensy pulses reach no motor
        rig.last.gate = GateState::kLow;
        rig.rc.swc = SwcPos::kKill;
        break;
      case 5:  // the runaway the loop reported in the previous tick
        rig.last.steer.runaway = true;
        break;
      case 6:
        rig.estop.phase = EstopPhase::kHoldoff;
        break;
      case 7:  // KILL, without a loop
        rig = SupRig(true, /*can_center=*/false);
        rig.Arm();
        rig.last.gate = GateState::kHigh;
        rig.rc.swc = SwcPos::kKill;
        break;
    }
    CHECK(rig.Step().state == SupervisorState::kEstopNeutral);
    CHECK(rig.sup.EstopNeutral());
  }
}

void test_centering_ends_on_centered_stuck_1_5_s_or_a_neutral_reason() {
  for (int end = 0; end < 7; ++end) {
    SupRig rig = ArmedWithLoop();
    rig.rc.swc = SwcPos::kKill;
    CHECK(rig.Step().state == SupervisorState::kEstopCentering);
    for (int i = 0; i < 20; ++i) CHECK(rig.Step().state == SupervisorState::kEstopCentering);
    switch (end) {
      case 0:
        rig.last.steer.centered = true;
        break;
      case 1:
        rig.last.steer.centering_stuck = true;
        break;
      case 2: {
        // 1.5 s at the latest
        const uint64_t entered_us = rig.now_us - 20 * uint64_t{kTickUs};  // the KILL tick
        while (rig.now_us + kTickUs - entered_us < 1500000u) {
          CHECK(rig.Step().state == SupervisorState::kEstopCentering);
        }
        break;
      }
      case 3:
        rig.estop.phase = EstopPhase::kPressed;
        break;
      case 4:
        rig.rc.layer_b = LayerB::kOn;
        break;
      case 5:
        rig.angle.ok = false;
        break;
      case 6:
        rig.last.gate = GateState::kLow;
        break;
    }
    CHECK(rig.Step().state == SupervisorState::kEstopNeutral);
    CHECK(rig.sup.EstopNeutral());
  }
}

void test_estop_neutral_is_false_in_centering() {
  SupRig rig = ArmedWithLoop();
  rig.rc.swc = SwcPos::kKill;
  for (int i = 0; i < 100; ++i) {
    CHECK(rig.Step().state == SupervisorState::kEstopCentering);
    CHECK(!rig.sup.EstopNeutral());  // no session creation, zero or gain write while centering
  }
}

void test_arm_during_centering_goes_to_arming() {
  SupRig rig = ArmedWithLoop();
  rig.rc.swc = SwcPos::kKill;  // KILL: centering, the gate dropping
  rig.rc.kill_frame = true;
  CHECK(rig.Step().state == SupervisorState::kEstopCentering);
  rig.Step();
  rig.rc.kill_frame = false;
  rig.rc.swc = SwcPos::kManual;  // KILL -> MANUAL while centering, every condition in place
  rig.rc.arm_edge = true;
  const SupOut out = rig.Step();
  CHECK(out.arm);  // the arbiter cancels the drop (04 §8.2)
  CHECK(out.state == SupervisorState::kArming);
}

// ---- the steering runaway latch (04 §5.3, 06 §4.4) ----------------------------------------------

void test_runaway_latches_neutral_and_blocks_arm_until_reboot() {
  for (int where = 0; where < 2; ++where) {
    SupRig rig = ArmedWithLoop();
    if (where == 1) {  // found while centering
      rig.rc.swc = SwcPos::kKill;
      CHECK(rig.Step().state == SupervisorState::kEstopCentering);
      rig.rc.swc = SwcPos::kManual;
    }
    rig.last.steer.runaway = true;  // one tick's event
    CHECK(rig.Step().state == SupervisorState::kEstopNeutral);
    rig.last.steer.runaway = false;
    CHECK(rig.sup.runaway_latched());
    CHECK(!rig.out.drop);  // a software stop: the gate stays (04 §5.2)
    for (int i = 0; i < 10; ++i) CHECK(!rig.ArmEdge().arm);
    rig.estop.phase = EstopPhase::kPressed;  // a long E-stop cycle
    for (int i = 0; i < 600; ++i) rig.Step();
    rig.estop.phase = EstopPhase::kHoldoff;
    rig.Step();
    rig.estop.phase = EstopPhase::kReleased;
    CHECK(!rig.ArmEdge().arm);
    CHECK(rig.sup.runaway_latched());
    CHECK(rig.out.state == SupervisorState::kEstopNeutral);
  }
  SupRig rebooted(true, true);  // only a reboot clears it
  CHECK(!rebooted.sup.runaway_latched());
  CHECK(rebooted.ArmEdge().arm);
}

// ---- the steering fault bits --------------------------------------------------------------------

void test_at_limit_and_steer_stall_bits_come_from_the_last_tick_and_do_not_block_arm() {
  constexpr uint16_t kStale = mitt::core::kFaultSetpointStale;  // no command in this rig
  SupRig rig(true, true);
  rig.last.steer.at_limit = true;
  CHECK(rig.Step().faults == (mitt::core::kFaultAtLimit | kStale));
  rig.last.steer.stall = true;
  CHECK(rig.Step().faults == (mitt::core::kFaultAtLimit | mitt::core::kFaultStall | kStale));
  CHECK(rig.ArmEdge().arm);  // 04 §5.4: neither blocks the arm
  for (int i = 0; i < 30; ++i) rig.Step();
  CHECK(rig.out.state == SupervisorState::kManualRc);  // nor stops the car
  // The loop cleared them.
  rig.last.steer = {};
  CHECK(rig.Step().faults == kStale);
}

// ---- latches through DbwLogic ------------------------------------------------------------------

// Releases the E-stop (20 ms + 1 s) with the RC fine; true if RELEASED.
bool Release(LogicRig& rig) {
  rig.estop_high = true;
  return rig.RunUntil(
      [](const LogicRig& r) { return r.logic.estop_sense().phase() == EstopPhase::kReleased; },
      2000);
}

// KILL, then MANUAL: an arm request.
void FlipToManual(LogicRig& rig) {
  rig.sticks.swc_us = mitt::test::kSwcKillUs;
  rig.Run(50);
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  rig.Run(150);
}

void test_reference_latch_survives_arm_requests_neutral_and_a_long_estop_cycle() {
  LogicRig rig;
  rig.Boot(kC0, /*pin20_high=*/false);
  rig.Run(300);
  rig.angle = NoMagnet(kC0);  // a magnet fault, then the value back 2 deg away: latched
  rig.Tick();
  rig.angle = Good(mitt::test::RawForDeg(rig.vehicle, kC0, 2.0f));
  rig.Run(300);
  CHECK(rig.logic.angle_check().reference_latched());
  CHECK(Release(rig));
  FlipToManual(rig);  // an arm request: refused (angle_ok false)
  CHECK(rig.state() == SupervisorState::kEstopNeutral);
  rig.estop_high = false;  // a long E-stop cycle
  rig.Run(2500);
  CHECK(Release(rig));
  FlipToManual(rig);
  CHECK(rig.state() == SupervisorState::kEstopNeutral);
  CHECK(rig.logic.angle_check().reference_latched());
  CHECK((rig.out.status.faults & mitt::core::kFaultEncoder) != 0);
}

// The bench case of 2026-12-19 through DbwLogic: no c0 stored, the AS5600 without a usable
// reading, the sensor marked unused. The arm raises the gate; the E-stop takes it LOW in the tick.
void test_unused_steering_sensor_raises_the_gate_without_c0_or_a_reading() {
  mitt::core::VehicleParams v = mitt::test::Vehicle2Like();
  v.steer_sensor_used = false;
  LogicRig rig(v);
  rig.Boot(std::nullopt, /*pin20_high=*/false);
  rig.angle = NoMagnet(kC0);
  rig.Run(300);
  CHECK(Release(rig));
  FlipToManual(rig);
  CHECK(rig.state() == SupervisorState::kManualRc);
  CHECK(rig.out.actuator.gate_pin_high());
  CHECK(rig.out.actuator.steer.us == 1500.0f);  // stage 3: computed with effort 0
  CHECK(rig.out.actuator.drive.us == 1500.0f);
  CHECK((rig.out.status.faults & mitt::core::kFaultEncoder) != 0);
  rig.estop_high = false;
  rig.Tick();
  CHECK(!rig.out.actuator.gate_pin_high());
}

// The same bench case with the sensor required (the default): no arm, the gate stays LOW.
void test_used_steering_sensor_without_a_reading_never_raises_the_gate() {
  LogicRig rig;
  rig.Boot(std::nullopt, /*pin20_high=*/false);
  rig.angle = NoMagnet(kC0);
  rig.Run(300);
  CHECK(Release(rig));
  FlipToManual(rig);
  CHECK(rig.state() == SupervisorState::kEstopNeutral);
  CHECK(!rig.out.actuator.gate_pin_high());
}

// ---- the command and AUTONOMOUS (04 §4.4, §5.1) -----------------------------------------------

CommandOut FreshCommand() {
  CommandOut c;
  c.fresh = true;
  c.stale = false;
  return c;
}

// Armed, in MANUAL_RC with SwC at AUTO and a fresh command, then the AUTO edge.
SupRig Autonomous(bool can_center = true) {
  SupRig rig(/*angle_required=*/true, can_center);
  rig.link_up = true;
  rig.Arm();
  rig.last.gate = GateState::kHigh;
  rig.cmd = FreshCommand();
  rig.rc.swc = SwcPos::kAuto;
  rig.rc.auto_edge = true;
  rig.Step();
  return rig;
}

void test_autonomous_needs_the_auto_edge_and_a_fresh_command() {
  SupRig rig;
  rig.Arm();
  CHECK(rig.out.state == SupervisorState::kManualRc);
  // SwC at AUTO and a fresh command, but no edge: stays.
  rig.cmd = FreshCommand();
  rig.rc.swc = SwcPos::kAuto;
  for (int i = 0; i < 50; ++i) CHECK(rig.Step().state == SupervisorState::kManualRc);
  // The edge with a stale command: refused, and not kept for later.
  rig.cmd = CommandOut{};
  rig.rc.auto_edge = true;
  CHECK(rig.Step().state == SupervisorState::kManualRc);
  rig.cmd = FreshCommand();
  for (int i = 0; i < 50; ++i) CHECK(rig.Step().state == SupervisorState::kManualRc);
  // The edge with a fresh command: AUTONOMOUS in that tick.
  rig.rc.auto_edge = true;
  CHECK(rig.Step().state == SupervisorState::kAutonomous);
  CHECK(!rig.out.arm);
  CHECK(!rig.sup.EstopNeutral());
  CHECK(rig.out.faults == 0);  // fresh: no SETPOINT_STALE
  for (int i = 0; i < 100; ++i) CHECK(rig.Step().state == SupervisorState::kAutonomous);
}

void test_stale_command_in_autonomous_centers() {
  // 04 §4.4, §5.2: the stream stops -> CHOOSE in that tick. The gate stays (a software stop).
  SupRig rig = Autonomous();
  CHECK(rig.out.state == SupervisorState::kAutonomous);
  rig.cmd = CommandOut{};
  const SupOut out = rig.Step();
  CHECK(out.state == SupervisorState::kEstopCentering);
  CHECK(!out.drop);
  CHECK(out.faults == mitt::core::kFaultSetpointStale);
  rig.last.steer.centered = true;
  CHECK(rig.Step().state == SupervisorState::kEstopNeutral);
  rig.last.steer.centered = false;
  // A stale command does not block the arm (only AUTONOMOUS needs one): back to MANUAL_RC.
  rig.rc.swc = SwcPos::kManual;
  CHECK(rig.ArmEdge().arm);
  for (int i = 0; i < 30; ++i) rig.Step();
  CHECK(rig.out.state == SupervisorState::kManualRc);

  // Without a steering loop it is a neutral stop.
  SupRig no_loop = Autonomous(/*can_center=*/false);
  CHECK(no_loop.out.state == SupervisorState::kAutonomous);
  no_loop.cmd = CommandOut{};
  CHECK(no_loop.Step().state == SupervisorState::kEstopNeutral);
}

void test_stale_command_in_manual_rc_does_not_stop() {
  SupRig rig;
  rig.Arm();
  rig.cmd = FreshCommand();
  for (int i = 0; i < 20; ++i) CHECK(rig.Step().faults == 0);
  rig.cmd = CommandOut{};  // the laptop goes away: MANUAL_RC never reads the command
  for (int i = 0; i < 500; ++i) {
    const SupOut out = rig.Step();
    CHECK(out.state == SupervisorState::kManualRc);
    CHECK(out.faults == mitt::core::kFaultSetpointStale);
  }
}

void test_override_or_swc_manual_leaves_autonomous() {
  for (int how = 0; how < 2; ++how) {
    SupRig rig = Autonomous();
    CHECK(rig.out.state == SupervisorState::kAutonomous);
    if (how == 0) {
      rig.rc.stick_override = true;  // CH1 or CH2 at 30 % or more
    } else {
      rig.rc.swc = SwcPos::kManual;
    }
    const SupOut out = rig.Step();
    CHECK(out.state == SupervisorState::kManualRc);  // no stop, no arm
    CHECK(!out.arm);
    CHECK(!out.drop);
    rig.rc.stick_override = false;
    rig.rc.swc = SwcPos::kAuto;
    // Back only on a new AUTO edge.
    for (int i = 0; i < 50; ++i) CHECK(rig.Step().state == SupervisorState::kManualRc);
    rig.rc.auto_edge = true;
    CHECK(rig.Step().state == SupervisorState::kAutonomous);
  }
  // SwC KILL in AUTONOMOUS is a stop, not MANUAL_RC.
  SupRig kill = Autonomous();
  kill.rc.swc = SwcPos::kKill;
  CHECK(kill.Step().state == SupervisorState::kEstopCentering);
}

// ---- drive latches (04 §5.3, §7) ---------------------------------------------------------------

void test_each_drive_watch_latches_and_blocks_arm_until_reboot() {
  for (const DriveWatch w :
       {DriveWatch::kNoResponse, DriveWatch::kSign, DriveWatch::kEncoder, DriveWatch::kRunDrop}) {
    // 1, 3 and 4 show as FAULT_STALL; 2 has no bit of its own (04 §5.4).
    const unsigned stall =
        w == DriveWatch::kSign ? 0u : static_cast<unsigned>(mitt::core::kFaultStall);
    SupRig rig = ArmedWithLoop();
    rig.last.drive.watch = w;  // one tick's event
    CHECK(rig.Step().state == SupervisorState::kEstopCentering);
    rig.last.drive.watch = DriveWatch::kNone;
    CHECK(rig.sup.drive_latch() == w);
    CHECK(!rig.sup.runaway_latched());
    CHECK(!rig.out.drop);  // a software stop: the gate stays
    CHECK((rig.out.faults & static_cast<unsigned>(mitt::core::kFaultStall)) == stall);
    rig.last.steer.centered = true;
    CHECK(rig.Step().state == SupervisorState::kEstopNeutral);
    rig.last.steer.centered = false;
    // A later, different event does not replace the first.
    rig.last.drive.watch = w == DriveWatch::kSign ? DriveWatch::kEncoder : DriveWatch::kSign;
    rig.Step();
    rig.last.drive.watch = DriveWatch::kNone;
    CHECK(rig.sup.drive_latch() == w);
    for (int i = 0; i < 10; ++i) CHECK(!rig.ArmEdge().arm);
    rig.estop.phase = EstopPhase::kPressed;  // a long E-stop cycle
    for (int i = 0; i < 600; ++i) rig.Step();
    rig.estop.phase = EstopPhase::kHoldoff;
    rig.Step();
    rig.estop.phase = EstopPhase::kReleased;
    CHECK(!rig.ArmEdge().arm);
    CHECK(rig.sup.drive_latch() == w);
    CHECK((rig.out.faults & static_cast<unsigned>(mitt::core::kFaultStall)) == stall);
    CHECK(rig.out.state == SupervisorState::kEstopNeutral);
  }
  // In AUTONOMOUS too; without a steering loop it is a neutral stop.
  SupRig autonomous = Autonomous(/*can_center=*/false);
  autonomous.last.drive.watch = DriveWatch::kRunDrop;
  CHECK(autonomous.Step().state == SupervisorState::kEstopNeutral);
  SupRig rebooted(true, true);  // only a reboot clears it
  CHECK(rebooted.sup.drive_latch() == DriveWatch::kNone);
  CHECK(rebooted.ArmEdge().arm);
}

void test_setpoint_stale_shows_in_every_state_and_does_not_block_arm() {
  constexpr uint16_t kStale = mitt::core::kFaultSetpointStale;
  SupRig rig(true, true);
  rig.link_up = true;
  CHECK(rig.Step().faults == kStale);  // ESTOP-NEUTRAL
  CHECK(rig.ArmEdge().arm);            // stale: arms all the same
  CHECK(rig.out.state == SupervisorState::kArming);
  CHECK(rig.out.faults == kStale);
  for (int i = 0; i < 30; ++i) rig.Step();
  CHECK(rig.out.state == SupervisorState::kManualRc);
  CHECK(rig.out.faults == kStale);
  rig.last.gate = GateState::kHigh;
  rig.rc.swc = SwcPos::kKill;
  CHECK(rig.Step().state == SupervisorState::kEstopCentering);
  CHECK(rig.out.faults == kStale);
  // Fresh: off in each of them.
  rig.cmd = FreshCommand();
  CHECK(rig.Step().faults == 0);
  rig.rc.swc = SwcPos::kManual;
  rig.last.steer.centered = true;
  CHECK(rig.Step().state == SupervisorState::kEstopNeutral);
  rig.last.steer.centered = false;
  CHECK(rig.out.faults == 0);
  CHECK(rig.ArmEdge().faults == 0);
  for (int i = 0; i < 30; ++i) rig.Step();
  CHECK(rig.out.faults == 0);
  rig.rc.swc = SwcPos::kAuto;
  rig.rc.auto_edge = true;
  CHECK(rig.Step().state == SupervisorState::kAutonomous);
  CHECK(rig.out.faults == 0);
}

}  // namespace

int main() {
  RUN_TEST(test_boot_state_is_estop_neutral);
  RUN_TEST(test_arm_with_every_condition_goes_to_arming);
  RUN_TEST(test_arming_becomes_manual_rc_after_100_ms);
  RUN_TEST(test_arm_needs_every_condition);
  RUN_TEST(test_arm_request_is_an_edge_and_never_queued);
  RUN_TEST(test_arm_edge_counts_only_after_a_kill_frame_since_released);
  RUN_TEST(test_estop_neutral_is_false_in_arming_and_driving_states);
  RUN_TEST(test_every_stop_condition_goes_straight_to_estop_neutral);
  RUN_TEST(test_drop_is_swc_kill_or_the_rc_not_ok);
  RUN_TEST(test_autonomous_cannot_be_reached_without_commands);
  RUN_TEST(test_faults_show_the_angle_and_rc_loss_in_every_state);
  RUN_TEST(test_session_never_connected_allows_arm);
  RUN_TEST(test_session_lost_stops_and_blocks_arm_until_it_reconnects);
  RUN_TEST(test_unused_steering_sensor_arms_and_runs_without_angle_ok);
  RUN_TEST(test_unused_steering_sensor_keeps_every_other_arm_condition);
  RUN_TEST(test_last_tick_gate_does_not_change_stage_3_decisions);
  RUN_TEST(test_stop_without_a_neutral_reason_goes_to_centering);
  RUN_TEST(test_neutral_reasons_go_straight_to_neutral);
  RUN_TEST(test_centering_ends_on_centered_stuck_1_5_s_or_a_neutral_reason);
  RUN_TEST(test_estop_neutral_is_false_in_centering);
  RUN_TEST(test_arm_during_centering_goes_to_arming);
  RUN_TEST(test_runaway_latches_neutral_and_blocks_arm_until_reboot);
  RUN_TEST(test_at_limit_and_steer_stall_bits_come_from_the_last_tick_and_do_not_block_arm);
  RUN_TEST(test_reference_latch_survives_arm_requests_neutral_and_a_long_estop_cycle);
  RUN_TEST(test_unused_steering_sensor_raises_the_gate_without_c0_or_a_reading);
  RUN_TEST(test_used_steering_sensor_without_a_reading_never_raises_the_gate);
  RUN_TEST(test_autonomous_needs_the_auto_edge_and_a_fresh_command);
  RUN_TEST(test_stale_command_in_autonomous_centers);
  RUN_TEST(test_stale_command_in_manual_rc_does_not_stop);
  RUN_TEST(test_override_or_swc_manual_leaves_autonomous);
  RUN_TEST(test_each_drive_watch_latches_and_blocks_arm_until_reboot);
  RUN_TEST(test_setpoint_stale_shows_in_every_state_and_does_not_block_arm);
  return TestSummary("test_supervisor");
}
