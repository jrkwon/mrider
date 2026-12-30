// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// StatusBuilder (04 §9.4): the DbwStatus fields of one tick, as a StatusReport.
//   stamp              this tick's AS5600 sample time (boot time); uros::DbwNode adds the session
//                      offset (06 §5.1)
//   steering_angle     AngleCheck (04 §9.4)
//   steering_setpoint  the loop's target; equal to steering_angle while the loop is off
//   wheel_speed, drive_ticks  WheelSpeed
//   mode               from SupervisorState, converted here and nowhere else; ARMING shows as 0
//   faults             the Supervisor's bits (04 §5.4)
//
// STAGE 5 (06 §8): DbwLogic passes the Supervisor's state and fault bits (FAULT_ENCODER,
// FAULT_SETPOINT_STALE, FAULT_AT_LIMIT, FAULT_STALL, FAULT_RC_LOSS; OVER_CURRENT is never set,
// 04 §5.4) and SteerControl's result: the setpoint is the loop's target where the loop runs,
// the measured angle elsewhere (NEUTRAL, ARMING, the loop disabled). Compared with Stage 0: the
// setpoint is the measured angle while the loop is off (Stage 0 sent 0); the stamp is the session
// time of the sample, and nothing is published before a session's first sync (Stage 0 sent boot
// time until synced).
// 06 §5.3 sketches Build() with every block's result; it takes only what the fields need.

#pragma once

#include <stdint.h>

#include "core/control/steer_control.h"
#include "core/input/angle_check.h"
#include "core/input/wheel_speed.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {

class StatusBuilder {
 public:
  StatusReport Build(SupervisorState state, uint16_t faults, const AngleOut& angle,
                     const WheelOut& wheel, const SteerOut& steer, const TickInputs& in) const;

  // DbwStatus.mode of a Supervisor state (04 §9.4): ESTOP includes CENTERING and ARMING.
  static DbwMode ToMode(SupervisorState state);
};

}  // namespace mitt::core
