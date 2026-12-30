// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/dbw_logic.h"

#include <stdint.h>

#include <optional>

#include "core/calibration/steer_geometry.h"
#include "core/calibration/zero_gate.h"
#include "core/control/drive_control.h"
#include "core/control/steer_control.h"
#include "core/input/angle_check.h"
#include "core/input/command_freshness.h"
#include "core/input/estop_sense.h"
#include "core/input/rc_input.h"
#include "core/input/wheel_speed.h"
#include "core/supervisor.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {

void DbwLogic::Begin(const BootInputs& boot) {
  ApplyC0(boot.c0, /*end_check_ok=*/false);
  estop_.Begin(boot.estop_high);
}

void DbwLogic::ApplyC0(std::optional<uint16_t> c0, bool end_check_ok) {
  geometry_ = ComputeSteerGeometry(vehicle_, c0);
  angle_.Reset(geometry_, end_check_ok);
}

ZeroDecision DbwLogic::CheckZeroRequest() const {
  return zero_gate_.Decide(estop_.phase(), sup_.EstopNeutral(), arbiter_.gate() == GateState::kLow,
                           angle_.reference_latched());
}

TickOutputs DbwLogic::Update(const TickInputs& in) {
  // (2) input judgement (04 §1)
  const AngleOut angle = angle_.Update(in.angle, in.now_us, in.dt_us);
  const WheelOut wheel = wheel_.Update(in.wheel_ticks, in.now_us);
  const RcOut rc = rc_.Update(in.ibus, in.now_us);
  const EstopOut estop = estop_.Update(in.estop_high, in.now_us);
  const CommandOut cmd = cmd_.Update(in.command, in.now_us);
  // 06 §5.3 lists this call without AngleCheck's value fault; the end check needs it (zero_gate.h).
  zero_gate_.Update(in.angle, estop.phase, angle.value_fault, in.now_us);

  // (3) the Supervisor sees the previous tick's controller reports and gate, never this tick's
  const SupOut sup =
      sup_.Update(angle, wheel, rc, estop, cmd, in.link_up, from_last_tick_, in.now_us);

  // (4) control, in the state the Supervisor decided this tick
  const SteerOut st = steer_.Update(sup.state, angle, rc, cmd, geometry_, in.dt_us, in.now_us);
  const DriveOut dr = drive_.Update(sup.state, wheel, rc, cmd, in.dt_us, in.now_us);

  // (5) the E-stop phase goes to the arbiter directly (04 §8)
  TickOutputs out;
  out.actuator = arbiter_.Update(sup, estop.phase, rc.layer_b, st.effort, dr.effort, in.now_us);
  out.status = status_.Build(sup.state, sup.faults, angle, wheel, st, in);
  from_last_tick_.steer = st.report;  // read in the next tick's (3)
  from_last_tick_.drive = dr.report;
  from_last_tick_.gate = out.actuator.gate;
  last_steer_ = st;
  last_drive_ = dr;
  last_cmd_ = cmd;
  return out;
}

}  // namespace mitt::core
