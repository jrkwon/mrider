// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// DbwLogic (04 §3 steps 2-5): runs the decision blocks in a fixed order and owns all of them
// (06 §4.1, §5.3). No pins, no micro-ROS: the PC tests call Update() directly.
//
// Order of one tick (06 §5.3):
//   2. input judgement: AngleCheck, WheelSpeed, RcInput, EstopSense, CommandFreshness, then
//      ZeroGate (stability window and ends)
//   3. Supervisor, with what it sees of the previous tick (FromLastTick: the controllers'
//      reports and the gate)
//   4. controllers: SteerControl, DriveControl
//   5. OutputArbiter -- it takes the E-stop phase of this tick directly, not through the state
//      machine, so a LOW sense gives neutral pulses and gate LOW in the same tick (04 §8) --
//      then StatusBuilder.
//
// STAGE 5 (06 §8 "drive and autonomous"): every block of 06 §4.1 but the parameters. So:
//   - step 4 runs SteerControl and DriveControl with the gains given to the constructor
//     (core::DefaultGains() in the firmware). The shipped config disables both
//     (config::kSteerSensorUsed false, and the ceilings 0 give effort_max 0): effort 0, no
//     CENTERING, as at stage 3. The arbiter clamps to the ceilings again;
//   - AUTONOMOUS is reached with SwC MANUAL -> AUTO and a fresh /mitt/dbw/command (04 §5.1);
//     without the loops it steers and drives nothing: there is no interlock beyond 04, so
//     AUTONOMOUS does not wait for the loops to be enabled;
//   - the status setpoint is the loop's target while it runs, else the measured angle (04 §9.4);
//     FAULT_SETPOINT_STALE is set whenever no fresh command is there, in every state (04 §5.4).

#pragma once

#include <stdint.h>

#include <optional>

#include "core/calibration/steer_geometry.h"
#include "core/calibration/zero_gate.h"
#include "core/control/drive_control.h"
#include "core/control/gains.h"
#include "core/control/steer_control.h"
#include "core/input/angle_check.h"
#include "core/input/command_freshness.h"
#include "core/input/estop_sense.h"
#include "core/input/rc_input.h"
#include "core/input/wheel_speed.h"
#include "core/output_arbiter.h"
#include "core/status_builder.h"
#include "core/supervisor.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {

class DbwLogic {
 public:
  // Stores the vehicle constants and the gains only (06 §1 rule 7); Begin() computes from them.
  // The gains are used as given: DefaultGains() and the OutputArbiter apply the ceilings. The
  // Supervisor centers only when the steering loop can run (SteerControl::Enabled()).
  explicit DbwLogic(const VehicleParams& vehicle, const Gains& gains = DefaultGains())
      : vehicle_(vehicle),
        gains_(gains),
        wheel_(vehicle.meters_per_tick, vehicle.drive_ticks_sign),
        zero_gate_(vehicle),
        sup_(vehicle.steer_sensor_used,
             SteerControl::Enabled(gains.steer, vehicle.steer_sensor_used)),
        steer_(gains.steer, vehicle.steer_sensor_used),
        drive_(gains.drive) {}

  // Boot steps 5-6 (04 §2): the stored c0 -> geometry (no c0 = "not calibrated", angle_ok
  // false), and the E-stop sense as read at boot (HIGH = hold-off). The Supervisor starts
  // in ESTOP-NEUTRAL with the gate LOW.
  void Begin(const BootInputs& boot);

  // Steps 2-5 (input judgement, Supervisor, control, output decision).
  TickOutputs Update(const TickInputs& in);

  // Step 1 asks before reading the AS5600: false while reads rest after a stuck bus (04 §4.1).
  bool AngleReadAllowed(uint64_t now_us) const { return angle_.ReadAllowed(now_us); }

  // True only in ESTOP-NEUTRAL: the one test for session creation, gain writes and the zero
  // service (06 §5.1).
  bool EstopNeutral() const { return sup_.EstopNeutral(); }

  // The zero service's checks (04 §9.2), between ticks: E-stop PRESSED, ESTOP-NEUTRAL, gate LOW,
  // a reading stable for 0.5 s within 0.2 deg, and the end check when the reference latch is set.
  ZeroDecision CheckZeroRequest() const;

  // The one function that applies a c0 (04 §4.1): at boot and after the zero service saved one.
  // Recomputes the geometry, sets angle_ok false and restarts the 200 ms; end_check_ok = true
  // (a zero that passed the end check) also clears the reference latch.
  void ApplyC0(std::optional<uint16_t> c0, bool end_check_ok);

  // After an EEPROM write (04 §9.2): the RC is judged again only from a new i-BUS frame.
  void RequireFreshRcFrame() { rc_.RequireFreshFrame(); }

  const SteerGeometry& geometry() const { return geometry_; }
  const AngleCheck& angle_check() const { return angle_; }
  const RcInput& rc_input() const { return rc_; }
  const EstopSense& estop_sense() const { return estop_; }
  SupervisorState state() const { return sup_.state(); }
  GateState gate() const { return arbiter_.gate(); }
  const Gains& gains() const { return gains_; }
  bool steer_loop_enabled() const { return steer_.enabled(); }
  bool drive_loop_enabled() const { return drive_.enabled(); }
  bool runaway_latched() const { return sup_.runaway_latched(); }
  DriveWatch drive_latch() const { return sup_.drive_latch(); }
  // What SteerControl and DriveControl gave in the last Update(), before the OutputArbiter's
  // ceiling (the PC tests drive simulated motors with it; diagnostics later).
  const SteerOut& last_steer() const { return last_steer_; }
  const DriveOut& last_drive() const { return last_drive_; }
  const CommandOut& last_command() const { return last_cmd_; }
  // Read only: the loops' state (integral, rate filter) for the PC tests.
  const SteerControl& steer_control() const { return steer_; }
  const DriveControl& drive_control() const { return drive_; }

 private:
  const VehicleParams vehicle_;
  const Gains gains_;
  SteerGeometry geometry_;
  AngleCheck angle_;
  WheelSpeed wheel_;
  RcInput rc_;
  EstopSense estop_;
  CommandFreshness cmd_;
  ZeroGate zero_gate_;
  Supervisor sup_;
  SteerControl steer_;
  DriveControl drive_;
  OutputArbiter arbiter_;
  StatusBuilder status_;
  FromLastTick from_last_tick_;
  SteerOut last_steer_;
  DriveOut last_drive_;
  CommandOut last_cmd_;
};

}  // namespace mitt::core
