// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Gains for the PC tests: test inputs, independent of the config ceilings, so the loops run with
// them as given before and after the bench raises kSteerEffortCeiling or kDriveEffortCeiling
// (06 §8 stages 4, 5). Once one is raised, the OutputArbiter still clamps pin 2 or 3 to it, and
// sim/logic_rig.h moves its motor by that pulse. Header only, like the rest of test/host/sim/.

#pragma once

#include "core/control/gains.h"

namespace mitt::test {

// Every gain 0: both loops are disabled (SteerControl::Enabled, DriveControl::Enabled false), so
// the Supervisor never centers. The stage 3 behaviour, for the tests of the stop and arm path.
inline core::Gains NoLoopGains() { return core::Gains{}; }

// The gains of the closedloop PC test (test_steer_loop_core.cpp, 02d6dad): P + D on the simulated
// motor, a 10 deg step within 400 ms.
inline core::Gains SteerLoopGains() {
  core::Gains g;
  g.steer.kp = 3.0f;
  g.steer.ki = 0.0f;
  g.steer.kd = 0.05f;
  g.steer.effort_max = 0.35f;
  return g;
}

// The bench start gains of 04 §6: kp 1.0/rad, effort_max 0.30, P only.
inline core::Gains BenchSteerGains() {
  core::Gains g;
  g.steer.kp = 1.0f;
  g.steer.effort_max = 0.30f;
  return g;
}

// The drive loop alone (no steering loop, so no CENTERING): the config §7 defaults as test
// values, matched to sim/drive_wheel.h (2 m/s at full effort, static friction 0.08).
inline core::Gains DriveLoopGains() {
  core::Gains g;
  g.drive.kff = 0.5f;
  g.drive.u_static = 0.10f;
  g.drive.kp_v = 0.2f;
  g.drive.ki_v = 0.2f;
  g.drive.effort_max = 0.30f;
  return g;
}

// Both loops: the steering of SteerLoopGains() and the drive of DriveLoopGains().
inline core::Gains LoopGains() {
  core::Gains g = SteerLoopGains();
  g.drive = DriveLoopGains().drive;
  return g;
}

}  // namespace mitt::test
