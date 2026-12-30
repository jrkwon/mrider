// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// DriveControl (04 §7): the speed PI with feed-forward, the direction interlocks and the four drive
// watches. The numbers are config/mitt_config.h §7, the gains core/control/gains.h.
//
// The loop runs in MANUAL_RC and AUTONOMOUS only, and only when Enabled(): finite gains >= 0 and
// 0 < effort_max <= 1 (the shipped ceiling 0 gives false). In every ESTOP sub-state and in ARMING
// the effort is exactly 0 at once, no deceleration ramp, and every control state is cleared
// (ResetControlState: integral, ramp, first-move cap, watch timers and counts; 04 §5.2, §7).
//
// One tick, in the order of 04 §7 (v in m/s, + = forward; ticks are WheelSpeed's, sign applied):
//   1. target: MANUAL_RC CH2 x v_max_rc; AUTONOMOUS the command, 0 when |command| is below
//      config::kDriveCmdDeadbandMps (team default, not in 04: else u_static creeps the car);
//      capped to -v_max_rev..v_max_fwd.
//   2. rolling = net motion > N ticks in the window, in the direction of the net (N = 1).
//   3. REV: a target against the rolling direction holds the ramp output v_ref at 0 until the
//      wheel stops. Else the ramp, |dv_ref/dt| <= a_max; a target of the other sign first ramps
//      v_ref to 0 and starts again from there.
//   4. the integral is cleared when v_ref is 0 or changes sign (the throttle released always
//      slows the car, 07-manual-drive.md §7.3).
//   5. first-move cap: from v_ref leaving 0 until the first 2 ticks of net motion TOWARD u,
//      |u| <= max(|FF| + margin, u_noresp + delta). Motion the wrong way never lifts it.
//   6. u = FF + P + I, FF = kff v_ref + sign(v_ref) u_static, P = kp_v (v_ref - v), clamped to
//      +-effort_max, then to the first-move cap.
//   7. DIR: u against the rolling direction -> u = 0 (stop first, then the other way).
//   8. CRP: v_ref = 0 and the wheel stopped -> u exactly 0; the watch timers and the opposite
//      count are cleared. A start after CRP lasted 200 ms arms the start-polarity check.
//   9. the watches, on the u given in the PREVIOUS tick and this tick's wheel data (not in CRP):
//      (1) no response: |u| >= u_noresp and stopped for 1 s.
//      (2) sign: more than M ticks against u given with |u| >= u_static (counted only then;
//          cleared by a tick toward u or by CRP, never by REV, DIR or v_ref = 0); the first 2
//          ticks of a start after CRP against u; not stopped within T_stop of the target
//          going to 0.
//      (3) encoder: |u| >= u_static held for a window, more than K direction changes in the
//          window and stopped (one channel stuck).
//      (4) run drop: the previous window moved >= K_run ticks, this one is stopped, and u still
//          pushes that way with |u| >= u_static: u is held at that value (no more) and the
//          integral frozen; 0.3 s of it latches (a dead encoder at speed, or a wall). Before the
//          window has drained the falling speed estimate still raises u, by up to kp_v x v:
//          04 §7's PC test asks for no rise at all, an open point (test_drive, watch 4 case).
//      A watch event gives u = 0 in this tick and is reported once (DriveReport::watch, the
//      first of 1-4); the Supervisor latches it from the next tick.
//  10. the integral grows only in a tick none of the clamps, DIR, CRP, the hold or an event
//      touched, with v_ref != 0; it is capped to +-I_max and used from the next tick on.
// drive effort + = forward (04 §7): there is no sign constant on the motor side; the wiring is
// fixed instead. The encoder sign is a sensor convention (kDriveTicksSign, WheelSpeed).
//
// Latch row of 06 §4.4: "drive watches 1-4" are owned by the Supervisor; DriveControl only
// reports the event (DriveReport::watch) and holds no latch, so ResetControlState() cannot clear
// one.

#pragma once

#include <stdint.h>

#include "core/control/filters.h"
#include "core/control/gains.h"
#include "core/input/command_freshness.h"
#include "core/input/rc_input.h"
#include "core/input/wheel_speed.h"
#include "core/types.h"

namespace mitt::core {

// The four drive watches (04 §7, §5.3).
enum class DriveWatch : uint8_t {
  kNone = 0,
  kNoResponse,  // (1) effort, no motion: FAULT_STALL
  kSign,        // (2) the sign is wrong, or no stop after the target went to 0: no fault bit
  kEncoder,     // (3) a channel stuck: FAULT_STALL
  kRunDrop,     // (4) the encoder lost while running: FAULT_STALL
};

// What the Supervisor reads in the NEXT tick (FromLastTick, 06 §5.3).
struct DriveReport {
  DriveWatch watch = DriveWatch::kNone;  // an event this tick; u was 0 in it
};

struct DriveOut {
  float effort = 0.0f;  // + = forward (04 §7); before the OutputArbiter's ceiling
  float v_ref = 0.0f;   // the ramp output, m/s
  bool loop_on = false;
  DriveReport report;
};

class DriveControl {
 public:
  explicit DriveControl(const DriveGains& gains) : gains_(gains), enabled_(Enabled(gains)) {}

  // The loop can run at all: finite gains >= 0 and 0 < effort_max <= 1. The shipped config
  // (ceiling 0) gives false.
  static bool Enabled(const DriveGains& gains);
  bool enabled() const { return enabled_; }

  // One tick, step 4.
  DriveOut Update(SupervisorState state, const WheelOut& wheel, const RcOut& rc,
                  const CommandOut& cmd, uint32_t dt_us, uint64_t now_us);

  // Integral, ramp, first-move cap, watch timers and counts, CRP and start-check state, the
  // previous u (06 §4.2). Holds no latch (06 §4.4).
  void ResetControlState() { s_ = LoopState{}; }

  float integral() const { return s_.integral; }  // the I term (tests; diagnostics later)
  bool run_hold() const { return s_.run_hold; }   // watch 4 holds u (tests)

 private:
  // Everything ResetControlState() clears, in one place so that nothing is missed.
  struct LoopState {
    float v_ref = 0.0f;
    float v_ref_prev = 0.0f;
    float target_prev = 0.0f;
    float u_prev = 0.0f;  // the effort given in the previous tick
    float integral = 0.0f;
    // First-move cap.
    bool first_move = false;
    int32_t fm_origin = 0;
    float fm_dir = 0.0f;
    // CRP and the start-polarity check.
    bool crp_prev = false;
    bool crp_timing = false;
    uint64_t crp_since_us = 0;
    bool sp_check = false;
    int32_t sp_origin = 0;
    float sp_dir = 0.0f;
    // Watch 1.
    bool noresp_timing = false;
    uint64_t noresp_since_us = 0;
    // Watch 2.
    int32_t opposite = 0;
    bool stop_timing = false;
    uint64_t stop_since_us = 0;
    // Watch 3.
    bool held_timing = false;
    uint64_t held_since_us = 0;
    // Watch 4.
    bool run_hold = false;
    float run_hold_u = 0.0f;
    float run_hold_dir = 0.0f;
    uint64_t run_hold_since_us = 0;
  };

  const DriveGains gains_;
  const bool enabled_;
  bool have_ticks_ = false;  // last_ticks_ holds a count (kept across resets: it is not control
  int32_t last_ticks_ = 0;   // state, the previous tick's drive_ticks for watch 2)
  LoopState s_;
};

}  // namespace mitt::core
