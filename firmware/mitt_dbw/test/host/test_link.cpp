// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Link decisions (04 §9.1, §3.2): SessionFsm (connection states, failures in a row, drops, at most
// one blocking call per loop pass) and StampClock (session-time stamps that never decrease).
//   ./test/host/run_host_tests.sh

#include <stdint.h>

#include "check.h"
#include "config/mitt_config.h"
#include "core/link/session_fsm.h"
#include "core/link/stamp_clock.h"

namespace {

using mitt::core::LinkAction;
using mitt::core::LinkState;
using mitt::core::SessionFsm;
using mitt::core::StampClock;
using mitt::core::StampTopic;
namespace config = mitt::config;

constexpr uint8_t kSteps = 3;  // stage 2: session, node, status publisher
constexpr uint64_t kMs = 1000;

// Runs one pass: Next(), then Report() with the given result. Returns the action.
LinkAction Pass(SessionFsm& fsm, uint64_t now_us, bool estop_neutral, bool ok = true) {
  const LinkAction a = fsm.Next(now_us, estop_neutral);
  fsm.Report(a, ok, now_us);
  return a;
}

// Brings a SessionFsm to CONNECTED at time `now_us` (advanced as it goes). Bounded, so that a
// broken SessionFsm fails the check instead of hanging the test.
void Connect(SessionFsm& fsm, uint64_t& now_us) {
  for (int pass = 0; pass < 100 && !fsm.connected(); ++pass) {
    Pass(fsm, now_us, true);
    now_us += 1 * kMs;
  }
  CHECK(fsm.connected());
}

// ---- SessionFsm -------------------------------------------------------------------------------

void test_waiting_pings_the_agent_every_500_ms() {
  SessionFsm fsm(kSteps);
  CHECK(Pass(fsm, 0, true, false) == LinkAction::kPingWaiting);  // at once after boot
  CHECK(Pass(fsm, 499 * kMs, true, false) == LinkAction::kNone);
  CHECK(Pass(fsm, 500 * kMs, true, false) == LinkAction::kPingWaiting);
  CHECK(fsm.state() == LinkState::kWaitingAgent);
}

void test_agent_answer_starts_creation_only_in_estop_neutral() {
  SessionFsm fsm(kSteps);
  CHECK(Pass(fsm, 0, false, true) == LinkAction::kPingWaiting);  // pings while driving too
  CHECK(fsm.state() == LinkState::kWaitingAgent);
  CHECK(Pass(fsm, 500 * kMs, true, true) == LinkAction::kPingWaiting);
  CHECK(fsm.state() == LinkState::kCreating);
}

void test_creation_is_one_step_per_pass_then_the_first_sync() {
  SessionFsm fsm(kSteps);
  Pass(fsm, 0, true);
  for (uint8_t step = 0; step < kSteps; ++step) {
    CHECK(fsm.create_step() == step);
    CHECK(Pass(fsm, (1 + step) * kMs, true) == LinkAction::kCreateStep);
  }
  CHECK(Pass(fsm, 10 * kMs, true) == LinkAction::kFirstSync);
  CHECK(fsm.connected());
  CHECK(fsm.drops() == 0);
}

void test_arm_during_creating_destroys_without_a_drop() {
  SessionFsm fsm(kSteps);
  Pass(fsm, 0, true);
  Pass(fsm, 1 * kMs, true);  // first creation step done
  // Armed: the next pass does not run a creation step, it destroys (04 §3.2, §9.1).
  CHECK(Pass(fsm, 2 * kMs, false) == LinkAction::kDestroy);
  CHECK(fsm.state() == LinkState::kWaitingAgent);
  CHECK(fsm.drops() == 0);  // abandoned, not lost
  // And no creation while not ESTOP-NEUTRAL, however often the agent answers.
  for (uint64_t t = 0; t < 10; ++t) {
    CHECK(Pass(fsm, (600 + 500 * t) * kMs, false) == LinkAction::kPingWaiting);
    CHECK(fsm.state() == LinkState::kWaitingAgent);
  }
}

void test_creation_failure_destroys_without_a_drop() {
  SessionFsm fsm(kSteps);
  Pass(fsm, 0, true);
  CHECK(Pass(fsm, 1 * kMs, true, false) == LinkAction::kCreateStep);
  CHECK(fsm.state() == LinkState::kDestroying);
  CHECK(Pass(fsm, 2 * kMs, true) == LinkAction::kDestroy);
  CHECK(fsm.state() == LinkState::kWaitingAgent);
  CHECK(fsm.drops() == 0);
  CHECK(Pass(fsm, 3 * kMs, true) == LinkAction::kNone);  // the next ping 500 ms after the destroy
}

void test_first_sync_has_three_tries() {
  SessionFsm fsm(kSteps);
  uint64_t now = 0;
  for (int i = 0; i <= kSteps; ++i) Pass(fsm, now += kMs, true);  // ping + steps
  for (int i = 0; i < config::kFirstSyncTries - 1; ++i) {
    CHECK(Pass(fsm, now += kMs, true, false) == LinkAction::kFirstSync);
    CHECK(fsm.state() == LinkState::kCreating);
  }
  CHECK(Pass(fsm, now += kMs, true, false) == LinkAction::kFirstSync);
  CHECK(fsm.state() == LinkState::kDestroying);
  CHECK(fsm.drops() == 0);
}

void test_connected_pings_every_second_and_ten_failures_drop() {
  static_assert(config::kPingFailLimit == 10, "this test walks through 10 failures");
  SessionFsm fsm(kSteps);
  uint64_t now = 0;
  Connect(fsm, now);
  const uint64_t t0 = now;
  CHECK(Pass(fsm, t0, true) == LinkAction::kSpin);
  for (uint64_t i = 1; i < 10; ++i) {
    CHECK(Pass(fsm, t0 + i * 1000 * kMs, true, false) == LinkAction::kPingConnected);
    CHECK(fsm.connected());
  }
  CHECK(Pass(fsm, t0 + 10000 * kMs, true, false) == LinkAction::kPingConnected);
  CHECK(fsm.state() == LinkState::kDestroying);
  CHECK(fsm.drops() == 1);
  CHECK(Pass(fsm, t0 + 10001 * kMs, true) == LinkAction::kDestroy);
  CHECK(fsm.state() == LinkState::kWaitingAgent);
}

void test_one_ping_failure_is_forgiven_by_the_next_success() {
  SessionFsm fsm(kSteps);
  uint64_t now = 0;
  Connect(fsm, now);
  for (int i = 1; i <= 6; ++i) {
    // fail, fail, ok, fail, fail, ok: never 3 in a row
    Pass(fsm, now + i * 1000 * kMs, true, i % 3 == 0);
  }
  CHECK(fsm.connected());
}

void test_sync_every_10_s_and_ten_failures_drop() {
  static_assert(config::kSyncFailLimit == 10, "this test walks through 10 sync failures");
  SessionFsm fsm(kSteps);
  uint64_t now = 0;
  Connect(fsm, now);
  const uint64_t t0 = now - kMs;  // the first sync's time
  // Pings succeed; find the sync 10 s after the first one.
  uint64_t sync_at = 0;
  for (uint64_t t = t0 + kMs; t <= t0 + 10001 * kMs && sync_at == 0; t += kMs) {
    if (Pass(fsm, t, true) == LinkAction::kSync) sync_at = t;
  }
  CHECK(sync_at >= t0 + config::kSyncPeriodMs * kMs);
  CHECK(sync_at < t0 + config::kSyncPeriodMs * kMs + 2 * kMs);
  // Agent busy: pings work, syncs fail. Retry every 1 s; the 10th failure in a row drops.
  uint64_t t = sync_at;
  for (int fail = 1; fail <= config::kSyncFailLimit; ++fail) {
    uint64_t next = 0;
    for (uint64_t u = t + kMs; u <= t + 10001 * kMs && next == 0; u += kMs) {
      const LinkAction b = fsm.Next(u, true);
      const bool is_sync = b == LinkAction::kSync;
      fsm.Report(b, !is_sync, u);  // every ping answers, every sync fails
      if (is_sync) next = u;
    }
    CHECK(next != 0);
    if (fail > 1) CHECK(next >= t + config::kSyncRetryMs * kMs && next < t + config::kSyncRetryMs * kMs + 2 * kMs);
    t = next;
    if (fail < config::kSyncFailLimit) CHECK(fsm.connected());  // fewer than 10: not a drop
  }
  CHECK(fsm.state() == LinkState::kDestroying);
  CHECK(fsm.drops() == 1);
}

void test_requested_sync_runs_on_the_next_connected_pass() {
  // After the zero service's EEPROM write (04 §9.2 "re-sync the time once").
  SessionFsm fsm(kSteps);
  uint64_t now = 0;
  Connect(fsm, now);  // the first sync ran 1 ms ago; the next periodic one is 10 s after it
  CHECK(Pass(fsm, now, true) == LinkAction::kSpin);
  fsm.RequestSync();
  CHECK(Pass(fsm, now + kMs, true) == LinkAction::kSync);
  CHECK(Pass(fsm, now + 2 * kMs, true) == LinkAction::kSpin);  // once
  // A ping that is due goes first; the sync comes on the pass after it.
  const uint64_t ping_at = now - kMs + config::kPingPeriodConnectedMs * kMs;
  fsm.RequestSync();
  CHECK(Pass(fsm, ping_at, true) == LinkAction::kPingConnected);
  CHECK(Pass(fsm, ping_at + kMs, true) == LinkAction::kSync);
  CHECK(Pass(fsm, ping_at + 2 * kMs, true) == LinkAction::kSpin);
}

void test_requested_sync_outside_a_session_changes_nothing() {
  SessionFsm fsm(kSteps);
  fsm.RequestSync();  // WAITING_AGENT: the next session syncs first anyway
  CHECK(Pass(fsm, 0, true, false) == LinkAction::kPingWaiting);
  CHECK(fsm.state() == LinkState::kWaitingAgent);
  uint64_t now = 500 * kMs;
  Connect(fsm, now);
  CHECK(Pass(fsm, now, true) == LinkAction::kSpin);  // the first sync just ran
}

// The loop of 06 §5.1 with the worst time of every blocking call (04 §3.2): while driving (not
// ESTOP-NEUTRAL) the tick interval stays <= 20 ms, whatever the agent does.
uint32_t WorstTime(LinkAction a) {
  switch (a) {
    case LinkAction::kPingWaiting:  // the whole timeout again after a non-pong frame (session.h)
      return (2u * config::kPingTimeoutWaitingMs + 1u) * 1000u;
    case LinkAction::kCreateStep:  // the status publisher: 3 XRCE requests (session.h)
      return 3u * config::kEntityTimeoutMs * 1000u;
    case LinkAction::kFirstSync:
      return config::kFirstSyncTimeoutMs * 1000u;
    case LinkAction::kPingConnected:
      return config::kPingTimeoutConnectedMs * 1000u;
    case LinkAction::kSync:
      return config::kSyncTimeoutMs * 1000u;
    case LinkAction::kNone:
    case LinkAction::kSpin:
    case LinkAction::kDestroy:
      return 50;
  }
  return 0;
}

void test_driving_tick_gap_stays_within_20_ms() {
  constexpr uint32_t kTickWorkUs = 1000;  // a tick, rounded up (04 §3.1: ~0.7 ms)
  SessionFsm fsm(kSteps);
  uint64_t now = 0;
  Connect(fsm, now);  // made in ESTOP-NEUTRAL, then armed: driving from here on
  uint64_t next_tick = now + config::kTickUs;
  uint64_t last_tick = now;
  uint64_t worst_gap = 0;
  bool created_while_driving = false;
  int pass = 0;
  for (; now < 120ull * 1000 * kMs; ++pass) {
    if (now >= next_tick) {
      worst_gap = now - last_tick > worst_gap ? now - last_tick : worst_gap;
      last_tick = now;
      next_tick += config::kTickUs;
      if (next_tick <= now) next_tick = now + config::kTickUs;  // late by a period: restart
      now += kTickWorkUs;
    }
    const LinkAction a = fsm.Next(now, /*estop_neutral=*/false);
    // The agent goes away after 30 s and comes back after 60 s: drops, pings, no creation.
    const bool agent_up = now < 30ull * 1000 * kMs || now > 60ull * 1000 * kMs;
    fsm.Report(a, agent_up, now);
    if (a == LinkAction::kCreateStep || a == LinkAction::kFirstSync) created_while_driving = true;
    now += WorstTime(a);
  }
  CHECK(!created_while_driving);
  CHECK(fsm.drops() == 1);
  CHECK(worst_gap <= config::kTickGapMaxDrivingUs);
  CHECK(pass > 1000);
}

// ---- StampClock -------------------------------------------------------------------------------

constexpr int64_t kSec = 1000000000;

void test_not_synced_until_the_first_sync() {
  StampClock clock;
  CHECK(!clock.synced());
  clock.OnSync(1700000000 * kSec, 5000);
  CHECK(clock.synced());
}

void test_new_session_is_not_synced_until_it_syncs_again() {
  StampClock clock;
  clock.OnSync(1700000000 * kSec, 5000);
  clock.OnSessionReset();
  CHECK(!clock.synced());
  clock.OnSync(1700000000 * kSec, 9000000);
  CHECK(clock.synced());
}

void test_stamp_is_boot_time_plus_the_offset() {
  StampClock clock;
  const int64_t offset = 1700000000 * kSec;
  clock.OnSync(offset, 1000);
  CHECK(clock.Stamp(StampTopic::kStatus, 123456) == 123456 * 1000 + offset);
}

void test_larger_offset_applies_at_once() {
  StampClock clock;
  const int64_t offset = 1700000000 * kSec;
  clock.OnSync(offset, 1000);
  clock.OnSync(offset + 15000000, 2000);
  CHECK(clock.Stamp(StampTopic::kStatus, 3000) == 3000 * 1000 + offset + 15000000);
}

void test_offset_15_ms_smaller_is_followed_by_1_ms_per_tick() {
  StampClock clock;
  const int64_t offset = 1700000000 * kSec;
  uint64_t boot = 1000000;
  clock.OnSync(offset, boot);
  const int64_t before = clock.Stamp(StampTopic::kStatus, boot);
  clock.OnSync(offset - 15000000, boot);  // a later sync says the session clock is 15 ms behind
  int64_t prev = before;
  bool rising = true;
  int ticks_to_settle = -1;
  for (int i = 1; i <= 40; ++i) {
    boot += config::kTickUs;
    const int64_t s = clock.Stamp(StampTopic::kStatus, boot);
    if (s <= prev) rising = false;
    // Each tick gives up at most kStampOffsetStepUs of its kTickUs.
    if (s - prev < int64_t{config::kTickUs - config::kStampOffsetStepUs} * 1000) rising = false;
    if (ticks_to_settle < 0 && s == static_cast<int64_t>(boot) * 1000 + offset - 15000000) {
      ticks_to_settle = i;
    }
    prev = s;
  }
  CHECK(rising);
  CHECK(ticks_to_settle == 15);  // 15 ms at 1 ms per tick
}

void test_stamps_never_decrease_per_topic() {
  StampClock clock;
  const int64_t offset = 1700000000 * kSec;
  clock.OnSync(offset, 0);
  const int64_t a = clock.Stamp(StampTopic::kStatus, 10000);
  const int64_t b = clock.Stamp(StampTopic::kStatus, 5000);  // an older sample
  CHECK(b >= a);
}

void test_stamps_cross_the_32_bit_micros_wrap() {
  StampClock clock;
  const int64_t offset = 1700000000 * kSec;
  const uint64_t wrap = uint64_t{1} << 32;
  clock.OnSync(offset, wrap - 1000);
  const int64_t a = clock.Stamp(StampTopic::kStatus, wrap - 500);
  const int64_t b = clock.Stamp(StampTopic::kStatus, wrap + 500);
  CHECK(b - a == 1000 * 1000);  // 1 ms later, not 71 minutes earlier
}

}  // namespace

int main() {
  RUN_TEST(test_waiting_pings_the_agent_every_500_ms);
  RUN_TEST(test_agent_answer_starts_creation_only_in_estop_neutral);
  RUN_TEST(test_creation_is_one_step_per_pass_then_the_first_sync);
  RUN_TEST(test_arm_during_creating_destroys_without_a_drop);
  RUN_TEST(test_creation_failure_destroys_without_a_drop);
  RUN_TEST(test_first_sync_has_three_tries);
  RUN_TEST(test_connected_pings_every_second_and_ten_failures_drop);
  RUN_TEST(test_one_ping_failure_is_forgiven_by_the_next_success);
  RUN_TEST(test_sync_every_10_s_and_ten_failures_drop);
  RUN_TEST(test_requested_sync_runs_on_the_next_connected_pass);
  RUN_TEST(test_requested_sync_outside_a_session_changes_nothing);
  RUN_TEST(test_driving_tick_gap_stays_within_20_ms);
  RUN_TEST(test_not_synced_until_the_first_sync);
  RUN_TEST(test_new_session_is_not_synced_until_it_syncs_again);
  RUN_TEST(test_stamp_is_boot_time_plus_the_offset);
  RUN_TEST(test_larger_offset_applies_at_once);
  RUN_TEST(test_offset_15_ms_smaller_is_followed_by_1_ms_per_tick);
  RUN_TEST(test_stamps_never_decrease_per_topic);
  RUN_TEST(test_stamps_cross_the_32_bit_micros_wrap);
  return TestSummary("test_link");
}
