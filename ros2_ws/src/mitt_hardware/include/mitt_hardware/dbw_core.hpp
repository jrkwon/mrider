// Copyright 2026 MRider team contributors
// SPDX-License-Identifier: Apache-2.0
#ifndef MITT_HARDWARE__DBW_CORE_HPP_
#define MITT_HARDWARE__DBW_CORE_HPP_

#include <cstdint>

namespace mitt_hardware
{

// The firmware's measured angle and requested angle must use the SAME basis.
// This is a calibration decision; the DbwStatus message alone does not tell us
// whether the sensor measures the left wheel, right wheel, or virtual centre.
enum class SteeringReference {Center, Left, Right};

struct Config
{
  double wheelbase{0.0};                  // m
  double track_width{0.0};                // m, symmetric front/rear model
  double wheel_radius{0.0};               // m
  double meters_per_tick{0.0};            // measured signed encoder scale
  double max_speed{0.0};                  // m/s, command envelope
  double max_steering_angle{0.0};         // rad, equivalent centre angle
  double status_timeout{0.2};             // s, also enforced by ROS adapter
  double future_tolerance{0.05};          // s, also enforced by ROS adapter
  double steering_pair_tolerance{0.02};   // rad, equivalent centre disagreement
  double max_tick_speed{3.0};             // m/s, feedback plausibility bound
  double rear_speed_tolerance{0.05};      // m/s, individual rear command residual
  double feedback_steering_tolerance{0.02};  // rad beyond calibrated centre limit
  SteeringReference steering_reference{SteeringReference::Center};
  bool allow_reverse{false};
};

// All geometry/calibration must be provided. No inherited encoder PPR or
// vehicle dimensions are assumed. Throws std::invalid_argument on failure.
void validate_config(const Config & config);

struct JointCommand
{
  double left_steer;
  double right_steer;
  double left_rear_velocity;   // rad/s
  double right_rear_velocity;  // rad/s
};

struct VehicleCommand
{
  double steering_angle;  // rad, configured firmware measurement basis
  double speed;           // signed m/s, rear axle centre
};

// Convert the controller's Ackermann pair to one DBW steering/speed request.
// Infeasible inputs throw; silently clamping changes the requested trajectory.
VehicleCommand to_dbw(const JointCommand & command, const Config & config);

struct Feedback
{
  double steering_angle;  // MEASURED angle, never steering_setpoint
  double wheel_speed;     // signed m/s, shared rear encoder
  std::int32_t drive_ticks;
};

struct JointFeedback
{
  double left_steer;
  double right_steer;
  // Both rear joints share these readings: there is only one drive encoder.
  double rear_position;  // rad, relative to the first valid feedback
  double rear_velocity;  // rad/s
  // Passive front wheels have no encoders. These are visualisation estimates
  // integrated from measured vehicle speed, not independent measurements.
  double front_position;
  double front_velocity;
};

class FeedbackTracker
{
public:
  explicit FeedbackTracker(const Config & config);
  JointFeedback update(const Feedback & feedback, double measurement_dt);
  void reset();

private:
  Config config_;
  bool initialized_{false};
  std::int32_t previous_ticks_{0};
  double rear_position_{0.0};
  double front_position_{0.0};
  double previous_speed_{0.0};
};

}  // namespace mitt_hardware
#endif  // MITT_HARDWARE__DBW_CORE_HPP_
