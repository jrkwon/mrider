// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/output_arbiter.h"

#include <math.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/supervisor.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {

Pulse EffortPulse(float effort, float ceiling) {
  Pulse p;  // the neutral constant
  if (!isfinite(effort) || !isfinite(ceiling)) return p;
  const float limit = fabsf(ceiling);
  const float u = effort > limit ? limit : (effort < -limit ? -limit : effort);
  float us = config::kPulseNeutralUs + u * config::kPulseUsPerEffort;
  if (us < config::kPulseMinUs) us = config::kPulseMinUs;
  if (us > config::kPulseMaxUs) us = config::kPulseMaxUs;
  p.neutral = false;
  p.us = us;
  return p;
}

ActuatorOut OutputArbiter::Update(const SupOut& sup, EstopPhase estop, LayerB layer_b,
                                  float steer_effort, float drive_effort, uint64_t now_us) {
  const bool released = estop == EstopPhase::kReleased;

  // Pulses (04 §8.1).
  ActuatorOut out;  // both lines the neutral constant
  const bool neutral = !released || sup.state == SupervisorState::kEstopNeutral ||
                       sup.state == SupervisorState::kArming || layer_b != LayerB::kOff;
  if (!neutral) {
    out.steer = EffortPulse(steer_effort, config::kSteerEffortCeiling);
    if (sup.state != SupervisorState::kEstopCentering) {
      out.drive = EffortPulse(drive_effort, config::kDriveEffortCeiling);
    }
  }

  // How long both lines have been the neutral constant on the pins (04 §8.2: two PWM periods
  // after writing it). The pins of a tick are written after Update(), so the count starts at the
  // next tick's now_us, the first time stamp taken after that write.
  const bool both_neutral = out.steer.neutral && out.drive.neutral;
  if (!both_neutral) {
    neutral_run_ = false;
  } else if (!neutral_run_ && neutral_decided_) {
    neutral_run_ = true;
    neutral_since_us_ = now_us;
  }
  neutral_decided_ = both_neutral;
  const bool neutral_long_enough =
      neutral_run_ && now_us - neutral_since_us_ >= config::kGateDropAfterNeutralUs;

  // Gate (04 §8.2).
  if (!released) {
    gate_ = GateState::kLow;
  } else if (sup.arm) {
    gate_ = GateState::kHigh;  // from LOW, or a drop cancelled
  } else {
    if (gate_ == GateState::kHigh && sup.drop) gate_ = GateState::kDrop;
    if (gate_ == GateState::kDrop && (layer_b != LayerB::kOff || neutral_long_enough)) {
      gate_ = GateState::kLow;
    }
  }
  out.gate = gate_;
  return out;
}

}  // namespace mitt::core
