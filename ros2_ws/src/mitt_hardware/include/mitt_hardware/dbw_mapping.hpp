// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// dbw_mapping.hpp -- the arithmetic of mitt_hardware/MittSystem, with no ROS in it, so that
// test/test_dbw_mapping.cpp can check it with plain gtest.
//
//   DbwStatus  -> joint states    (StatusTracker, TickOdometer, joint_states())
//   joint cmds -> DbwCommand      (CommandMapper)
//
// Angles are radians, + = left (REP 103, DbwStatus.msg). The ONE measured steering angle is the
// FRONT RIGHT road wheel (pot on the front right kingpin, firmware vehicle_config.h; 04 §11 V2
// default). Speeds are m/s, + = forward. Geometry must be the numbers the controller has
// (mitt_controllers.yaml after vehicle_config.controllers_for): the conversions here are exact
// inverses of ackermann_steering_controller 2.54.1 only with the same wheelbase, track and radius.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mitt_hardware
{

// DbwStatus.msg FAULT_ENCODER and MODE_AUTONOMOUS. The plugin static_asserts that these equal
// the generated constants.
constexpr uint16_t kFaultEncoder = 1;
constexpr uint8_t kModeAutonomous = 2;

struct Geometry
{
  double wheelbase;     // m, rear axle -> front axle
  double track;         // m, wheel centre to wheel centre (controller: rear_wheel_track)
  double wheel_radius;  // m, controller: rear_wheels_radius
};

inline bool geometry_valid(const Geometry & g)
{
  return std::isfinite(g.wheelbase) && g.wheelbase > 0.0 && std::isfinite(g.track) &&
         g.track > 0.0 && std::isfinite(g.wheel_radius) && g.wheel_radius > 0.0;
}

// ---- steering geometry ---------------------------------------------------------------------
// Ideal Ackermann, centre of rotation on the rear axle line at signed radius R (+ = left):
//   tan(right) = L / (R + w/2),  tan(left) = L / (R - w/2),  tan(phi) = L / R  (phi: bicycle).

// Front LEFT road-wheel angle that goes with a front RIGHT angle: tan(l) = L t / (L - w t).
inline double left_from_right_steer(double right, const Geometry & g)
{
  const double t = std::tan(right);
  return std::atan2(g.wheelbase * t, g.wheelbase - g.track * t);
}

// Bicycle (virtual centre) angle of a front RIGHT angle: tan(phi) = L t / (L - (w/2) t).
// Equals ackermann_steering_controller's own estimate when both joints carry an Ackermann pair.
inline double bicycle_from_right_steer(double right, const Geometry & g)
{
  const double t = std::tan(right);
  return std::atan2(g.wheelbase * t, g.wheelbase - 0.5 * g.track * t);
}

// Front RIGHT angle of a bicycle angle phi: ackermann_steering_controller 2.54.1's own alpha_r,
// atan2(2 L sin(phi), 2 L cos(phi) + w sin(phi)). Inverse of bicycle_from_right_steer.
inline double right_from_bicycle_steer(double phi, const Geometry & g)
{
  return std::atan2(2.0 * g.wheelbase * std::sin(phi),
                    2.0 * g.wheelbase * std::cos(phi) + g.track * std::sin(phi));
}

// ---- status side ---------------------------------------------------------------------------
struct StatusSample
{
  float steering_angle = 0.0F;  // rad, front right wheel, + left
  float wheel_speed = 0.0F;     // m/s, + forward
  int32_t drive_ticks = 0;      // cumulative x4 counts since Teensy boot
  uint8_t mode = 0;             // 0 ESTOP, 1 MANUAL_RC, 2 AUTONOMOUS
  uint16_t faults = 0;
};

inline bool angle_usable(const StatusSample & s)
{
  return (s.faults & kFaultEncoder) == 0 && std::isfinite(s.steering_angle);
}

// Never received counts as stale. Strictly older than the timeout is stale.
inline bool is_stale(bool has_sample, double last_rx_s, double now_s, double timeout_s)
{
  return !has_sample || (now_s - last_rx_s) > timeout_s;
}

// Called from the subscription callback for EVERY sample (about 208 Hz), so that a good angle
// between two reads is not lost. Holds the last usable angle (04 §9.4 interface rule: a sample
// with FAULT_ENCODER set is not used).
class StatusTracker
{
public:
  void on_sample(const StatusSample & s, double rx_s)
  {
    latest_ = s;
    rx_s_ = rx_s;
    has_sample_ = true;
    ++samples_;
    if (angle_usable(s)) {
      good_angle_ = s.steering_angle;
      has_good_angle_ = true;
    } else {
      ++bad_angle_samples_;
    }
  }
  bool has_sample() const {return has_sample_;}
  double rx_s() const {return rx_s_;}
  const StatusSample & latest() const {return latest_;}
  bool has_good_angle() const {return has_good_angle_;}
  double good_angle() const {return has_good_angle_ ? good_angle_ : 0.0;}
  double wheel_speed() const {return std::isfinite(latest_.wheel_speed) ? latest_.wheel_speed : 0.0;}
  uint64_t samples() const {return samples_;}
  uint64_t bad_angle_samples() const {return bad_angle_samples_;}

private:
  StatusSample latest_{};
  double rx_s_ = 0.0;
  bool has_sample_ = false;
  double good_angle_ = 0.0;
  bool has_good_angle_ = false;
  uint64_t samples_ = 0;
  uint64_t bad_angle_samples_ = 0;
};

// int32 difference that survives the counter wrapping.
inline int32_t tick_delta(int32_t now, int32_t before)
{
  return static_cast<int32_t>(static_cast<uint32_t>(now) - static_cast<uint32_t>(before));
}

// Rear wheel joint angle [rad] from drive_ticks. Starts at 0 on the first sample after reset()
// (the controller's odometry differentiates this from 0: a non-zero start is a jump).
// Re-baselines (adds nothing) after a gap longer than gap_s (the status timeout: link loss,
// Teensy reboot resets drive_ticks to 0) and on a step no vehicle can make in the time between
// the two samples.
class TickOdometer
{
public:
  TickOdometer(double meters_per_tick, double wheel_radius, double gap_s, double max_speed)
  : m_per_tick_(meters_per_tick), r_(wheel_radius), gap_s_(gap_s), max_speed_(max_speed) {}

  void reset() {has_base_ = false;}

  // Returns true when this sample re-baselined after a previous one (worth a log line).
  bool update(int32_t ticks, double rx_s)
  {
    if (!has_base_) {
      has_base_ = true;
      last_ticks_ = ticks;
      last_rx_s_ = rx_s;
      return false;
    }
    const double dt = rx_s - last_rx_s_;
    if (dt <= 0.0) {
      return false;  // same sample again (read() runs at 100 Hz, status at ~208 Hz)
    }
    const int32_t d = tick_delta(ticks, last_ticks_);
    last_ticks_ = ticks;
    last_rx_s_ = rx_s;
    const double bound = std::ceil(max_speed_ * dt / m_per_tick_) + 2.0;
    if (dt > gap_s_ || std::fabs(static_cast<double>(d)) > bound) {
      return true;
    }
    position_ += static_cast<double>(d) * m_per_tick_ / r_;
    return false;
  }
  double position() const {return position_;}

private:
  double m_per_tick_, r_, gap_s_, max_speed_;
  bool has_base_ = false;
  int32_t last_ticks_ = 0;
  double last_rx_s_ = 0.0;
  double position_ = 0.0;
};

struct JointStates
{
  double steer_right;  // front_right_steer_joint/position  (measured)
  double steer_left;   // front_left_steer_joint/position   (Ackermann partner of the measured one)
  double rear_pos;     // rear_{right,left}_wheel_joint/position (one encoder, both joints)
  double rear_vel;     // rear_{right,left}_wheel_joint/velocity
  double front_pos;    // front_{right,left}_wheel_joint/position (ESTIMATE, TF only)
  double front_vel;    // front_{right,left}_wheel_joint/velocity (ESTIMATE, omega = v / r)
};

inline JointStates joint_states(
  double steer_right, double rear_pos, double wheel_speed, bool stale, const Geometry & g)
{
  const double v = (stale || !std::isfinite(wheel_speed)) ? 0.0 : wheel_speed;
  const double w = v / g.wheel_radius;
  return {steer_right, left_from_right_steer(steer_right, g), rear_pos, w, rear_pos, w};
}

// ---- command side --------------------------------------------------------------------------
struct CommandLimits
{
  double steer_limit = 0.3927;        // rad, DbwCommand.msg contract clamp [FROZEN]
  double max_speed_forward = 1.0;     // m/s, = firmware kDriveVmaxFwd [POLICY]
  double max_speed_reverse = 0.5;     // m/s, = firmware kDriveVmaxRev [POLICY]
  double zero_speed = 0.01;           // m/s, "the controller asks for 0" [POLICY]
};

struct JointCommands
{
  double steer_right;     // front_right_steer_joint/position
  double steer_left;      // front_left_steer_joint/position (cross-check only)
  double rear_right_vel;  // rear_right_wheel_joint/velocity, rad/s
  double rear_left_vel;   // rear_left_wheel_joint/velocity, rad/s
};

struct DbwCommandValue
{
  double steering_angle;  // rad, front right wheel
  double speed;           // m/s
};

// The front RIGHT wheel angle the controller asks for. Normally its front_right_steer_joint
// command. But while the measured bicycle angle is within 1e-6 rad of 0 (the pot reads exactly 0
// at c0), ackermann_steering_controller 2.54.1 takes a shortcut and commands {phi, phi}: the
// BICYCLE angle on both joints, for a few cycles every time the car starts to turn from straight
// ahead (steering_odometry.cpp get_commands, ACKERMANN branch). Two equal non-zero commands can
// only come from that shortcut (alpha_r == alpha_l only when phi == 0), so convert them back.
inline double right_wheel_command(double steer_right, double steer_left, const Geometry & g)
{
  if (std::isfinite(steer_right) && std::isfinite(steer_left) && steer_right == steer_left &&
      steer_right != 0.0)
  {
    return right_from_bicycle_steer(steer_right, g);
  }
  return steer_right;
}

class CommandMapper
{
public:
  CommandMapper(const Geometry & g, const CommandLimits & lim) : g_(g), lim_(lim) {}

  // on_activate. Starts latched: activating is entering, like a mode change.
  void reset(double measured_steer)
  {
    hold_steer_ = clamp_steer(measured_steer);
    zero_latch_ = true;
  }

  // mode: DbwStatus.mode of the latest fresh sample.
  // measured_steer: the front right angle this plugin reports as state (last good one).
  //
  // Speed 0 is LATCHED while the status is stale (safety.md section 2 row 2) and while the
  // firmware is not in AUTONOMOUS (ESTOP, MANUAL_RC). The latch is released only with fresh
  // status, AUTONOMOUS, and a controller that is not commanding motion: |v| < zero_speed, or no
  // command at all (NaN: never referenced since it was activated, or deactivated). So neither a
  // link that comes back mid-command nor switching SwC to AUTO with the deadman and a stick held,
  // or with a Nav2 goal alive, starts the car by itself; the command has to pass through 0 first
  // (the rule mitt_joy_direct has for its sticks). NaN releases so that a first command after a
  // quiet AUTONOMOUS entry (e.g. a Nav2 goal, which never sends 0 on its own) is followed.
  DbwCommandValue map(const JointCommands & c, bool status_stale, uint8_t mode,
                      double measured_steer)
  {
    const bool autonomous = mode == kModeAutonomous;
    if (status_stale || !autonomous) {
      zero_latch_ = true;
    }
    double speed = 0.0;
    if (std::isfinite(c.rear_right_vel) && std::isfinite(c.rear_left_vel)) {
      speed = 0.5 * (c.rear_right_vel + c.rear_left_vel) * g_.wheel_radius;
    }
    speed = std::clamp(speed, -lim_.max_speed_reverse, lim_.max_speed_forward);
    if (zero_latch_) {
      if (!status_stale && !autonomous) {
        // ESTOP / MANUAL_RC: the firmware is not following us and the RC may move the wheels.
        // Track them, so that AUTONOMOUS starts from where they are, not from an old command.
        hold_steer_ = clamp_steer(measured_steer);
        return {hold_steer_, 0.0};
      }
      if (status_stale || std::fabs(speed) >= lim_.zero_speed) {
        // held where it was when the link went, or where the wheels were on entering AUTONOMOUS
        return {hold_steer_, 0.0};
      }
      zero_latch_ = false;  // released: this cycle already follows the controller (below)
    }
    // No steering command (controller not active yet, never referenced, or deactivated: NaN)
    // -> follow the measured angle, so that the wheels do not move by themselves.
    const double steer = right_wheel_command(c.steer_right, c.steer_left, g_);
    hold_steer_ = clamp_steer(std::isfinite(steer) ? steer : measured_steer);
    return {hold_steer_, speed};
  }
  bool zero_latched() const {return zero_latch_;}

  // True when the left command is not the Ackermann partner of the right one: the controller's
  // wheelbase/track differ from this plugin's (wrong vehicle:= or a stale generated file).
  // Skipped when both are equal (the controller's straight-ahead shortcut) or near the
  // rotate-in-place branch (|phi| = pi/2 when v = 0).
  static bool left_command_inconsistent(const JointCommands & c, const Geometry & g, double tol)
  {
    if (!std::isfinite(c.steer_right) || !std::isfinite(c.steer_left)) {return false;}
    if (c.steer_right == c.steer_left || std::fabs(c.steer_right) > 0.6) {return false;}
    return std::fabs(left_from_right_steer(c.steer_right, g) - c.steer_left) > tol;
  }

private:
  double clamp_steer(double a) const
  {
    return std::clamp(std::isfinite(a) ? a : 0.0, -lim_.steer_limit, lim_.steer_limit);
  }
  Geometry g_;
  CommandLimits lim_;
  double hold_steer_ = 0.0;
  bool zero_latch_ = false;
};

}  // namespace mitt_hardware
