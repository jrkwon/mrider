// Copyright 2026 MRider team contributors
// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include "mitt_hardware/dbw_core.hpp"

namespace mitt_hardware
{
namespace
{
Config configuration()
{
  // Synthetic calibration, deliberately different from vehicle 1.
  Config config;
  config.wheelbase = 1.0;
  config.track_width = 1.0;
  config.wheel_radius = 0.1;
  config.meters_per_tick = 0.001;
  config.max_speed = 0.5;
  config.max_steering_angle = 0.25;
  return config;
}

// Radius 5 m, speed 0.4 m/s: wheel radii 4.5 and 5.5 m, hence
// rear wheel linear speeds 0.36 and 0.44 m/s. The front angles follow the
// right triangles with 1 m wheelbase and those lateral radii.
JointCommand left_turn()
{
  return {std::atan(1.0 / 4.5), std::atan(1.0 / 5.5), 3.6, 4.4};
}

TEST(DbwConfiguration, RequiresMeasuredGeometryAndCalibration)
{
  EXPECT_THROW(validate_config(Config{}), std::invalid_argument);
  auto config = configuration();
  config.meters_per_tick = 0.0;
  EXPECT_THROW(validate_config(config), std::invalid_argument);
  config.meters_per_tick = -0.001;
  EXPECT_THROW(validate_config(config), std::invalid_argument);
  config.meters_per_tick = std::numeric_limits<double>::quiet_NaN();
  EXPECT_THROW(validate_config(config), std::invalid_argument);
}

TEST(DbwConfiguration, BoundsTimingAndPlausibilityParameters)
{
  auto config = configuration();
  config.status_timeout = 0.501;
  EXPECT_THROW(validate_config(config), std::invalid_argument);
  config = configuration();
  config.future_tolerance = 0.201;
  EXPECT_THROW(validate_config(config), std::invalid_argument);
  config = configuration();
  config.max_tick_speed = 0.4;
  EXPECT_THROW(validate_config(config), std::invalid_argument);
  config = configuration();
  config.rear_speed_tolerance = 0.6;
  EXPECT_THROW(validate_config(config), std::invalid_argument);
}

TEST(DbwConfiguration, RejectsImpossibleGeometryAndUnknownSteeringReference)
{
  auto config = configuration();
  config.track_width = 10.0;
  EXPECT_THROW(validate_config(config), std::invalid_argument);
  config = configuration();
  config.steering_reference = static_cast<SteeringReference>(999);
  EXPECT_THROW(validate_config(config), std::invalid_argument);
}

TEST(DbwConfiguration, ChecksFirmwareLimitInConfiguredWheelBasis)
{
  auto config = configuration();
  config.max_steering_angle = 0.36;
  EXPECT_NO_THROW(validate_config(config));  // centre fits
  config.steering_reference = SteeringReference::Left;
  EXPECT_THROW(validate_config(config), std::invalid_argument);  // inner wheel does not
  config.steering_reference = SteeringReference::Right;
  EXPECT_THROW(validate_config(config), std::invalid_argument);  // other turn direction
}

TEST(DbwConversion, StraightConvertsRadiansPerSecondToMetersPerSecond)
{
  const auto output = to_dbw({0.0, 0.0, 4.0, 4.0}, configuration());
  EXPECT_DOUBLE_EQ(output.steering_angle, 0.0);
  EXPECT_DOUBLE_EQ(output.speed, 0.4);
}

TEST(DbwConversion, LeftTurnUsesAckermannGeometryNotArithmeticAngleAverage)
{
  const auto input = left_turn();
  const auto output = to_dbw(input, configuration());
  EXPECT_NEAR(output.steering_angle, std::atan(0.2), 1e-12);
  EXPECT_NEAR(output.speed, 0.4, 1e-12);
  EXPECT_GT(input.left_steer, input.right_steer);
  EXPECT_GT(std::abs((input.left_steer + input.right_steer) / 2.0 -
    output.steering_angle), 0.001);
}

TEST(DbwConversion, RightTurnPreservesNegativeSteeringAndOuterWheelOrdering)
{
  const auto left = left_turn();
  const JointCommand right{-left.right_steer, -left.left_steer, 4.4, 3.6};
  const auto output = to_dbw(right, configuration());
  EXPECT_NEAR(output.steering_angle, -std::atan(0.2), 1e-12);
  EXPECT_NEAR(output.speed, 0.4, 1e-12);
}

TEST(DbwConversion, OutputsTheExplicitLeftOrRightFirmwareBasis)
{
  auto config = configuration();
  config.steering_reference = SteeringReference::Left;
  EXPECT_NEAR(to_dbw(left_turn(), config).steering_angle, std::atan(1.0 / 4.5), 1e-12);
  config.steering_reference = SteeringReference::Right;
  EXPECT_NEAR(to_dbw(left_turn(), config).steering_angle, std::atan(1.0 / 5.5), 1e-12);
}

TEST(DbwConversion, RejectsInconsistentLeftAndRightAngles)
{
  EXPECT_THROW(to_dbw({0.2, -0.2, 1.0, 1.0}, configuration()), std::invalid_argument);
  const auto left = left_turn();
  EXPECT_THROW(to_dbw({left.right_steer, left.left_steer, 3.6, 4.4}, configuration()),
    std::invalid_argument);
}

TEST(DbwConversion, RejectsNaNInfinityAndNinetyDegreeSteering)
{
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  EXPECT_THROW(to_dbw({nan, 0.0, 0.0, 0.0}, configuration()), std::invalid_argument);
  EXPECT_THROW(to_dbw({0.0, inf, 0.0, 0.0}, configuration()), std::invalid_argument);
  EXPECT_THROW(to_dbw({0.0, 0.0, nan, 0.0}, configuration()), std::invalid_argument);
  EXPECT_THROW(to_dbw({0.0, 0.0, 0.0, inf}, configuration()), std::invalid_argument);
  EXPECT_THROW(to_dbw({std::acos(0.0), 0.0, 0.0, 0.0}, configuration()),
    std::invalid_argument);
}

TEST(DbwConversion, RejectsOverLimitInsteadOfClamping)
{
  const double curvature = std::tan(0.26);
  const JointCommand input{std::atan(curvature / (1.0 - 0.5 * curvature)),
    std::atan(curvature / (1.0 + 0.5 * curvature)), 0.0, 0.0};
  EXPECT_THROW(to_dbw(input, configuration()), std::invalid_argument);
  EXPECT_THROW(to_dbw({0.0, 0.0, 5.01, 5.01}, configuration()), std::invalid_argument);
}

TEST(DbwConversion, StopsInvalidRearPairEvenWhenAverageIsZero)
{
  EXPECT_THROW(to_dbw({0.0, 0.0, -1.0, 1.0}, configuration()), std::invalid_argument);
  EXPECT_THROW(to_dbw({0.0, 0.0, 1.0, 5.0}, configuration()), std::invalid_argument);
}

TEST(DbwConversion, RejectsWrongRearSpeedDifferentialForTurn)
{
  auto input = left_turn();
  input.left_rear_velocity = 4.4;
  input.right_rear_velocity = 3.6;
  EXPECT_THROW(to_dbw(input, configuration()), std::invalid_argument);
}

TEST(DbwConversion, ReverseRequiresExplicitOptIn)
{
  EXPECT_THROW(to_dbw({0.0, 0.0, -3.0, -3.0}, configuration()), std::invalid_argument);
  auto config = configuration();
  config.allow_reverse = true;
  EXPECT_NEAR(to_dbw({0.0, 0.0, -3.0, -3.0}, config).speed, -0.3, 1e-12);
  auto input = left_turn();
  input.left_rear_velocity *= -1.0;
  input.right_rear_velocity *= -1.0;
  const auto output = to_dbw(input, config);
  EXPECT_NEAR(output.steering_angle, std::atan(0.2), 1e-12);
  EXPECT_NEAR(output.speed, -0.4, 1e-12);
}

TEST(DbwFeedback, FirstValidMessageAnchorsRelativeWheelPosition)
{
  FeedbackTracker tracker(configuration());
  const auto state = tracker.update({0.0, 0.2, 123456}, 0.0);
  EXPECT_DOUBLE_EQ(state.rear_position, 0.0);
  EXPECT_DOUBLE_EQ(state.front_position, 0.0);
  EXPECT_DOUBLE_EQ(state.rear_velocity, 2.0);
  EXPECT_DOUBLE_EQ(state.front_velocity, 2.0);
}

TEST(DbwFeedback, MeasuredCenterAngleExpandsToDifferentSteeringJoints)
{
  FeedbackTracker tracker(configuration());
  const auto state = tracker.update({std::atan(0.2), 0.0, 0}, 0.0);
  EXPECT_NEAR(state.left_steer, std::atan(1.0 / 4.5), 1e-12);
  EXPECT_NEAR(state.right_steer, std::atan(1.0 / 5.5), 1e-12);
}

TEST(DbwFeedback, LeftSensorAngleRecoversCenterGeometry)
{
  auto config = configuration();
  config.steering_reference = SteeringReference::Left;
  FeedbackTracker tracker(config);
  const auto state = tracker.update({std::atan(1.0 / 4.5), 0.0, 0}, 0.0);
  EXPECT_NEAR(state.left_steer, std::atan(1.0 / 4.5), 1e-12);
  EXPECT_NEAR(state.right_steer, std::atan(1.0 / 5.5), 1e-12);
}

TEST(DbwFeedback, RightSensorAngleRecoversCenterGeometry)
{
  auto config = configuration();
  config.steering_reference = SteeringReference::Right;
  FeedbackTracker tracker(config);
  const auto state = tracker.update({-std::atan(1.0 / 4.5), 0.0, 0}, 0.0);
  EXPECT_NEAR(state.left_steer, -std::atan(1.0 / 5.5), 1e-12);
  EXPECT_NEAR(state.right_steer, -std::atan(1.0 / 4.5), 1e-12);
}

TEST(DbwFeedback, RearPositionUsesTicksAndPassiveFrontUsesMeasuredSpeed)
{
  FeedbackTracker tracker(configuration());
  tracker.update({0.0, 0.1, 1000}, 0.0);
  const auto state = tracker.update({0.0, 0.1, 1020}, 0.1);
  // 20 measured ticks -> 0.02 m -> 0.2 rad. Speed-based estimate -> 0.1 rad.
  EXPECT_NEAR(state.rear_position, 0.2, 1e-12);
  EXPECT_NEAR(state.front_position, 0.1, 1e-12);
  EXPECT_DOUBLE_EQ(state.rear_velocity, 1.0);
}

TEST(DbwFeedback, PassiveFrontPositionUsesTrapezoidalMeasuredSpeed)
{
  FeedbackTracker tracker(configuration());
  tracker.update({0.0, 0.0, 0}, 0.0);
  const auto state = tracker.update({0.0, 0.2, 10}, 0.1);
  EXPECT_NEAR(state.front_position, 0.1, 1e-12);
  EXPECT_DOUBLE_EQ(state.front_velocity, 2.0);
}

TEST(DbwFeedback, MeasuresReverseMotionEvenWhenReverseCommandIsDisabled)
{
  FeedbackTracker tracker(configuration());
  tracker.update({0.0, -0.1, 1000}, 0.0);
  const auto state = tracker.update({0.0, -0.1, 990}, 0.1);
  EXPECT_NEAR(state.rear_position, -0.1, 1e-12);
  EXPECT_NEAR(state.front_position, -0.1, 1e-12);
  EXPECT_DOUBLE_EQ(state.rear_velocity, -1.0);
}

TEST(DbwFeedback, HandlesForwardInt32WrapWithoutSignedOverflow)
{
  FeedbackTracker tracker(configuration());
  tracker.update({0.0, 0.1, std::numeric_limits<std::int32_t>::max() - 4}, 0.0);
  const auto state = tracker.update(
    {0.0, 0.1, std::numeric_limits<std::int32_t>::min() + 5}, 0.1);
  EXPECT_NEAR(state.rear_position, 0.1, 1e-12);
}

TEST(DbwFeedback, HandlesReverseInt32WrapWithoutSignedOverflow)
{
  FeedbackTracker tracker(configuration());
  tracker.update({0.0, -0.1, std::numeric_limits<std::int32_t>::min() + 5}, 0.0);
  const auto state = tracker.update(
    {0.0, -0.1, std::numeric_limits<std::int32_t>::max() - 4}, 0.1);
  EXPECT_NEAR(state.rear_position, -0.1, 1e-12);
}

TEST(DbwFeedback, RejectsEncoderResetAndKeepsLastValidBaseline)
{
  FeedbackTracker tracker(configuration());
  tracker.update({0.0, 0.1, 100000}, 0.0);
  EXPECT_THROW(tracker.update({0.0, 0.1, 0}, 0.02), std::invalid_argument);
  const auto state = tracker.update({0.0, 0.1, 100002}, 0.02);
  EXPECT_NEAR(state.rear_position, 0.02, 1e-12);
}

TEST(DbwFeedback, RejectsStaleZeroNegativeOrNonfiniteInterval)
{
  FeedbackTracker tracker(configuration());
  tracker.update({0.0, 0.1, 1}, 0.0);
  for (const double dt : {0.0, -0.01, 0.21, std::numeric_limits<double>::infinity()}) {
    EXPECT_THROW(tracker.update({0.0, 0.1, 2}, dt), std::invalid_argument);
  }
}

TEST(DbwFeedback, RejectsNonfiniteOrPhysicallyImplausibleMeasurements)
{
  FeedbackTracker tracker(configuration());
  const double nan = std::numeric_limits<double>::quiet_NaN();
  EXPECT_THROW(tracker.update({nan, 0.0, 0}, 0.0), std::invalid_argument);
  EXPECT_THROW(tracker.update({0.0, nan, 0}, 0.0), std::invalid_argument);
  EXPECT_THROW(tracker.update({0.0, 3.1, 0}, 0.0), std::invalid_argument);
  EXPECT_THROW(tracker.update({0.28, 0.0, 0}, 0.0), std::invalid_argument);
}

TEST(DbwFeedback, ResetEstablishesNewMeasuredPositionOrigin)
{
  FeedbackTracker tracker(configuration());
  tracker.update({0.0, 0.1, 1000}, 0.0);
  tracker.update({0.0, 0.1, 1010}, 0.1);
  tracker.reset();
  const auto state = tracker.update({0.0, 0.0, 5}, 0.0);
  EXPECT_DOUBLE_EQ(state.rear_position, 0.0);
  EXPECT_DOUBLE_EQ(state.front_position, 0.0);
}

TEST(DbwFeedback, RejectsVelocityConversionOverflowFromBadRadius)
{
  auto config = configuration();
  config.wheel_radius = std::numeric_limits<double>::min() / 100.0;
  FeedbackTracker tracker(config);
  EXPECT_THROW(tracker.update({0.0, 1.0, 0}, 0.0), std::invalid_argument);
}

}  // namespace
}  // namespace mitt_hardware
