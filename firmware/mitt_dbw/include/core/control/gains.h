// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Controller gains (04 §6, §7, §9.3; 06 §4.3). The compile-time defaults come from
// config/mitt_config.h through DefaultGains(); DbwLogic stores the Gains it was built with and
// uses them as they are.
//
// effort_max: the loop's |effort| cap. DefaultGains() takes min([TUNE] default, [MEASURE]
// ceiling), so a ceiling of 0 (not measured) gives effort_max 0, and SteerControl::Enabled() and
// DriveControl::Enabled() are then false: that loop never runs. OutputArbiter clamps to the
// ceiling again as the last gate (04 §8.1), whatever gains reached the loop.
//
// STAGE 5 (06 §8): the steering (stage 4) and drive gains. Writes at run time (the parameter
// server: GainId, GainWriteResult, ESTOP-NEUTRAL only, per-gain write limits [POLICY], 04 §6,
// §7, §9.3) are deferred: the gains are these constants until then.

#pragma once

#include "config/mitt_config.h"

namespace mitt::core {

// Position loop gains (04 §6). Units: kp effort per rad, ki effort per rad*s, kd effort per rad/s
// of the MEASURED rate; effort_max a fraction of the full pulse swing (1.0 = 500 us).
// u_static: friction feed-forward, sign(e) x u_static added outside the deadband (effort; 0 = off,
// below effort_max). The team's addition to 04 §6, like the drive loop's u_static (04 §7).
struct SteerGains {
  float kp = 0.0f;
  float ki = 0.0f;
  float kd = 0.0f;
  float effort_max = 0.0f;
  float u_static = 0.0f;
};

// Speed loop gains (04 §7): u = kff v_ref + sign(v_ref) u_static + kp_v e + ki_v int e dt.
// Units: kff effort per m/s, u_static effort, kp_v effort per m/s of error, ki_v effort per m;
// effort_max (drive_effort_max) a fraction of the full pulse swing.
struct DriveGains {
  float kff = 0.0f;
  float u_static = 0.0f;
  float kp_v = 0.0f;
  float ki_v = 0.0f;
  float effort_max = 0.0f;
};

struct Gains {
  SteerGains steer;
  DriveGains drive;
};

// The compile-time defaults (04 §6, §7, §9.3), each effort_max capped by its [MEASURE] ceiling.
constexpr Gains DefaultGains() {
  Gains g;
  g.steer.kp = config::kSteerKpDefault;
  g.steer.ki = config::kSteerKiDefault;
  g.steer.kd = config::kSteerKdDefault;
  g.steer.u_static = config::kSteerUStaticDefault;
  g.steer.effort_max = config::kSteerEffortMaxDefault < config::kSteerEffortCeiling
                           ? config::kSteerEffortMaxDefault
                           : config::kSteerEffortCeiling;
  g.drive.kff = config::kDriveKffDefault;
  g.drive.u_static = config::kDriveUStaticDefault;
  g.drive.kp_v = config::kDriveKpDefault;
  g.drive.ki_v = config::kDriveKiDefault;
  g.drive.effort_max = config::kDriveEffortMaxDefault < config::kDriveEffortCeiling
                           ? config::kDriveEffortMaxDefault
                           : config::kDriveEffortCeiling;
  return g;
}

}  // namespace mitt::core
