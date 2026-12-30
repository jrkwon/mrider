// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/supervisor.h"

#include <stdint.h>

#include "config/mitt_config.h"
#include "core/control/drive_control.h"
#include "core/control/steer_control.h"
#include "core/input/angle_check.h"
#include "core/input/command_freshness.h"
#include "core/input/estop_sense.h"
#include "core/input/rc_input.h"
#include "core/input/wheel_speed.h"
#include "core/types.h"

namespace mitt::core {
namespace {

constexpr uint64_t kArmingUs = uint64_t{config::kArmingMs} * 1000u;
constexpr uint64_t kCenteringMaxUs = uint64_t{config::kCenteringMaxMs} * 1000u;

// Drive watches that show as FAULT_STALL while latched (04 §5.4); watch 2 (kSign) has no bit.
bool StallBit(DriveWatch w) {
  return w == DriveWatch::kNoResponse || w == DriveWatch::kEncoder || w == DriveWatch::kRunDrop;
}

}  // namespace

SupOut Supervisor::Update(const AngleOut& angle, const WheelOut& wheel, const RcOut& rc,
                          const EstopOut& estop, const CommandOut& cmd, bool link_up,
                          const FromLastTick& last, uint64_t now_us) {
  // Latches first (04 §5.3): what the controllers reported in the previous tick. A reboot clears.
  if (last.steer.runaway) runaway_latched_ = true;
  if (last.drive.watch != DriveWatch::kNone && drive_latch_ == DriveWatch::kNone) {
    drive_latch_ = last.drive.watch;  // the first one: what bag and diagnostics should show
  }
  const bool latched = runaway_latched_ || drive_latch_ != DriveWatch::kNone;

  if (link_up) ever_connected_ = true;
  const bool session_lost = ever_connected_ && !link_up;  // S1
  const bool released = estop.phase == EstopPhase::kReleased;
  const bool layer_b_off = rc.layer_b == LayerB::kOff;  // unknown counts as on
  // A KILL frame seen before RELEASED does not count (see kill_seen_released_).
  if (!released) kill_seen_released_ = false;
  // Without a used steering sensor angle_ok neither arms nor stops (Supervisor(bool, bool)).
  const bool angle_ok = angle.ok || !angle_required_;

  // 04 §5.2 stop conditions (the command's row is AUTONOMOUS's only, below).
  const bool stop = !released || rc.swc == SwcPos::kKill || !rc.ok || !layer_b_off || !angle_ok ||
                    session_lost || latched;
  // 04 §5.2 neutral reasons: straight to ESTOP-NEUTRAL, no CENTERING. The angle counts here even
  // when it does not stop or arm: the loop never centers on an angle it cannot trust.
  const bool neutral = !released || !angle.ok || !layer_b_off || last.gate == GateState::kLow ||
                       runaway_latched_ || !can_center_;
  // 04 §5.1 arm: an edge of this tick and every condition now; nothing is queued.
  // Not a condition (open, for the team to decide): theta inside the runaway lines. A wheel left
  // at a stop (an end-checked zero, Layer B driving, a lock measurement) still arms; if the loop
  // then does not bring it 0.5 deg inside within 300 ms, runaway check 2 latches: reboot only, and
  // no status bit shows it (04 §5.2 "-"; the P0 diagnostics are deferred), so the bench sees
  // mode 0, faults 0 and every arm refused. Check 2 stays as it is: from a stop it is the only
  // check that catches reversed wiring. Until the team decides: turn the wheels by hand toward
  // the centre before an arm.
  const bool arm = rc.arm_edge && kill_seen_released_ && rc.sticks_centered && rc.ok && angle_ok &&
                   released && layer_b_off && wheel.stopped && !session_lost && !latched;

  // CHOOSE (04 §5.1): every way into ESTOP.
  const auto enter_estop = [&]() {
    if (neutral) {
      state_ = SupervisorState::kEstopNeutral;
    } else {
      state_ = SupervisorState::kEstopCentering;
      centering_since_us_ = now_us;
    }
  };

  SupOut out;
  switch (state_) {
    case SupervisorState::kEstopCentering:
      if (arm) {  // taken while centering too (04 §8.2): the gate drop is cancelled
        state_ = SupervisorState::kArming;
        arming_since_us_ = now_us;
        out.arm = true;
      } else if (neutral || last.steer.centered || last.steer.centering_stuck ||
                 now_us - centering_since_us_ >= kCenteringMaxUs) {
        state_ = SupervisorState::kEstopNeutral;
      }
      break;
    case SupervisorState::kEstopNeutral:
      if (arm) {
        state_ = SupervisorState::kArming;
        arming_since_us_ = now_us;
        out.arm = true;
      }
      break;
    case SupervisorState::kArming:
      if (stop) {
        enter_estop();
      } else if (now_us - arming_since_us_ >= kArmingUs) {
        state_ = SupervisorState::kManualRc;
      }
      break;
    case SupervisorState::kManualRc:
      if (stop) {
        enter_estop();
      } else if (rc.auto_edge && cmd.fresh) {
        state_ = SupervisorState::kAutonomous;
      }
      break;
    case SupervisorState::kAutonomous:
      if (stop || !cmd.fresh) {
        enter_estop();
      } else if (rc.swc == SwcPos::kManual || rc.stick_override) {
        state_ = SupervisorState::kManualRc;
      }
      break;
  }

  // After the arm check, so it counts from the next tick (an arm edge has kill_frame false anyway).
  if (released && rc.kill_frame) kill_seen_released_ = true;

  out.state = state_;
  // 04 §5.4, computed apart from the state so ESTOP shows what is wrong now. The steering bits
  // come from the previous tick's loop (display only); a latched drive watch keeps STALL on.
  const bool stall = last.steer.stall || StallBit(drive_latch_);
  out.faults =
      static_cast<uint16_t>((angle.ok ? 0u : static_cast<unsigned>(kFaultEncoder)) |
                            (cmd.stale ? static_cast<unsigned>(kFaultSetpointStale) : 0u) |
                            (last.steer.at_limit ? static_cast<unsigned>(kFaultAtLimit) : 0u) |
                            (stall ? static_cast<unsigned>(kFaultStall) : 0u) |
                            (rc.lost ? static_cast<unsigned>(kFaultRcLoss) : 0u));
  out.drop = rc.swc == SwcPos::kKill || !rc.ok;
  return out;
}

}  // namespace mitt::core
