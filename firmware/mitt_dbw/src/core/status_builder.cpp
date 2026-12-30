// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/status_builder.h"

#include <stdint.h>

#include "core/control/steer_control.h"
#include "core/input/angle_check.h"
#include "core/input/wheel_speed.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {

DbwMode StatusBuilder::ToMode(SupervisorState state) {
  switch (state) {
    case SupervisorState::kManualRc:
      return DbwMode::kManualRc;
    case SupervisorState::kAutonomous:
      return DbwMode::kAutonomous;
    case SupervisorState::kEstopCentering:
    case SupervisorState::kEstopNeutral:
    case SupervisorState::kArming:
      return DbwMode::kEstop;
  }
  return DbwMode::kEstop;
}

StatusReport StatusBuilder::Build(SupervisorState state, uint16_t faults, const AngleOut& angle,
                                  const WheelOut& wheel, const SteerOut& steer,
                                  const TickInputs& in) const {
  StatusReport r;
  r.stamp_us = in.now_us;  // taken just before the AS5600 read: the sample time
  r.steering_angle = angle.angle_rad;
  // The loop's target while it runs; the measured angle while it is off (04 §9.4).
  r.steering_setpoint = steer.loop_on ? steer.setpoint_rad : angle.angle_rad;
  r.wheel_speed = wheel.speed_mps;
  r.drive_ticks = wheel.drive_ticks;
  r.mode = ToMode(state);
  r.faults = faults;
  return r;
}

}  // namespace mitt::core
