// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/link/session_fsm.h"

#include <stdint.h>

#include "config/mitt_config.h"

namespace mitt::core {
namespace {

constexpr uint64_t Ms(uint32_t ms) { return uint64_t{ms} * 1000u; }

}  // namespace

void SessionFsm::Drop() {
  ++drops_;
  state_ = LinkState::kDestroying;
}

LinkAction SessionFsm::Next(uint64_t now_us, bool estop_neutral) {
  estop_neutral_ = estop_neutral;
  switch (state_) {
    case LinkState::kWaitingAgent:
      return now_us >= next_ping_us_ ? LinkAction::kPingWaiting : LinkAction::kNone;

    case LinkState::kCreating:
      // Checked before every step: a step blocks, and while it blocks the pulses stay at their
      // last value, so it may only run in ESTOP-NEUTRAL (04 §3.2). Abandoned, not lost: no drop.
      if (!estop_neutral) {
        state_ = LinkState::kDestroying;
        return LinkAction::kDestroy;
      }
      return step_ < create_steps_ ? LinkAction::kCreateStep : LinkAction::kFirstSync;

    case LinkState::kConnected:
      if (now_us >= next_ping_us_) return LinkAction::kPingConnected;
      if (now_us >= next_sync_us_) return LinkAction::kSync;
      return LinkAction::kSpin;

    case LinkState::kDestroying:
      return LinkAction::kDestroy;
  }
  return LinkAction::kNone;
}

void SessionFsm::Report(LinkAction action, bool ok, uint64_t now_us) {
  switch (action) {
    case LinkAction::kNone:
    case LinkAction::kSpin:
      break;

    case LinkAction::kPingWaiting:
      next_ping_us_ = now_us + Ms(config::kPingPeriodWaitingMs);
      if (ok && estop_neutral_) {
        state_ = LinkState::kCreating;
        step_ = 0;
        first_sync_fails_ = 0;
      }
      break;

    case LinkAction::kCreateStep:
      if (ok) {
        ++step_;
      } else {
        state_ = LinkState::kDestroying;  // never connected: not a drop
      }
      break;

    case LinkAction::kFirstSync:
      if (ok) {
        state_ = LinkState::kConnected;
        ping_fails_ = 0;
        sync_fails_ = 0;
        next_ping_us_ = now_us + Ms(config::kPingPeriodConnectedMs);
        next_sync_us_ = now_us + Ms(config::kSyncPeriodMs);
      } else if (++first_sync_fails_ >= config::kFirstSyncTries) {
        state_ = LinkState::kDestroying;  // never connected: not a drop
      }
      break;

    case LinkAction::kPingConnected:
      next_ping_us_ = now_us + Ms(config::kPingPeriodConnectedMs);
      if (ok) {
        ping_fails_ = 0;
      } else if (++ping_fails_ >= config::kPingFailLimit) {
        Drop();
      }
      break;

    case LinkAction::kSync:
      if (ok) {
        sync_fails_ = 0;
        next_sync_us_ = now_us + Ms(config::kSyncPeriodMs);
      } else if (++sync_fails_ >= config::kSyncFailLimit) {
        Drop();  // e.g. the agent was restarted: the ping works, the session is gone (04 §9.1)
      } else {
        next_sync_us_ = now_us + Ms(config::kSyncRetryMs);
      }
      break;

    case LinkAction::kDestroy:
      state_ = LinkState::kWaitingAgent;
      next_ping_us_ = now_us + Ms(config::kPingPeriodWaitingMs);
      break;
  }
}

}  // namespace mitt::core
