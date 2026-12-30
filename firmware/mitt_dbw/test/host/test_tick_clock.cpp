// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// TickClock (04 §3, §3.1): the 4.8 ms schedule, a late tick runs once, dt clamped to 4-50 ms,
// 64-bit time across the 2^32 us micros() wrap, time to the next tick, longest loop pass.
//   ./test/host/run_host_tests.sh

#include <stdint.h>

#include "check.h"
#include "config/mitt_config.h"
#include "core/tick_clock.h"

namespace {

using mitt::core::TickClock;

constexpr uint64_t kTick = mitt::config::kTickUs;  // 4800
constexpr uint32_t kDtMin = mitt::config::kDtMinUs;
constexpr uint32_t kDtMax = mitt::config::kDtMaxUs;

void test_first_tick_is_due_one_period_after_restart() {
  TickClock c;
  CHECK(c.dt_us() == kTick);  // nominal before any tick
  c.Restart(1000);
  CHECK(!c.Due(1000));
  CHECK(!c.Due(1000 + kTick - 1));
  CHECK(c.Due(1000 + kTick));
  CHECK(c.dt_us() == kTick);  // nominal: the time before Restart was not a control period
  CHECK(c.overruns() == 0);
}

void test_without_restart_the_boot_time_counts_as_an_overrun() {
  // Why Setup() calls Restart() last (06 §5.4): the schedule would start at time 0.
  TickClock c;
  CHECK(c.Due(300000));  // ~300 ms of USB wait before setup()
  CHECK(c.overruns() == 1);
}

void test_ticks_stay_on_the_4800_us_grid_and_average_above_200_hz() {
  TickClock c;
  c.Restart(0);
  constexpr uint64_t kPass = 37;  // one loop pass every 37 us
  int ticks = 0;
  bool on_grid = true;
  bool dt_real = true;
  for (uint64_t t = 0; t <= 1000000; t += kPass) {
    if (!c.Due(t)) continue;
    ++ticks;
    const uint64_t due = static_cast<uint64_t>(ticks) * kTick;
    if (t < due || t >= due + kPass) on_grid = false;  // seen within one pass of its due time
    if (ticks > 1 && (c.dt_us() < kTick - kPass || c.dt_us() > kTick + kPass)) dt_real = false;
  }
  CHECK(ticks == 208);  // 1 s / 4.8 ms = 208.3: >= 200 Hz (04 §3.1)
  CHECK(on_grid);
  CHECK(dt_real);
  CHECK(c.overruns() == 0);
}

void test_a_tick_late_by_a_whole_period_runs_once_and_restarts_the_schedule() {
  TickClock c;
  c.Restart(0);
  CHECK(c.Due(4800));
  const uint64_t late = 4800 + 30000;  // the loop pass was blocked for 30 ms
  CHECK(c.Due(late));                  // runs once ...
  CHECK(c.overruns() == 1);
  CHECK(c.dt_us() == 30000);  // the real dt
  CHECK(!c.Due(late));        // ... with no burst of catch-up ticks
  CHECK(!c.Due(late + kTick - 1));
  CHECK(c.Due(late + kTick));  // the schedule restarted from the late tick
  CHECK(c.overruns() == 1);
}

void test_a_tick_late_by_less_than_a_period_keeps_the_grid() {
  TickClock c;
  c.Restart(0);
  CHECK(c.Due(4800));         // next due at 9600
  CHECK(c.Due(9600 + 4000));  // 4 ms late: not a whole period
  CHECK(c.overruns() == 0);
  CHECK(c.dt_us() == 8800);
  CHECK(c.Due(14400));         // still on the grid, not 13600 + 4800: jitter does not add up
  CHECK(c.dt_us() == kDtMin);  // real dt 0.8 ms, clamped up to 4 ms
}

void test_dt_is_clamped_to_4_to_50_ms() {
  TickClock c;
  c.Restart(0);
  CHECK(c.Due(4800));
  CHECK(c.Due(4800 + 120000));  // 120 ms gap
  CHECK(c.dt_us() == kDtMax);
  CHECK(c.Due(4800 + 120000 + kTick));
  CHECK(c.dt_us() == kTick);
}

void test_restart_after_a_long_stall_is_not_an_overrun() {
  // An EEPROM write stops the clock; the zero service restarts the schedule (06 §5.5).
  TickClock c;
  c.Restart(0);
  CHECK(c.Due(4800));
  const uint64_t after = 4800 + 300000;
  c.Restart(after);
  CHECK(!c.Due(after));
  CHECK(c.Due(after + kTick));
  CHECK(c.overruns() == 0);
  CHECK(c.dt_us() == kTick);  // nominal: the stall was not a control period
}

void test_time_extends_across_the_32_bit_micros_wrap() {
  // Steps under 2^31 us, as the loop calls it (in reality every few microseconds).
  TickClock c;
  CHECK(c.Now(0x40000000u) == 0x40000000ull);
  CHECK(c.Now(0x7FFFFFFFu) == 0x7FFFFFFFull);
  CHECK(c.Now(0xFFFFFF00u) == 0xFFFFFF00ull);
  CHECK(c.Now(0x00000100u) == 0x100000100ull);  // wrapped once
  CHECK(c.Now(0x7FFFFFFFu) == 0x17FFFFFFFull);
  CHECK(c.Now(0xFFFFFFF0u) == 0x1FFFFFFF0ull);
  CHECK(c.Now(5u) == 0x200000005ull);  // wrapped twice
}

void test_a_small_step_back_is_not_a_wrap() {
  TickClock c;
  CHECK(c.Now(1000) == 1000);
  CHECK(c.Now(990) == 1000);   // kept: the 64-bit time never decreases
  CHECK(c.Now(2000) == 2000);  // and no jump of 2^32 us (71.6 min)
}

void test_ticks_continue_evenly_across_the_wrap() {
  TickClock c;
  c.Now(0x60000000u);  // walk up to the wrap in steps under 2^31 us
  c.Now(0xC0000000u);
  uint32_t m = 0xFFFFFFFFu - 20000u;  // micros() wraps 20 ms in
  c.Restart(c.Now(m));
  int ticks = 0;
  bool dt_ok = true;
  for (int i = 0; i < 2000; ++i) {  // 100 ms, one loop pass every 50 us
    m += 50;                        // wraps like micros()
    if (c.Due(c.Now(m))) {
      ++ticks;
      if (c.dt_us() != kTick) dt_ok = false;
    }
  }
  CHECK(ticks == 20);  // 100 ms / 4.8 ms
  CHECK(dt_ok);
  CHECK(c.overruns() == 0);
}

void test_remaining_time_until_the_next_tick() {
  TickClock c;
  c.Restart(10000);  // next due at 14800
  CHECK(c.RemainingUs(10000) == kTick);
  CHECK(c.RemainingUs(11000) == 3800);
  CHECK(c.RemainingUs(14800) == 0);
  CHECK(c.RemainingUs(20000) == 0);  // overdue
  CHECK(c.Due(14800));
  CHECK(c.RemainingUs(14800) == kTick);
}

void test_loop_max_keeps_the_longest_pass() {
  TickClock c;
  CHECK(c.loop_max_us() == 0);
  c.RecordLoop(120);
  c.RecordLoop(4000);
  c.RecordLoop(80);
  CHECK(c.loop_max_us() == 4000);
  c.RecordLoop(uint64_t{1} << 40);  // saturates, does not wrap
  CHECK(c.loop_max_us() == UINT32_MAX);
}

}  // namespace

int main() {
  RUN_TEST(test_first_tick_is_due_one_period_after_restart);
  RUN_TEST(test_without_restart_the_boot_time_counts_as_an_overrun);
  RUN_TEST(test_ticks_stay_on_the_4800_us_grid_and_average_above_200_hz);
  RUN_TEST(test_a_tick_late_by_a_whole_period_runs_once_and_restarts_the_schedule);
  RUN_TEST(test_a_tick_late_by_less_than_a_period_keeps_the_grid);
  RUN_TEST(test_dt_is_clamped_to_4_to_50_ms);
  RUN_TEST(test_restart_after_a_long_stall_is_not_an_overrun);
  RUN_TEST(test_time_extends_across_the_32_bit_micros_wrap);
  RUN_TEST(test_a_small_step_back_is_not_a_wrap);
  RUN_TEST(test_ticks_continue_evenly_across_the_wrap);
  RUN_TEST(test_remaining_time_until_the_next_tick);
  RUN_TEST(test_loop_max_keeps_the_longest_pass);
  return TestSummary("test_tick_clock");
}
