// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Status (04 §9.4): StatusBuilder, and the DbwLogic status (06 §8): mode from the Supervisor
// (ARMING shows 0), FAULT_ENCODER = !angle_ok, FAULT_RC_LOSS = no i-BUS frame for 100 ms and
// FAULT_SETPOINT_STALE = no fresh /mitt/dbw/command, in every state (stage 5); the steering bits
// need a running loop. The setpoint is the loop's target while it runs (stage 4), the measured
// angle while it is off.
//   ./test/host/run_host_tests.sh

#include <math.h>
#include <stdint.h>

#include "check.h"
#include "config/mitt_config.h"
#include "core/dbw_logic.h"
#include "core/input/angle_check.h"
#include "core/input/wheel_speed.h"
#include "core/status_builder.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "sim/gains_fixture.h"
#include "sim/logic_rig.h"
#include "sim/vehicle_fixture.h"

namespace {

using mitt::core::AngleOut;
using mitt::core::DbwMode;
using mitt::core::kFaultSetpointStale;
using mitt::core::StatusBuilder;
using mitt::core::StatusReport;
using mitt::core::SteerOut;
using mitt::core::SupervisorState;
using mitt::core::TickInputs;
using mitt::core::TickOutputs;
using mitt::core::WheelOut;
using mitt::test::BootAndArm;
using mitt::test::Good;
using mitt::test::kC0;
using mitt::test::LogicRig;
using mitt::test::Vehicle2Like;

AngleOut Angle(float rad, bool ok) {
  AngleOut a;
  a.angle_rad = rad;
  a.ok = ok;
  return a;
}

WheelOut Wheel(float mps, int32_t ticks) {
  WheelOut w;
  w.speed_mps = mps;
  w.drive_ticks = ticks;
  return w;
}

void test_setpoint_equals_angle_in_neutral() {
  const StatusReport r =
      StatusBuilder().Build(SupervisorState::kEstopNeutral, 0, Angle(0.12f, true), Wheel(0.0f, 0),
                            SteerOut{}, TickInputs{});
  CHECK(r.steering_setpoint == r.steering_angle);
  CHECK(r.steering_angle == 0.12f);
}

void test_arming_shows_mode_0_and_setpoint_equals_angle() {
  const StatusReport r = StatusBuilder().Build(SupervisorState::kArming, 0, Angle(-0.2f, true),
                                               Wheel(0.0f, 0), SteerOut{}, TickInputs{});
  CHECK(r.mode == DbwMode::kEstop);
  CHECK(r.steering_setpoint == -0.2f);
}

void test_mode_comes_from_the_supervisor_state() {
  CHECK(StatusBuilder::ToMode(SupervisorState::kEstopCentering) == DbwMode::kEstop);
  CHECK(StatusBuilder::ToMode(SupervisorState::kEstopNeutral) == DbwMode::kEstop);
  CHECK(StatusBuilder::ToMode(SupervisorState::kArming) == DbwMode::kEstop);
  CHECK(StatusBuilder::ToMode(SupervisorState::kManualRc) == DbwMode::kManualRc);
  CHECK(StatusBuilder::ToMode(SupervisorState::kAutonomous) == DbwMode::kAutonomous);
  // DbwStatus.msg MODE_* (also static_assert-ed in src/uros/dbw_node.cpp)
  CHECK(static_cast<int>(DbwMode::kEstop) == 0);
  CHECK(static_cast<int>(DbwMode::kManualRc) == 1);
  CHECK(static_cast<int>(DbwMode::kAutonomous) == 2);
}

void test_stamp_is_the_as5600_sample_time() {
  TickInputs in;
  in.now_us = 123456789;
  const StatusReport r = StatusBuilder().Build(SupervisorState::kEstopNeutral, 0, Angle(0.0f, true),
                                               Wheel(0.0f, 0), SteerOut{}, in);
  CHECK(r.stamp_us == 123456789);
}

void test_wheel_and_faults_pass_through() {
  const StatusReport r =
      StatusBuilder().Build(SupervisorState::kEstopNeutral, mitt::core::kFaultEncoder,
                            Angle(0.0f, false), Wheel(-0.25f, -77), SteerOut{}, TickInputs{});
  CHECK(r.wheel_speed == -0.25f);
  CHECK(r.drive_ticks == -77);
  CHECK(r.faults == mitt::core::kFaultEncoder);
}

void test_setpoint_is_the_loop_target_while_the_loop_runs() {
  SteerOut st;
  st.loop_on = true;
  st.setpoint_rad = 0.1f;
  StatusReport r = StatusBuilder().Build(SupervisorState::kManualRc, 0, Angle(0.05f, true),
                                         Wheel(0.0f, 0), st, TickInputs{});
  CHECK(r.steering_setpoint == 0.1f);
  CHECK(r.steering_angle == 0.05f);
  st.loop_on = false;  // off: the measured angle, whatever the loop left behind
  r = StatusBuilder().Build(SupervisorState::kManualRc, 0, Angle(0.05f, true), Wheel(0.0f, 0), st,
                            TickInputs{});
  CHECK(r.steering_setpoint == 0.05f);

  // Through DbwLogic on a simulated motor: the rate-limited target leads the wheel.
  LogicRig rig(Vehicle2Like(), mitt::test::SteerLoopGains());
  rig.AttachSteerMotor();
  CHECK(BootAndArm(rig));
  rig.sticks.steer_us = 2000;  // full right
  rig.Run(60);
  CHECK(rig.out.status.steering_setpoint == rig.logic.last_steer().setpoint_rad);
  CHECK(rig.out.status.steering_setpoint <
        rig.out.status.steering_angle - 1.0f * mitt::core::kRadPerDeg);
  rig.Run(1000);
  const float k1_rad = rig.logic.geometry().stick_scale_deg * mitt::core::kRadPerDeg;
  CHECK(fabsf(rig.out.status.steering_setpoint + k1_rad) < 1e-5f);
  rig.estop_high = false;  // ESTOP-NEUTRAL: the loop is off
  rig.Tick();
  CHECK(rig.out.status.steering_setpoint == rig.out.status.steering_angle);
}

// ---- the DbwLogic status without loops (the rig's NoLoopGains) and, unless said, no command ---

void test_status_shows_the_encoder_fault_until_angle_ok() {
  LogicRig rig;  // the transmitter is on, so RC_LOSS is clear
  rig.Boot(kC0, /*pin20_high=*/false);
  rig.angle = Good(kC0 + 10);
  TickOutputs out = rig.Tick();
  CHECK(out.status.mode == DbwMode::kEstop);
  CHECK(out.status.faults == (mitt::core::kFaultEncoder | kFaultSetpointStale));
  for (int i = 0; i < 50; ++i) {
    rig.wheel_ticks = i;
    out = rig.Tick();
  }
  CHECK(out.status.faults == kFaultSetpointStale);  // 240 ms of good samples
  CHECK(out.status.mode == DbwMode::kEstop);
  CHECK(out.status.drive_ticks == 49);
  CHECK(out.status.steering_setpoint == out.status.steering_angle);  // loop off (NoLoopGains)
  CHECK(fabsf(out.status.steering_angle - 10 * (360.0f / 4096.0f) * mitt::core::kRadPerDeg) <
        1e-5f);
  CHECK(out.status.stamp_us == rig.now_us);
}

void test_status_shows_rc_loss_without_frames_and_clears_with_frames() {
  LogicRig rig;
  rig.Boot(kC0, false);
  rig.tx_on = false;
  CHECK((rig.Run(300).status.faults & mitt::core::kFaultRcLoss) != 0);  // none since boot
  rig.tx_on = true;
  CHECK(rig.Run(20).status.faults == kFaultSetpointStale);
  rig.tx_on = false;  // the last frame came at most 7.7 ms before this
  CHECK((rig.Run(85).status.faults & mitt::core::kFaultRcLoss) == 0);
  CHECK((rig.Run(30).status.faults & mitt::core::kFaultRcLoss) != 0);  // 100 ms without a frame
}

void test_status_mode_is_0_while_arming_and_1_in_manual_rc() {
  LogicRig rig;
  rig.Boot(kC0, false);
  rig.sticks.swc_us = mitt::test::kSwcKillUs;
  rig.Run(300);
  rig.estop_high = true;
  rig.Run(1100);
  rig.sticks.swc_us = mitt::test::kSwcManualUs;
  CHECK(rig.RunUntil([](const LogicRig& r) { return r.state() == SupervisorState::kArming; }, 100));
  CHECK(rig.out.status.mode == DbwMode::kEstop);  // ARMING shows as ESTOP (0)
  CHECK(rig.out.status.steering_setpoint == rig.out.status.steering_angle);
  CHECK(
      rig.RunUntil([](const LogicRig& r) { return r.state() == SupervisorState::kManualRc; }, 200));
  CHECK(rig.out.status.mode == DbwMode::kManualRc);
  CHECK(rig.out.status.faults == kFaultSetpointStale);
  CHECK(rig.out.status.steering_setpoint ==
        rig.out.status.steering_angle);  // loop off (NoLoopGains)
}

// 04 §5.4: SETPOINT_STALE = no command received, or none new for 500 ms, whatever the mode;
// it never blocks the arm (Phase 1 drives by RC without a laptop). Without loops (NoLoopGains)
// AT_LIMIT and STALL stay clear, and OVER_CURRENT is never set (04 §5.4, X2).
void test_setpoint_stale_shows_without_commands_and_clears_with_a_stream() {
  LogicRig rig;
  CHECK(BootAndArm(rig));  // armed without any command
  const TickOutputs out = rig.Run(500);
  CHECK(out.status.mode == DbwMode::kManualRc);
  CHECK(out.status.faults == kFaultSetpointStale);
  rig.cmd_on = true;  // the laptop starts its stream: clear from the first new command
  rig.Tick();
  CHECK(rig.out.status.faults == 0);
  CHECK(rig.Run(1000).status.faults == 0);
  CHECK(rig.out.status.mode == DbwMode::kManualRc);  // MANUAL_RC does not read it
  rig.cmd_on = false;  // the stream stops: set again 500 ms after the last new command
  const uint64_t last_cmd_us = rig.last_cmd_us;
  CHECK(rig.RunUntil(
      [](const LogicRig& r) { return (r.out.status.faults & kFaultSetpointStale) != 0; }, 600));
  CHECK(rig.now_us - last_cmd_us >= 500000u);
  CHECK(rig.now_us - last_cmd_us < 500000u + mitt::config::kTickUs);
  CHECK(rig.out.status.mode == DbwMode::kManualRc);  // a stale stream does not stop MANUAL_RC
  rig.tx_on = false;  // and in ESTOP after an RC loss
  const TickOutputs lost = rig.Run(500);
  for (const TickOutputs* o : {&out, &lost}) {
    CHECK((o->status.faults & mitt::core::kFaultAtLimit) == 0);
    CHECK((o->status.faults & mitt::core::kFaultStall) == 0);
    CHECK((o->status.faults & mitt::core::kFaultOverCurrent) == 0);
  }
  CHECK(lost.status.mode == DbwMode::kEstop);
  CHECK(lost.status.faults == (mitt::core::kFaultRcLoss | kFaultSetpointStale));
}

}  // namespace

int main() {
  RUN_TEST(test_setpoint_equals_angle_in_neutral);
  RUN_TEST(test_arming_shows_mode_0_and_setpoint_equals_angle);
  RUN_TEST(test_mode_comes_from_the_supervisor_state);
  RUN_TEST(test_stamp_is_the_as5600_sample_time);
  RUN_TEST(test_wheel_and_faults_pass_through);
  RUN_TEST(test_setpoint_is_the_loop_target_while_the_loop_runs);
  RUN_TEST(test_status_shows_the_encoder_fault_until_angle_ok);
  RUN_TEST(test_status_shows_rc_loss_without_frames_and_clears_with_frames);
  RUN_TEST(test_status_mode_is_0_while_arming_and_1_in_manual_rc);
  RUN_TEST(test_setpoint_stale_shows_without_commands_and_clears_with_a_stream);
  return TestSummary("test_status");
}
