// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// A DbwLogic driven tick by tick as app::Firmware drives it (06 §5.2), for the PC tests: the
// pins, the i-BUS stream and the session are plain fields the test sets between ticks.
//   - Ticks every 4.8 ms. The transmitter sends a frame every 7.7 ms while tx_on; each tick
//     hands over the frames sent since the previous tick.
//   - estop_high is pin 20 (HIGH = released), link_up the session, angle the AS5600 sample
//     (read only when DbwLogic::AngleReadAllowed(), as the app does), wheel_ticks the drive
//     encoder count.
//   - The gains default to NoLoopGains(): no loops, so the stop and arm path behaves as at
//     stage 3 whatever the config ceilings are. A test that wants a loop passes its gains and,
//     usually, a SteerMotor or a DriveWheel: the angle sample or the encoder count then comes from
//     it, and after each tick it gets an effort whenever the gate is not LOW and its pin (2 or 3)
//     is not the neutral constant, as the MDDS30 would (SteerEffortOnPin, DriveEffortOnPin):
//       - the ceiling > 0 (the bench raised it): the pulse actually written on the pin,
//         (us - 1500) / 500, so the scenarios run through the whole pin path (EffortPulse: the
//         ceiling, 1000-2000 us; there is no sign constant);
//       - the ceiling 0 (shipped): every computed pulse is 1500 us, so the model gets the loop's
//         effort before the ceiling (DbwLogic::last_steer(), last_drive()) and the loop can be
//         tested.
//   - cmd_on: the laptop's /mitt/dbw/command stream, one new command (seq + 1) every
//     cmd_period_us with cmd_steering_angle and cmd_speed; off = the mailbox keeps its last value
//     (TickInputs::command, as DbwNode::PeekCommand()).
// Header only, like the rest of test/host/sim/.

#pragma once

#include <stdint.h>

#include <optional>

#include "config/mitt_config.h"
#include "core/calibration/steer_geometry.h"
#include "core/control/gains.h"
#include "core/dbw_logic.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "sim/drive_wheel.h"
#include "sim/gains_fixture.h"
#include "sim/ibus_frames.h"
#include "sim/steer_motor.h"
#include "sim/vehicle_fixture.h"

namespace mitt::test {

struct LogicRig {
  explicit LogicRig(const core::VehicleParams& v = Vehicle2Like(),
                    const core::Gains& g = NoLoopGains())
      : vehicle(v), logic(v, g) {}

  // Boot steps 5-6 (04 §2): the stored c0 and pin 20 as read at boot.
  void Boot(std::optional<uint16_t> c0 = kC0, bool pin20_high = false) {
    estop_high = pin20_high;
    if (c0) zero = *c0;
    logic.Begin(core::BootInputs{c0, pin20_high});
  }

  // A steering motor whose stops are the vehicle's ends at `zero` (call after Boot()).
  SteerMotor& AttachSteerMotor() {
    const core::SteerGeometry g = core::ComputeSteerGeometry(vehicle, zero);
    motor.left_end_deg = g.theta_left_deg;
    motor.right_end_deg = g.theta_right_deg;
    steer_motor = &motor;
    return motor;
  }

  // A drive wheel whose encoder gives wheel_ticks and which takes the drive loop's effort.
  DriveWheel& AttachDriveWheel() {
    wheel.meters_per_tick = vehicle.meters_per_tick;
    drive_wheel = &wheel;
    return wheel;
  }

  // One tick, dt_us after the previous one.
  const core::TickOutputs& Tick(uint32_t dt_us = config::kTickUs) {
    now_us += dt_us;
    bytes.Clear();
    while (next_frame_us <= now_us) {
      if (tx_on) bytes.Add(MakeIbusFrame(sticks));
      next_frame_us += kIbusFramePeriodUs;
    }
    while (cmd_on && next_cmd_us <= now_us) {  // the callback's copy: seq + 1, never 0
      if (++command.seq == 0) command.seq = 1;
      command.steering_angle = cmd_steering_angle;
      command.speed = cmd_speed;
      next_cmd_us += cmd_period_us;
      last_cmd_us = now_us;
    }
    if (!cmd_on) next_cmd_us = now_us;  // a stream that starts again sends at once
    if (steer_motor != nullptr) angle = Good(RawForDeg(vehicle, zero, steer_motor->deg));
    if (drive_wheel != nullptr) wheel_ticks = drive_wheel->Count();
    core::TickInputs in;
    in.now_us = now_us;
    in.dt_us = dt_us < config::kDtMinUs ? config::kDtMinUs
                                        : (dt_us > config::kDtMaxUs ? config::kDtMaxUs : dt_us);
    in.angle = logic.AngleReadAllowed(now_us) ? angle : core::AngleSample::Skipped();
    in.wheel_ticks = wheel_ticks;
    in.estop_high = estop_high;
    in.ibus = bytes.Span();
    in.link_up = link_up;
    in.command = command;
    out = logic.Update(in);
    const bool gate_high = out.actuator.gate != core::GateState::kLow;
    if (steer_motor != nullptr) {
      const bool reaches_motor = gate_high && !out.actuator.steer.neutral;
      steer_motor->Step(reaches_motor ? SteerEffortOnPin() : 0.0f,
                        static_cast<float>(dt_us) * 1e-6f);
    }
    if (drive_wheel != nullptr) {
      const bool reaches_motor = gate_high && !out.actuator.drive.neutral;
      drive_wheel->Step(reaches_motor ? DriveEffortOnPin() : 0.0f,
                        static_cast<float>(dt_us) * 1e-6f);
    }
    return out;
  }

  // The effort the MDDS30 gets from a computed pulse on pin 2 (see the header comment).
  float SteerEffortOnPin() const {
    if (config::kSteerEffortCeiling > 0.0f) {
      return (out.actuator.steer.us - config::kPulseNeutralUs) / config::kPulseUsPerEffort;
    }
    return logic.last_steer().effort;
  }
  // The same for pin 3.
  float DriveEffortOnPin() const {
    if (config::kDriveEffortCeiling > 0.0f) {
      return (out.actuator.drive.us - config::kPulseNeutralUs) / config::kPulseUsPerEffort;
    }
    return logic.last_drive().effort;
  }

  // Ticks for at least `ms`; the last output.
  const core::TickOutputs& Run(uint32_t ms) {
    const uint64_t end = now_us + uint64_t{ms} * 1000u;
    while (now_us < end) Tick();
    return out;
  }

  // Ticks until `done(*this)` holds, at most `max_ms`; true if it did.
  template <typename Pred>
  bool RunUntil(Pred done, uint32_t max_ms) {
    const uint64_t end = now_us + uint64_t{max_ms} * 1000u;
    while (now_us < end) {
      Tick();
      if (done(*this)) return true;
    }
    return false;
  }

  core::SupervisorState state() const { return logic.state(); }
  core::GateState gate() const { return out.actuator.gate; }
  bool pulses_neutral() const { return out.actuator.steer.neutral && out.actuator.drive.neutral; }

  core::VehicleParams vehicle;
  core::DbwLogic logic;
  uint64_t now_us = 0;
  uint64_t next_frame_us = 0;
  bool tx_on = true;
  RcSticks sticks;  // KILL, sticks centered, Layer A
  bool estop_high = false;
  bool link_up = false;
  core::AngleSample angle = Good(kC0);
  uint16_t zero = kC0;                // the c0 the motor's angle is read with (Boot)
  SteerMotor motor;                   // used once AttachSteerMotor() points steer_motor at it
  SteerMotor* steer_motor = nullptr;  // drives `angle` and takes the loop's effort
  DriveWheel wheel;                   // used once AttachDriveWheel() points drive_wheel at it
  DriveWheel* drive_wheel = nullptr;  // drives `wheel_ticks` and takes the drive loop's effort
  int32_t wheel_ticks = 0;
  // The laptop (see the header).
  core::CommandSample command;  // the mailbox as the tick reads it
  bool cmd_on = false;
  float cmd_steering_angle = 0.0f;  // rad
  float cmd_speed = 0.0f;           // m/s
  uint32_t cmd_period_us = 20000;   // 50 Hz
  uint64_t next_cmd_us = 0;
  uint64_t last_cmd_us = 0;  // the tick that saw the newest command
  IbusBytes bytes;
  core::TickOutputs out;
};

// From boot (c0 stored, E-stop pressed) to MANUAL_RC along the normal path: angle_ok, release
// (20 ms + 1 s hold-off), SwC still at KILL for a moment, then KILL -> MANUAL. True if MANUAL_RC
// was reached.
inline bool BootAndArm(LogicRig& rig) {
  rig.Boot(kC0, /*pin20_high=*/false);
  rig.sticks.swc_us = kSwcKillUs;
  rig.Run(300);  // angle_ok after 200 ms; KILL confirmed
  rig.estop_high = true;
  const bool released = rig.RunUntil(
      [](const LogicRig& r) {
        return r.logic.estop_sense().phase() == core::EstopPhase::kReleased;
      },
      2000);
  // A driver flips after the hold-off. The Supervisor counts an arm edge only after a KILL frame
  // in a tick since RELEASED (04 §5.1): a flip within a frame of RELEASED may have come in the
  // hold-off, so it is dropped. 50 ms at KILL gives several frames, whatever their phase.
  rig.Run(50);
  rig.sticks.swc_us = kSwcManualUs;
  const bool manual = rig.RunUntil(
      [](const LogicRig& r) { return r.state() == core::SupervisorState::kManualRc; }, 500);
  return released && manual;
}

}  // namespace mitt::test
