// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Supervisor (04 §5): the state machine ESTOP (CENTERING, NEUTRAL) -> ARMING -> MANUAL_RC ->
// AUTONOMOUS, the fault bits, and the one test the session, the gain writes and the zero service
// use: EstopNeutral() (06 §5.1).
//
//   arm, ESTOP -> ARMING: SwC KILL -> MANUAL this tick (an edge: never queued, so a request
//     during the hold-off or any other refusal is gone), and all of: sticks centered, rc_ok,
//     angle_ok (only with a used steering sensor, see Supervisor(bool, bool)), E-stop sense
//     RELEASED, Layer B off, vehicle stopped (A1), session condition (S1), no latched fault.
//     The edge counts only if a frame of an earlier tick showed SwC at KILL after the E-stop
//     became RELEASED (RcOut::kill_frame): a switch raised during the hold-off is a lost
//     request, and the driver goes back to KILL and up again (04 §5.1, 04-firmware.md §4.3
//     rule 3 "ignored, not queued"). The 2-frame confirmation of a flip first seen in the
//     hold-off can end after RELEASED: about one frame period on a clean line, up to the 100 ms
//     RC loss time across bad frames, a frame gap or a long loop pass. 04 does not say whether
//     the request is the first frame of the flip or its confirmation; read on the stopped side:
//     a flip with no KILL frame between RELEASED and it counts as one made in the hold-off.
//   ARMING -> MANUAL_RC: 100 ms after the arm (relay contacts settle; mode still shows 0).
//   MANUAL_RC -> AUTONOMOUS: SwC MANUAL -> AUTO this tick and cmd_fresh (CommandFreshness): an
//     edge too, so a stream that comes back later does not enter by itself.
//   AUTONOMOUS -> MANUAL_RC: SwC MANUAL, or a stick override (checked after the stop conditions).
//   ARMING, MANUAL_RC, AUTONOMOUS -> ESTOP on a stop condition (04 §5.2): E-stop sense not
//     RELEASED, SwC KILL, RC lost or not ok, Layer B not off, angle_ok false (only with a used
//     steering sensor), session lost (connected since boot, then not connected), a latched
//     steering runaway or drive watch.
//   AUTONOMOUS only -> ESTOP: cmd_fresh false (no new command for 500 ms, safety.md §2 row 1).
//     MANUAL_RC never reads the command (04 §4.4): a stale stream does not stop it.
// Defaults of the pending decisions (04 §11), as 04 §5.1 states them:
//   S1: never connected since boot -> arm allowed (safety.md §4.4 step 3 runs without a laptop);
//       connected, then lost -> a stop condition and no arm until it reconnects or the board
//       reboots.
//   A1: stopped = net drive motion <= 1 tick in 200 ms (WheelOut::stopped, 04 §7).
//   Z1: taken out (team decision 2026-12-19): no driver-zero latch blocks the arm; the crew
//       checks the power-up (EstopSense header).
// Layer B "unknown" counts as on (no arm, a stop condition): the MUX state cannot be told, and
// the gate rule treats unknown like on too (04 §8.2).
//
// The gate (04 §8.2) is the OutputArbiter's. The Supervisor reports two events for it: `arm`
// (an accepted arm raises the gate, or cancels a drop) and `drop` (SwC KILL or the RC not ok).
// Software stop conditions leave the gate as it is.
//
// ESTOP has two sub-states (04 §5.1, §5.2). Every entry into ESTOP goes through CHOOSE:
//   ESTOP-NEUTRAL at once when there is a neutral reason: E-stop sense not RELEASED, angle_ok
//     false, Layer B on or unknown, the gate LOW in the previous tick (Teensy pulses reach no
//     motor), a latched steering runaway, or no steering loop that could center
//     (Supervisor(bool, bool) can_center false: the shipped config, see below);
//   otherwise ESTOP-CENTERING: SteerControl turns the wheels to 0 deg, the drive is 0 at once
//     (OutputArbiter). It ends in ESTOP-NEUTRAL when SteerControl reports `centered` (1 deg for
//     150 ms) or `centering_stuck` (effort, but no more than 0.5 deg in 0.5 s), after 1.5 s, or
//     when a neutral reason comes up. An arm with every condition is taken during CENTERING too
//     (04 §8.2 "while waiting": the gate drop is cancelled), and it goes to ARMING.
// CHOOSE applies to every way into ESTOP: from ARMING, MANUAL_RC and AUTONOMOUS.
// What the Supervisor sees of the controllers comes from the previous tick (FromLastTick, 04 §3
// "the order of 3 and 4"): a runaway found in tick N gave u = 0 in tick N and is ESTOP-NEUTRAL in
// tick N + 1. The steering AT_LIMIT and STALL bits are shown one tick late too (display only).
//
// STAGE 5 (06 §8): the steering loop (stage 4), CommandFreshness and the drive loop.
// Fault bits (04 §5.4), computed apart from the state: FAULT_ENCODER (angle_ok false),
// FAULT_SETPOINT_STALE (no fresh command, in every state), FAULT_AT_LIMIT and FAULT_STALL (the
// steering loop, previous tick; STALL also while drive watch 1, 3 or 4 is latched),
// FAULT_RC_LOSS. AT_LIMIT, the steering stall and SETPOINT_STALE do not block the arm: after an
// arm the target starts at the angle and the limit checks hold outward effort back, and Phase 1
// drives by RC without a laptop (04 §5.4).
//
// Latch rows of 06 §4.4, owned here and cleared by a reboot only (04 §5.3); an arm, NEUTRAL and
// an E-stop cycle leave them set, and both block the arm:
//   "steering runaway" (SteerReport::runaway): a stop condition and a neutral reason;
//   "drive watches 1-4" (DriveReport::watch, the first one kept): a stop condition that still
//     centers (04 §5.2: the drive may have no power, and CENTERING then ends on centering_stuck).
//     Watch 2 has no fault bit: it shows as mode 0 until the P0 diagnostics (estop_reasons).

#pragma once

#include <stdint.h>

#include "core/control/drive_control.h"
#include "core/control/steer_control.h"
#include "core/input/angle_check.h"
#include "core/input/command_freshness.h"
#include "core/input/estop_sense.h"
#include "core/input/rc_input.h"
#include "core/input/wheel_speed.h"
#include "core/types.h"

namespace mitt::core {

// What step 3 of a tick sees of the previous tick (04 §3 "the order of 3 and 4", 06 §5.3): the
// controllers' reports and the gate written then.
struct FromLastTick {
  SteerReport steer;
  DriveReport drive;
  GateState gate = GateState::kLow;
};

struct SupOut {
  SupervisorState state = SupervisorState::kEstopNeutral;
  uint16_t faults = 0;  // FaultBits (04 §5.4)
  bool arm = false;     // an arm was accepted this tick (ESTOP -> ARMING): the gate goes HIGH
  bool drop = false;    // SwC KILL or the RC not ok: the gate drops (04 §8.2)
};

class Supervisor {
 public:
  Supervisor() = default;
  // angle_required false = the vehicle's steering sensor is not used (VehicleParams::
  // steer_sensor_used, config::kSteerSensorUsed, team decision 2026-12-19): angle_ok is then
  // neither an arm condition nor a stop condition, unlike 04 §5.1 and §5.2. FAULT_ENCODER is
  // still reported.
  // can_center = a steering loop that can center exists (DbwLogic passes SteerControl::
  // Enabled()). False: no CENTERING, every ESTOP entry is ESTOP-NEUTRAL at once (stage 3, and the
  // shipped config until the bench enables the loop).
  explicit Supervisor(bool angle_required, bool can_center = false)
      : angle_required_(angle_required), can_center_(can_center) {}

  // One tick, step 3. cmd = CommandFreshness's result of this tick; link_up = the micro-ROS
  // session is connected now. `last` = what the controllers reported and the gate written in the
  // previous tick.
  SupOut Update(const AngleOut& angle, const WheelOut& wheel, const RcOut& rc,
                const EstopOut& estop, const CommandOut& cmd, bool link_up,
                const FromLastTick& last, uint64_t now_us);

  SupervisorState state() const { return state_; }

  // True only in ESTOP-NEUTRAL: not in CENTERING, ARMING or a driving state (06 §5.1).
  bool EstopNeutral() const { return state_ == SupervisorState::kEstopNeutral; }

  // The steering runaway latch (06 §4.4): set from SteerReport::runaway, cleared by a reboot only.
  bool runaway_latched() const { return runaway_latched_; }
  // The drive watch latch (06 §4.4): the first DriveReport::watch, cleared by a reboot only.
  DriveWatch drive_latch() const { return drive_latch_; }

 private:
  bool angle_required_ = true;                              // see Supervisor(bool, bool)
  bool can_center_ = false;                                 // see Supervisor(bool, bool)
  SupervisorState state_ = SupervisorState::kEstopNeutral;  // boot = ESTOP (04 §2 step 6)
  uint64_t arming_since_us_ = 0;
  uint64_t centering_since_us_ = 0;  // CENTERING ends after kCenteringMaxMs at the latest
  bool ever_connected_ = false;      // S1
  bool runaway_latched_ = false;     // 04 §5.3: a reboot clears it, nothing else
  DriveWatch drive_latch_ = DriveWatch::kNone;  // the same
  // A KILL frame (RcOut::kill_frame) came in a tick since the E-stop became RELEASED; cleared
  // whenever it is not RELEASED. An arm edge counts only after it (see above).
  bool kill_seen_released_ = false;
};

}  // namespace mitt::core
