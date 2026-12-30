// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// CommandFreshness (04 §4.4): is the laptop's /mitt/dbw/command stream alive?
//   - The mailbox (CommandMailbox below, owned by uros::DbwNode, 06 §5.6) holds the latest finite
//     command and a sequence number that rises by 1 per accepted message. Each tick judges the
//     snapshot (TickInputs::command): a seq different from the previous tick's is a new command,
//     and its arrival time is now.
//   - fresh = a command was received since boot and the last new one came less than 500 ms ago
//     (config::kCommandStaleMs, dbw.md §10.3, safety.md §2 row 1). Exactly 500 ms is stale: the
//     stopping side, as RcInput's 100 ms.
//   - stale = !fresh, shown as FAULT_SETPOINT_STALE in every state (04 §5.4). Only AUTONOMOUS
//     needs a fresh command (to enter, and to stay); MANUAL_RC never reads it (04 §4.4).
//   - Judged by seq alone: neither the message stamp nor the 32-bit micros() wrap (about 71 min)
//     can make an old command look new (02_steering_design.md §4.4). 500 ms is the one criterion:
//     a slow stream (10 Hz) is not a stop reason; 50 Hz is the laptop's job (04 §4.4, X9).
//   - The values pass through unclamped: the contract clamp and the speed caps are the
//     controllers' (04 §6, §7).

#pragma once

#include <stdint.h>

#include "core/tick_data.h"

namespace mitt::core {

// The command mailbox (06 §5.6): all the subscription callback decides, in core so that the PC
// tests reach it (uros is not built on the PC). uros::DbwNode owns one and only calls Offer()
// from its callback; the tick reads sample() (DbwNode::PeekCommand()).
//   - Offer(): both values finite -> stored, seq + 1, 0 skipped after a wrap (0 = "none since
//     boot", which CommandFreshness never takes as new); true. A NaN or an infinity in either
//     -> nothing stored, seq unchanged, rejects() + 1 (the P0 diagnostic cmd_rejects); false.
//   - Nothing here clears it: "none" is its state from construction, and DbwNode resets it only
//     in Begin() at boot. A rebuilt session must not reset it, or seq 1 would look new and an
//     old value live for another 500 ms (06 §5.6).
//   - No clamping and no stamp: the controllers clamp (04 §6, §7), freshness is seq alone.
// The seq after `seq`: + 1, and 1 after the wrap, never 0.
constexpr uint32_t NextCommandSeq(uint32_t seq) { return seq == 0xFFFFFFFFu ? 1u : seq + 1u; }

class CommandMailbox {
 public:
  bool Offer(float steering_angle, float speed);
  const CommandSample& sample() const { return sample_; }
  uint32_t rejects() const { return rejects_; }

 private:
  CommandSample sample_;
  uint32_t rejects_ = 0;
};

struct CommandOut {
  bool fresh = false;               // received at least once, and the last new seq < 500 ms ago
  bool stale = true;                // == !fresh: FAULT_SETPOINT_STALE (04 §5.4)
  float steering_angle_rad = 0.0f;  // the mailbox values as they are (finite, unclamped)
  float speed_mps = 0.0f;
};

class CommandFreshness {
 public:
  // One tick: the mailbox snapshot taken in step 1 (06 §5.2).
  CommandOut Update(const CommandSample& sample, uint64_t now_us);

 private:
  uint32_t last_seq_ = 0;  // 0 = the mailbox's value at boot (nothing received)
  bool received_ = false;
  uint64_t last_new_us_ = 0;
};

}  // namespace mitt::core
