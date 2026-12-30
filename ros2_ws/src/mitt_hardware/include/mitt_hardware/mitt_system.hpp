// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// mitt_hardware/MittSystem -- the ros2_control plugin of the real vehicle (ADR-SW3, ADR-SW4):
// the one thing that differs from the twin (gz_ros2_control/GazeboSimSystem).
//   read():  /mitt/dbw/status (mitt_msgs/DbwStatus, best-effort, ~208 Hz) -> joint states
//   write(): joint commands -> /mitt/dbw/command (mitt_msgs/DbwCommand, every cycle = 100 Hz),
//            unless another node publishes there too (then it stays silent until re-activated)
// The arithmetic is in dbw_mapping.hpp (no ROS, unit-tested).

#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "hardware_interface/system_interface.hpp"
#include "mitt_hardware/dbw_mapping.hpp"
#include "mitt_msgs/msg/dbw_command.hpp"
#include "mitt_msgs/msg/dbw_status.hpp"
#include "rclcpp/rclcpp.hpp"

namespace mitt_hardware
{

class MittSystem : public hardware_interface::SystemInterface
{
public:
  MittSystem() = default;
  ~MittSystem() override;

  hardware_interface::CallbackReturn on_init(const hardware_interface::HardwareInfo & info) override;
  hardware_interface::CallbackReturn on_configure(const rclcpp_lifecycle::State & previous) override;
  hardware_interface::CallbackReturn on_cleanup(const rclcpp_lifecycle::State & previous) override;
  hardware_interface::CallbackReturn on_activate(const rclcpp_lifecycle::State & previous) override;
  hardware_interface::CallbackReturn on_deactivate(const rclcpp_lifecycle::State & previous) override;
  hardware_interface::CallbackReturn on_shutdown(const rclcpp_lifecycle::State & previous) override;
  hardware_interface::CallbackReturn on_error(const rclcpp_lifecycle::State & previous) override;

  std::vector<hardware_interface::StateInterface> export_state_interfaces() override;
  std::vector<hardware_interface::CommandInterface> export_command_interfaces() override;

  hardware_interface::return_type read(const rclcpp::Time & time, const rclcpp::Duration & period) override;
  hardware_interface::return_type write(const rclcpp::Time & time, const rclcpp::Duration & period) override;

private:
  // Storage slots. The URDF must declare exactly these (on_init checks).
  enum State : size_t
  {
    kSteerRightPos, kSteerLeftPos,
    kRearRightPos, kRearRightVel, kRearLeftPos, kRearLeftVel,
    kFrontRightPos, kFrontRightVel, kFrontLeftPos, kFrontLeftVel,
    kNumStates
  };
  enum Command : size_t {kCmdSteerRight, kCmdSteerLeft, kCmdRearRight, kCmdRearLeft, kNumCommands};

  static double steady_s();
  void on_status(const mitt_msgs::msg::DbwStatus & msg);
  void stop_node();
  void publish(const rclcpp::Time & stamp, const DbwCommandValue & cmd);
  void check_command_publishers();

  // parameters (URDF <hardware><param>)
  Geometry geom_{};
  CommandLimits limits_{};
  double meters_per_tick_ = 0.0;
  double status_timeout_ = 0.25;
  double first_status_timeout_ = 10.0;
  std::string status_topic_ = "/mitt/dbw/status";
  std::string command_topic_ = "/mitt/dbw/command";
  std::string vehicle_, calibration_dir_;

  std::array<double, kNumStates> states_{};
  std::array<double, kNumCommands> commands_{};

  // node side (executor thread)
  rclcpp::Node::SharedPtr node_;
  rclcpp::executors::SingleThreadedExecutor::SharedPtr executor_;
  std::thread spin_thread_;
  std::atomic<bool> stop_spin_{false};
  rclcpp::Subscription<mitt_msgs::msg::DbwStatus>::SharedPtr status_sub_;
  rclcpp::Publisher<mitt_msgs::msg::DbwCommand>::SharedPtr command_pub_;
  rclcpp::TimerBase::SharedPtr publisher_check_timer_;
  // Another node publishes /mitt/dbw/command (mitt_joy_direct, `ros2 topic pub`, a second
  // laptop): stop commanding. Sticky until on_activate.
  std::atomic<bool> foreign_command_pub_{false};
  std::mutex mutex_;
  std::condition_variable first_status_;
  StatusTracker tracker_;  // guarded by mutex_

  // control-loop side (controller_manager thread)
  std::unique_ptr<TickOdometer> odometer_;
  std::unique_ptr<CommandMapper> mapper_;
  std::atomic<bool> active_{false};
  bool stale_ = false;
  uint8_t last_mode_ = 255;
  bool warned_geometry_ = false;
  uint64_t rebaselines_ = 0;
  rclcpp::Logger logger_ = rclcpp::get_logger("mitt_hardware");
  rclcpp::Clock::SharedPtr log_clock_ = std::make_shared<rclcpp::Clock>(RCL_STEADY_TIME);
};

}  // namespace mitt_hardware
