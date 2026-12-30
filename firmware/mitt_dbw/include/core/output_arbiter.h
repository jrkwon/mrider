// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// OutputArbiter (04 §8): the last gate before the pins. Whatever the blocks above decided, the
// neutral rule and the effort ceilings are applied here again (04 §8.1).
//
// Pulses (04 §8.1):
//   E-stop sense not RELEASED, ESTOP-NEUTRAL, ARMING, or Layer B (on or unknown)
//       -> both lines the neutral constant (Pulse::neutral: PwmOut writes its duty constant).
//   ESTOP-CENTERING -> pin 2 = 1500 + steer_effort x 500 us, pin 3 the neutral constant.
//   otherwise       -> pin 2 = 1500 + steer_effort x 500 us, pin 3 = 1500 + drive_effort x 500 us.
//   A computed pulse: |effort| <= its ceiling (config::kSteerEffortCeiling, kDriveEffortCeiling),
//   then 1000-2000 us. An effort that is not a finite number gives the neutral constant.
//
// Relay gate, pin 21 (04 §8.2, G2 default):
//   LOW at boot. HIGH only by an accepted arm (ESTOP -> ARMING).
//   E-stop sense not RELEASED -> LOW in this tick (the app writes pin 21 before the pulses).
//     04 names "sense LOW"; the gate can only be HIGH after an arm in RELEASED, and every way
//     out of RELEASED goes through LOW, so "not RELEASED" is the same rule, read on the safe side.
//   HIGH and the Supervisor's drop (SwC KILL, RC not ok) -> DROP: still DBW, centering first.
//   DROP -> LOW when Layer B is on or unknown (this tick: Teensy pulses do not reach the MDDS30),
//     or when both lines have been the neutral constant for config::kGateDropAfterNeutralUs
//     (two PWM periods, 40 ms at 50 Hz), counted from the write: the app writes the pins after
//     Update() (04 §3 step 6), and a tick can be long (a stuck AS5600 read, up to ~66 ms,
//     04 §3.2), so the count starts at the next tick's now_us, the first time stamp taken after
//     the neutral was written. Normally that is one tick later than the deciding tick. If they
//     already were for that long (ESTOP-NEUTRAL before the drop), LOW in the same tick.
//   An accepted arm while dropping cancels the drop: HIGH again (ARMING still follows).
//   Software stop conditions (Layer B, angle fault, session lost) leave the gate as it is.
// A computed pulse of exactly 1500 us is not the neutral constant and does not count toward the
// 40 ms: only the constant is what the driver learned.
//
// DbwLogic passes SteerOut::effort and DriveOut::effort; in CENTERING the steering is computed
// and the drive is the neutral constant (DriveControl gives 0 there too). With the shipped
// ceilings (0) a computed pulse is exactly 1500 us: the ceilings are [MEASURE] values that the
// bench raises (config/mitt_config.h §6, §7).

#pragma once

#include <stdint.h>

#include "core/supervisor.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {

// One computed pulse line: |effort| <= ceiling, then 1500 + effort x 500 us within 1000-2000 us.
// A non-finite effort gives the neutral constant.
Pulse EffortPulse(float effort, float ceiling);

class OutputArbiter {
 public:
  ActuatorOut Update(const SupOut& sup, EstopPhase estop, LayerB layer_b, float steer_effort,
                     float drive_effort, uint64_t now_us);

  GateState gate() const { return gate_; }  // as decided in the last Update()

 private:
  GateState gate_ = GateState::kLow;  // boot: LOW (04 §2 step 2)
  bool neutral_decided_ = false;      // the last Update() gave both lines the neutral constant
  bool neutral_run_ = false;          // both lines the neutral constant since neutral_since_us_
  uint64_t neutral_since_us_ = 0;     // now_us of the tick after the first neutral write
};

}  // namespace mitt::core
