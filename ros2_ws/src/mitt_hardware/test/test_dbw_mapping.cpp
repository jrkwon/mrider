// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Pure tests of include/mitt_hardware/dbw_mapping.hpp. The controller side is re-derived here
// from ros2_controllers 2.54.1 (steering_odometry.cpp get_commands() ACKERMANN branch and
// update_from_velocity() with two steer joints), so a change of controller version that changes
// that arithmetic shows up as a failing test, not as a car that turns the wrong amount.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

#include "mitt_hardware/dbw_mapping.hpp"

using mitt_hardware::CommandLimits;
using mitt_hardware::CommandMapper;
using mitt_hardware::Geometry;
using mitt_hardware::JointCommands;
using mitt_hardware::StatusSample;
using mitt_hardware::StatusTracker;
using mitt_hardware::TickOdometer;

namespace
{
constexpr double kPi = 3.14159265358979323846;
double deg(double r) {return r * 180.0 / kPi;}
double rad(double d) {return d * kPi / 180.0;}
const double kNaN = std::numeric_limits<double>::quiet_NaN();

// Vehicle 2, mitt_description/config/vehicles/vehicle2.yaml (what controllers_for() writes).
const Geometry kV2{0.535, 0.44, 0.102};
const double kMpt = 0.643 / 36.0;  // config/calibration/odom.yaml placeholder
constexpr uint8_t kEstop = 0, kManual = 1, kAuto = mitt_hardware::kModeAutonomous;

// Joint commands of the controller's normal branch: front right angle, its Ackermann partner.
JointCommands pair(double right, double wr, double wl)
{
  return {right, mitt_hardware::left_from_right_steer(right, kV2), wr, wl};
}

// A mapper as on_activate leaves it, then one quiet AUTONOMOUS cycle (no command): released.
CommandMapper released(double measured = 0.0)
{
  CommandMapper m(kV2, CommandLimits{});
  m.reset(measured);
  m.map({kNaN, kNaN, kNaN, kNaN}, false, kAuto, measured);
  return m;
}

// ackermann_steering_controller 2.54.1: steering commands {alpha_r, alpha_l} from phi.
std::pair<double, double> controller_steer(double phi, const Geometry & g)
{
  const double n = 2 * g.wheelbase * std::sin(phi);
  const double d1 = 2 * g.wheelbase * std::cos(phi);
  const double d2 = g.track * std::sin(phi);
  return {std::atan2(n, d1 + d2), std::atan2(n, d1 - d2)};
}
// ... and traction commands {Wr, Wl} for v with the measured bicycle angle phi_ik.
std::pair<double, double> controller_traction(double v, double phi_ik, const Geometry & g)
{
  const double ws = v / g.wheel_radius;
  if (std::fabs(phi_ik) < 1e-6) {return {ws, ws};}
  const double r = g.wheelbase / std::tan(phi_ik);
  return {ws * (r + g.track * 0.5) / r, ws * (r - g.track * 0.5) / r};
}
// ... and its odometry estimate of phi from the two steer joint states.
double controller_phi(double right, double left, const Geometry & g)
{
  const double l = g.wheelbase;
  const double pr = std::atan(l * std::tan(right) / (l - g.track / 2 * std::tan(right)));
  const double pl = std::atan(l * std::tan(left) / (l + g.track / 2 * std::tan(left)));
  return 0.5 * (pr + pl);
}
}  // namespace

// ---- steering geometry ---------------------------------------------------------------------
TEST(Steering, ZeroIsZero)
{
  EXPECT_DOUBLE_EQ(mitt_hardware::left_from_right_steer(0.0, kV2), 0.0);
  EXPECT_DOUBLE_EQ(mitt_hardware::bicycle_from_right_steer(0.0, kV2), 0.0);
}

TEST(Steering, LeftIsTheAckermannPartnerTheControllerCommands)
{
  for (double phi = -0.6; phi <= 0.6; phi += 0.01) {
    const auto [ar, al] = controller_steer(phi, kV2);
    EXPECT_NEAR(mitt_hardware::left_from_right_steer(ar, kV2), al, 1e-9) << "phi " << phi;
  }
}

TEST(Steering, ControllerOdometryRecoversTheBicycleAngle)
{
  for (double right = -0.45; right <= 0.35; right += 0.01) {
    const double left = mitt_hardware::left_from_right_steer(right, kV2);
    EXPECT_NEAR(controller_phi(right, left, kV2),
                mitt_hardware::bicycle_from_right_steer(right, kV2), 1e-9);
  }
}

TEST(Steering, Vehicle2Numbers)
{
  // full left lock, front right wheel 15.52 deg (outer): left 19.79, bicycle 17.41
  EXPECT_NEAR(deg(mitt_hardware::left_from_right_steer(rad(15.52), kV2)), 19.794, 0.005);
  EXPECT_NEAR(deg(mitt_hardware::bicycle_from_right_steer(rad(15.52), kV2)), 17.406, 0.005);
  // full right lock, front right wheel -20.46 deg (inner): left -15.93
  EXPECT_NEAR(deg(mitt_hardware::left_from_right_steer(rad(-20.46), kV2)), -15.933, 0.005);
  // reporting left == right would make the controller see 15.70 deg, ~10 % less curvature
  EXPECT_NEAR(deg(controller_phi(rad(15.52), rad(15.52), kV2)), 15.701, 0.005);
}

TEST(Steering, RightFromBicycleIsTheControllersAlphaR)
{
  for (double phi = -0.6; phi <= 0.6; phi += 0.01) {
    EXPECT_NEAR(mitt_hardware::right_from_bicycle_steer(phi, kV2), controller_steer(phi, kV2).first,
                1e-12) << "phi " << phi;
    EXPECT_NEAR(mitt_hardware::bicycle_from_right_steer(
                  mitt_hardware::right_from_bicycle_steer(phi, kV2), kV2), phi, 1e-12);
  }
}

TEST(Steering, InnerWheelTurnsMore)
{
  EXPECT_GT(mitt_hardware::left_from_right_steer(0.2, kV2), 0.2);    // left turn: left is inner
  EXPECT_GT(mitt_hardware::left_from_right_steer(-0.2, kV2), -0.2);  // right turn: left is outer
}

// ---- drive ticks ---------------------------------------------------------------------------
TEST(Ticks, DeltaSurvivesWrap)
{
  EXPECT_EQ(mitt_hardware::tick_delta(INT32_MIN + 5, INT32_MAX - 4), 10);
  EXPECT_EQ(mitt_hardware::tick_delta(INT32_MAX - 4, INT32_MIN + 5), -10);
  EXPECT_EQ(mitt_hardware::tick_delta(-3, 2), -5);
}

TEST(Ticks, FirstSampleIsZeroWhateverTheCounter)
{
  TickOdometer o(kMpt, kV2.wheel_radius, 0.25, 3.0);
  EXPECT_FALSE(o.update(5000, 1.0));
  EXPECT_DOUBLE_EQ(o.position(), 0.0);
}

TEST(Ticks, OneWheelTurnIsCircumferenceOverRadius)
{
  TickOdometer o(kMpt, kV2.wheel_radius, 0.25, 3.0);
  o.update(100, 1.0);
  for (int i = 1; i <= 36; ++i) {o.update(100 + i, 1.0 + 0.01 * i);}
  EXPECT_NEAR(o.position(), 0.643 / 0.102, 1e-9);
  o.update(100, 1.0 + 0.01 * 37);  // 36 back in 10 ms: implausible -> rebase, no change
  EXPECT_NEAR(o.position(), 0.643 / 0.102, 1e-9);
}

TEST(Ticks, ReverseCountsDown)
{
  TickOdometer o(kMpt, kV2.wheel_radius, 0.25, 3.0);
  o.update(0, 1.0);
  o.update(-2, 1.02);
  EXPECT_NEAR(o.position(), -2 * kMpt / kV2.wheel_radius, 1e-12);
}

TEST(Ticks, GapRebaselines)
{
  TickOdometer o(kMpt, kV2.wheel_radius, 0.25, 3.0);
  o.update(1000, 1.0);
  EXPECT_TRUE(o.update(0, 4.0));  // Teensy rebooted during a 3 s silence
  EXPECT_DOUBLE_EQ(o.position(), 0.0);
  o.update(3, 4.01);
  EXPECT_NEAR(o.position(), 3 * kMpt / kV2.wheel_radius, 1e-12);
}

TEST(Ticks, SameSampleTwiceAddsNothing)
{
  TickOdometer o(kMpt, kV2.wheel_radius, 0.25, 3.0);
  o.update(0, 1.0);
  o.update(2, 1.01);
  o.update(2, 1.01);
  EXPECT_NEAR(o.position(), 2 * kMpt / kV2.wheel_radius, 1e-12);
}

// ---- status --------------------------------------------------------------------------------
TEST(Status, FaultEncoderHoldsLastGoodAngle)
{
  StatusTracker t;
  EXPECT_FALSE(t.has_good_angle());
  EXPECT_DOUBLE_EQ(t.good_angle(), 0.0);
  StatusSample s;
  s.steering_angle = 0.1F;
  t.on_sample(s, 1.0);
  s.steering_angle = 0.3F;
  s.faults = mitt_hardware::kFaultEncoder;
  t.on_sample(s, 1.005);
  EXPECT_NEAR(t.good_angle(), 0.1, 1e-6);
  s.faults = 4;  // FAULT_AT_LIMIT alone does not make the angle unusable
  t.on_sample(s, 1.01);
  EXPECT_NEAR(t.good_angle(), 0.3, 1e-6);
  s.faults = 0;
  s.steering_angle = std::numeric_limits<float>::quiet_NaN();
  t.on_sample(s, 1.015);
  EXPECT_NEAR(t.good_angle(), 0.3, 1e-6);
  EXPECT_EQ(t.bad_angle_samples(), 2U);
}

TEST(Status, NonFiniteWheelSpeedIsZero)
{
  StatusTracker t;
  StatusSample s;
  s.wheel_speed = std::numeric_limits<float>::infinity();
  t.on_sample(s, 1.0);
  EXPECT_DOUBLE_EQ(t.wheel_speed(), 0.0);
}

TEST(Status, Staleness)
{
  EXPECT_TRUE(mitt_hardware::is_stale(false, 0.0, 0.0, 0.25));
  EXPECT_FALSE(mitt_hardware::is_stale(true, 1.0, 1.25, 0.25));
  EXPECT_TRUE(mitt_hardware::is_stale(true, 1.0, 1.2501, 0.25));
}

TEST(Status, JointStates)
{
  const auto s = mitt_hardware::joint_states(rad(15.52), 2.0, 0.5, false, kV2);
  EXPECT_NEAR(deg(s.steer_left), 19.794, 0.005);
  EXPECT_DOUBLE_EQ(s.rear_pos, 2.0);
  EXPECT_DOUBLE_EQ(s.front_pos, 2.0);
  EXPECT_NEAR(s.rear_vel, 0.5 / 0.102, 1e-12);
  EXPECT_DOUBLE_EQ(s.front_vel, s.rear_vel);
  const auto st = mitt_hardware::joint_states(0.0, 2.0, 0.5, true, kV2);
  EXPECT_DOUBLE_EQ(st.rear_vel, 0.0);
  EXPECT_DOUBLE_EQ(st.rear_pos, 2.0);
}

// ---- commands ------------------------------------------------------------------------------
TEST(Command, SteeringIsTheFrontRightJointCommand)
{
  auto m = released();
  const auto [ar, al] = controller_steer(0.2, kV2);
  const auto out = m.map({ar, al, 0.0, 0.0}, false, kAuto, 0.0);
  EXPECT_DOUBLE_EQ(out.steering_angle, ar);
}

TEST(Command, SpeedRecoversTheTwistLinearX)
{
  auto m = released();
  for (double v : {-0.4, -0.1, 0.0, 0.3, 0.6, 1.0}) {
    for (double phi_ik : {0.0, 0.15, -0.3}) {
      const auto [wr, wl] = controller_traction(v, phi_ik, kV2);
      EXPECT_NEAR(m.map({0.0, 0.0, wr, wl}, false, kAuto, 0.0).speed, v, 1e-12) << v << " " << phi_ik;
    }
  }
}

TEST(Command, ClampsToContractAndSpeedCaps)
{
  auto m = released();
  // v = 0, w != 0: the controller commands phi = +-pi/2 -> alpha_r = 67.6 deg
  const auto [ar, al] = controller_steer(kPi / 2, kV2);
  EXPECT_NEAR(deg(ar), 67.647, 0.01);
  EXPECT_DOUBLE_EQ(m.map({ar, al, 0.0, 0.0}, false, kAuto, 0.0).steering_angle, 0.3927);
  EXPECT_DOUBLE_EQ(m.map({-ar, -al, 0.0, 0.0}, false, kAuto, 0.0).steering_angle, -0.3927);
  EXPECT_DOUBLE_EQ(m.map({0.0, 0.0, 20.0, 20.0}, false, kAuto, 0.0).speed, 1.0);
  EXPECT_DOUBLE_EQ(m.map({0.0, 0.0, -20.0, -20.0}, false, kAuto, 0.0).speed, -0.5);
}

TEST(Command, NaNSteeringFollowsMeasuredNaNSpeedIsZero)
{
  CommandMapper m(kV2, CommandLimits{});
  m.reset(0.05);
  EXPECT_TRUE(m.zero_latched());  // activating is entering
  auto out = m.map({kNaN, kNaN, kNaN, kNaN}, false, kAuto, 0.05);  // controller not writing yet
  EXPECT_FALSE(m.zero_latched());  // nobody commands motion: released
  EXPECT_DOUBLE_EQ(out.steering_angle, 0.05);
  EXPECT_DOUBLE_EQ(out.speed, 0.0);
  out = m.map({kNaN, kNaN, kNaN, kNaN}, false, kAuto, -0.2);  // RC moved the wheels meanwhile
  EXPECT_DOUBLE_EQ(out.steering_angle, -0.2);
  out = m.map({kNaN, kNaN, kNaN, kNaN}, false, kAuto, 1.0);   // measured beyond the contract
  EXPECT_DOUBLE_EQ(out.steering_angle, 0.3927);
  out = m.map(pair(0.1, 3.0, kNaN), false, kAuto, 0.0);
  EXPECT_DOUBLE_EQ(out.steering_angle, 0.1);
  EXPECT_DOUBLE_EQ(out.speed, 0.0);
  out = m.map(pair(0.1, 3.0, 3.0), false, kAuto, 0.0);
  EXPECT_NEAR(out.speed, 3.0 * 0.102, 1e-12);
}

TEST(Command, StaleStatusForcesZeroUntilTheControllerAsksForZero)
{
  auto m = released();
  EXPECT_NEAR(m.map(pair(0.2, 4.0, 4.0), false, kAuto, 0.0).speed, 0.408, 1e-9);
  auto out = m.map(pair(-0.3, 4.0, 4.0), true, kAuto, 0.0);  // link gone
  EXPECT_DOUBLE_EQ(out.speed, 0.0);
  EXPECT_DOUBLE_EQ(out.steering_angle, 0.2);  // held where it was
  out = m.map(pair(-0.3, 4.0, 4.0), false, kAuto, 0.0);   // link back, stick still forward
  EXPECT_DOUBLE_EQ(out.speed, 0.0);
  EXPECT_TRUE(m.zero_latched());
  out = m.map(pair(-0.3, 0.0, 0.0), true, kAuto, 0.0);    // asks for 0, link still gone: held
  EXPECT_TRUE(m.zero_latched());
  EXPECT_DOUBLE_EQ(out.steering_angle, 0.2);
  out = m.map(pair(-0.3, 0.0, 0.0), false, kAuto, 0.0);   // asks for 0, link back: released now,
  EXPECT_FALSE(m.zero_latched());                    // and this cycle follows the controller
  EXPECT_DOUBLE_EQ(out.steering_angle, -0.3);
  EXPECT_DOUBLE_EQ(out.speed, 0.0);
  EXPECT_NEAR(m.map({0.0, 0.0, 4.0, 4.0}, false, kAuto, 0.0).speed, 0.408, 1e-9);
}

TEST(Command, ShortcutBicycleAngleBecomesTheRightWheelAngle)
{
  // Measured bicycle angle 0 (pot at c0): the controller commands {phi, phi}, the BICYCLE angle.
  auto m = released();
  const double phi = 0.3;
  const auto out = m.map({phi, phi, 4.0, 4.0}, false, kAuto, 0.0);
  EXPECT_NEAR(out.steering_angle, controller_steer(phi, kV2).first, 1e-12);
  EXPECT_NEAR(deg(phi - out.steering_angle), 1.843, 0.005);  // the oversteer this removes
  EXPECT_NEAR(out.speed, 0.408, 1e-12);
  // the other side, and the rotate-in-place phi = pi/2 (v = 0, w != 0): still clamped
  EXPECT_NEAR(m.map({-phi, -phi, 0.0, 0.0}, false, kAuto, 0.0).steering_angle,
              controller_steer(-phi, kV2).first, 1e-12);
  EXPECT_DOUBLE_EQ(m.map({kPi / 2, kPi / 2, 0.0, 0.0}, false, kAuto, 0.0).steering_angle, 0.3927);
  // straight ahead and an Ackermann pair are passed as they are
  EXPECT_DOUBLE_EQ(m.map({0.0, 0.0, 4.0, 4.0}, false, kAuto, 0.0).steering_angle, 0.0);
  const auto [ar, al] = controller_steer(phi, kV2);
  EXPECT_DOUBLE_EQ(m.map({ar, al, 4.0, 4.0}, false, kAuto, 0.0).steering_angle, ar);
}

TEST(Command, OutsideAutonomousZeroIsLatchedUntilTheControllerAsksForZero)
{
  auto m = released();
  EXPECT_NEAR(m.map(pair(0.2, 4.0, 4.0), false, kAuto, 0.0).speed, 0.408, 1e-9);
  // SwC to MANUAL_RC, deadman and stick still held: speed 0, steering follows the wheels (RC)
  auto out = m.map(pair(0.2, 4.0, 4.0), false, kManual, -0.1);
  EXPECT_DOUBLE_EQ(out.speed, 0.0);
  EXPECT_DOUBLE_EQ(out.steering_angle, -0.1);
  EXPECT_TRUE(m.zero_latched());
  out = m.map(pair(0.2, 0.0, 0.0), false, kManual, -0.15);  // asks for 0, still MANUAL: latched
  EXPECT_TRUE(m.zero_latched());
  EXPECT_DOUBLE_EQ(out.steering_angle, -0.15);
  // back to AUTO with the stick held: nothing moves, steering stays where the wheels were
  out = m.map(pair(0.25, 4.0, 4.0), false, kAuto, -0.12);
  EXPECT_DOUBLE_EQ(out.speed, 0.0);
  EXPECT_DOUBLE_EQ(out.steering_angle, -0.15);
  EXPECT_TRUE(m.zero_latched());
  out = m.map(pair(0.25, 4.0, 4.0), false, kAuto, -0.05);  // still held, AUTO: still held
  EXPECT_DOUBLE_EQ(out.steering_angle, -0.15);
  EXPECT_DOUBLE_EQ(out.speed, 0.0);
  // the stick passes the centre: released, and that cycle follows the controller
  out = m.map({0.0, 0.0, 0.0, 0.0}, false, kAuto, -0.05);
  EXPECT_FALSE(m.zero_latched());
  EXPECT_DOUBLE_EQ(out.steering_angle, 0.0);
  EXPECT_NEAR(m.map({0.0, 0.0, 4.0, 4.0}, false, kAuto, 0.0).speed, 0.408, 1e-9);
  // ESTOP latches the same way, and so does any mode the plugin does not know
  for (uint8_t mode : {kEstop, static_cast<uint8_t>(7)}) {
    EXPECT_DOUBLE_EQ(m.map({0.0, 0.0, 4.0, 4.0}, false, mode, 0.0).speed, 0.0);
    EXPECT_DOUBLE_EQ(m.map({0.0, 0.0, 4.0, 4.0}, false, kAuto, 0.0).speed, 0.0);
    m.map({0.0, 0.0, 0.0, 0.0}, false, kAuto, 0.0);
    EXPECT_FALSE(m.zero_latched());
  }
}

TEST(Command, EnteringAutonomousWithNobodyCommandingFollowsTheNextCommand)
{
  // e.g. MANUAL -> AUTO with the controller never referenced, then a Nav2 goal: Nav2 never
  // sends 0 by itself, so "no command" (NaN) has to release the latch.
  CommandMapper m(kV2, CommandLimits{});
  m.reset(0.0);
  m.map({kNaN, kNaN, kNaN, kNaN}, false, kManual, 0.0);
  EXPECT_TRUE(m.zero_latched());
  m.map({kNaN, kNaN, kNaN, kNaN}, false, kAuto, 0.0);
  EXPECT_FALSE(m.zero_latched());
  EXPECT_NEAR(m.map(pair(0.1, 2.0, 2.0), false, kAuto, 0.0).speed, 0.204, 1e-9);
}

TEST(Command, GeometryCrossCheck)
{
  const auto [ar, al] = controller_steer(0.25, kV2);
  EXPECT_FALSE(CommandMapper::left_command_inconsistent({ar, al, 0, 0}, kV2, 1e-3));
  const Geometry estimates{0.63, 0.46, 0.09};  // a controller left on the committed estimates
  const auto [er, el] = controller_steer(0.25, estimates);
  EXPECT_TRUE(CommandMapper::left_command_inconsistent({er, el, 0, 0}, kV2, 1e-3));
  EXPECT_FALSE(CommandMapper::left_command_inconsistent({0.3, 0.3, 0, 0}, kV2, 1e-3));
}
