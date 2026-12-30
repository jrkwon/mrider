// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// dbw_mapping.hpp against the INSTALLED controller arithmetic, not a copy of it:
// steering_odometry::SteeringOdometry from libsteering_controllers_library (2.54.1 on
// 2026-12-20), which ackermann_steering_controller calls every cycle. Set up the way that
// controller sets it up for mitt_controllers.yaml (front_steering: true, position_feedback: true,
// open_loop: false, ACKERMANN_CONFIG, rear_wheels_radius / wheelbase / rear_wheel_track):
//
//   this plugin's joint states -> update_from_position()  (what the controller believes)
//   twist -> get_commands() -> CommandMapper -> DbwCommand (what the Teensy is asked)
//
// test_dbw_mapping.cpp re-derives the same formulas by hand; this one fails when the binary
// changes, e.g. after an apt upgrade of ros2_controllers.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "mitt_hardware/dbw_mapping.hpp"
#include "steering_controllers_library/steering_odometry.hpp"

using mitt_hardware::CommandLimits;
using mitt_hardware::CommandMapper;
using mitt_hardware::Geometry;
using steering_odometry::SteeringOdometry;

namespace
{
const Geometry kV2{0.535, 0.44, 0.102};  // vehicle2.yaml, what controllers_for() writes
constexpr uint8_t kAuto = mitt_hardware::kModeAutonomous;
constexpr double kDt = 0.01;  // controller_manager update_rate 100
const double kNaN = std::numeric_limits<double>::quiet_NaN();

SteeringOdometry controller_odometry(const Geometry & g)
{
  SteeringOdometry o(10);  // velocity_rolling_window_size
  // AckermannSteeringController::configure_odometry with front_steering: true
  o.set_wheel_params(g.wheel_radius, g.wheelbase, g.track);
  o.set_odometry_type(steering_odometry::ACKERMANN_CONFIG);
  return o;
}

// `cycles` controller cycles of this plugin's states for a car at `speed` with the front right
// wheel at `measured_right` (AckermannSteeringController::update_odometry, position_feedback).
void feed_states(SteeringOdometry & o, double measured_right, double speed, int cycles)
{
  double rear_pos = 0.0;
  for (int i = 0; i < cycles; ++i) {
    rear_pos += speed / kV2.wheel_radius * kDt;
    const auto js = mitt_hardware::joint_states(measured_right, rear_pos, speed, false, kV2);
    o.update_from_position(js.rear_pos, js.rear_pos, js.steer_right, js.steer_left, kDt);
  }
}
}  // namespace

TEST(ControllerRoundTrip, OdometrySeesTheBicycleAngleOfTheMeasuredRightWheel)
{
  for (double right : {-0.33, -0.2, -0.05, 0.05, 0.2, 0.27}) {
    auto o = controller_odometry(kV2);
    feed_states(o, right, 0.5, 20);
    ASSERT_GT(o.get_linear(), 0.0);
    // angular = linear * tan(steer_pos) / L, steer_pos = the controller's bicycle estimate
    const double phi = mitt_hardware::bicycle_from_right_steer(right, kV2);
    EXPECT_NEAR(o.get_angular() / o.get_linear(), std::tan(phi) / kV2.wheelbase, 1e-9)
      << "right " << right;
  }
}

TEST(ControllerRoundTrip, ItsShortcutAtZeroIsStillThere)
{
  // If this fails, the controller no longer sends {phi, phi} at a measured 0, and
  // right_wheel_command()'s conversion has to be looked at again.
  auto o = controller_odometry(kV2);
  feed_states(o, 0.0, 0.0, 2);
  const auto [traction, steering] = o.get_commands(0.5, 0.4, false, false);
  ASSERT_EQ(steering.size(), 2U);
  EXPECT_DOUBLE_EQ(steering[0], steering[1]);
  EXPECT_NEAR(steering[0], std::atan(0.4 * kV2.wheelbase / 0.5), 1e-12);  // phi, not alpha_r
  ASSERT_EQ(traction.size(), 2U);
}

TEST(ControllerRoundTrip, TwistBecomesTheDbwCommandOfTheRightWheel)
{
  struct Twist {double v, w;};
  const std::vector<Twist> twists = {
    {0.5, 0.3}, {0.5, -0.4}, {0.3, 0.0}, {-0.3, 0.2}, {0.8, 0.9}, {1.4, 0.1}, {-0.8, -0.2}};
  // 0.0 takes the controller's shortcut branch; 1e-7 rad also (|phi| < 1e-6)
  for (double measured : {0.0, 1e-7, 0.1, -0.15, 0.3}) {
    for (const auto & t : twists) {
      auto o = controller_odometry(kV2);
      feed_states(o, measured, 0.0, 2);
      const auto [traction, steering] = o.get_commands(t.v, t.w, false, false);
      CommandMapper m(kV2, CommandLimits{});
      m.reset(measured);
      m.map({kNaN, kNaN, kNaN, kNaN}, false, kAuto, measured);  // released, as after activation
      const auto out =
        m.map({steering[0], steering[1], traction[0], traction[1]}, false, kAuto, measured);
      const double phi = std::atan(t.w * kV2.wheelbase / t.v);  // the twist's bicycle angle
      EXPECT_NEAR(out.steering_angle,
                  std::clamp(mitt_hardware::right_from_bicycle_steer(phi, kV2), -0.3927, 0.3927),
                  1e-9) << "measured " << measured << " v " << t.v << " w " << t.w;
      EXPECT_NEAR(out.speed, std::clamp(t.v, -0.5, 1.0), 1e-9)
        << "measured " << measured << " v " << t.v << " w " << t.w;
    }
  }
}
