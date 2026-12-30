// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// SessionFsm (04 §9.1, §3.2): the micro-ROS connection state machine, without micro-ROS.
// uros::Session asks Next() what to do in this loop pass -- at most one blocking call -- does it,
// and hands the result to Report().
//
//   WAITING_AGENT  ping every 500 ms (3 ms). Ping OK and ESTOP-NEUTRAL -> CREATING.
//   CREATING       one creation step per pass (session, then the entities, 20 ms each), then the
//                  first time sync (20 ms, up to 3 passes). Before EVERY step: not ESTOP-NEUTRAL
//                  -> DESTROYING, abandoned, not counted as a drop. Any failure -> DESTROYING.
//   CONNECTED      spin; ping every 1 s (10 ms), 3 failures in a row -> drop; time sync every
//                  10 s (10 ms), 1 s later after a failure, 2 failures in a row -> drop.
//   DESTROYING     destroy with timeout 0, never waits -> WAITING_AGENT.
// drops() counts only the exits from CONNECTED (session_drops, 04 §9.1).
// The ping in WAITING_AGENT also runs while driving: it is bounded to 3 ms for driving without a
// laptop (04 §3.2); only creation needs ESTOP-NEUTRAL.

#pragma once

#include <stdint.h>

namespace mitt::core {

enum class LinkState : uint8_t { kWaitingAgent, kCreating, kConnected, kDestroying };

// What uros::Session does in one loop pass.
enum class LinkAction : uint8_t {
  kNone,
  kPingWaiting,    // agent ping, <= kPingTimeoutWaitingMs
  kCreateStep,     // creation step create_step(), <= 20 ms
  kFirstSync,      // the last CREATING step: time sync, <= kFirstSyncTimeoutMs
  kSpin,           // executor spin, timeout 0
  kPingConnected,  // agent ping, <= kPingTimeoutConnectedMs
  kSync,           // time sync, <= kSyncTimeoutMs
  kDestroy,        // destroy timeout 0: never waits
};

class SessionFsm {
 public:
  // create_steps: the creation steps before the first sync (session + entities).
  explicit SessionFsm(uint8_t create_steps) : create_steps_(create_steps) {}

  // The action for this loop pass. estop_neutral = DbwLogic::EstopNeutral() now.
  LinkAction Next(uint64_t now_us, bool estop_neutral);

  // The result of the action Next() returned, with the same now_us.
  void Report(LinkAction action, bool ok, uint64_t now_us);

  // One time sync as soon as possible (04 §9.2: after an EEPROM write stopped micros()). While
  // CONNECTED the next pass syncs, unless a ping is due first; in the other states the first
  // sync of the next session comes anyway, so nothing else changes.
  void RequestSync() { next_sync_us_ = 0; }

  LinkState state() const { return state_; }
  bool connected() const { return state_ == LinkState::kConnected; }
  uint8_t create_step() const { return step_; }  // valid for kCreateStep
  uint32_t drops() const { return drops_; }

 private:
  void Drop();  // CONNECTED -> DESTROYING: a lost session

  const uint8_t create_steps_;
  LinkState state_ = LinkState::kWaitingAgent;
  bool estop_neutral_ = false;  // as given to the last Next()
  uint8_t step_ = 0;
  uint8_t first_sync_fails_ = 0;
  uint8_t ping_fails_ = 0;
  uint8_t sync_fails_ = 0;
  uint64_t next_ping_us_ = 0;  // 0: the first ping goes out on the first pass
  uint64_t next_sync_us_ = 0;
  uint32_t drops_ = 0;
};

}  // namespace mitt::core
