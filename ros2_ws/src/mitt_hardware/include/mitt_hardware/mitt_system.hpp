// Copyright 2026 junkybox
// SPDX-License-Identifier: Apache-2.0
#ifndef MITT_HARDWARE__MITT_SYSTEM_HPP_
#define MITT_HARDWARE__MITT_SYSTEM_HPP_

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "hardware_interface/system_interface.hpp"
#include "mitt_hardware/dbw_core.hpp"
#include "mitt_msgs/msg/dbw_command.hpp"
#include "mitt_msgs/msg/dbw_status.hpp"
#include "rclcpp/rclcpp.hpp"

namespace mitt_hardware
{
class MittSystem : public hardware_interface::SystemInterface
{
public:
  ~MittSystem() override;
  hardware_interface::CallbackReturn on_init(const hardware_interface::HardwareInfo &) override;
  std::vector<hardware_interface::StateInterface> export_state_interfaces() override;
  std::vector<hardware_interface::CommandInterface> export_command_interfaces() override;
  hardware_interface::CallbackReturn on_configure(const rclcpp_lifecycle::State &) override;
  hardware_interface::CallbackReturn on_activate(const rclcpp_lifecycle::State &) override;
  hardware_interface::CallbackReturn on_deactivate(const rclcpp_lifecycle::State &) override;
  hardware_interface::CallbackReturn on_cleanup(const rclcpp_lifecycle::State &) override;
  hardware_interface::CallbackReturn on_shutdown(const rclcpp_lifecycle::State &) override;
  hardware_interface::CallbackReturn on_error(const rclcpp_lifecycle::State &) override;
  hardware_interface::return_type read(const rclcpp::Time &, const rclcpp::Duration &) override;
  hardware_interface::return_type write(const rclcpp::Time &, const rclcpp::Duration &) override;
  hardware_interface::return_type prepare_command_mode_switch(
    const std::vector<std::string> &, const std::vector<std::string> &) override;
  hardware_interface::return_type perform_command_mode_switch(
    const std::vector<std::string> &, const std::vector<std::string> &) override;

private:
  using SteadyClock = std::chrono::steady_clock;
  struct Snapshot
  {
    mitt_msgs::msg::DbwStatus message{};
    SteadyClock::time_point received;
    uint64_t generation = 0;
    std::string error;
  };
  void receive_status(mitt_msgs::msg::DbwStatus::ConstSharedPtr);
  Snapshot snapshot();
  std::string validate_snapshot(const Snapshot &, bool allow_stale_fault = false);
  void apply_feedback(const Snapshot &);
  void publish_neutral();
  void stop_transport();
  hardware_interface::return_type fail(const std::string &);
  Config config_{};
  std::unique_ptr<FeedbackTracker> feedback_;
  std::unique_ptr<FeedbackTracker> received_feedback_;
  // FL steer, FR steer, rear L/R velocity commands; states in export order.
  std::array<double, 4> commands_{};
  std::array<double, 10> states_{};
  rclcpp::Node::SharedPtr node_;
  rclcpp::Publisher<mitt_msgs::msg::DbwCommand>::SharedPtr publisher_;
  rclcpp::Subscription<mitt_msgs::msg::DbwStatus>::SharedPtr subscriber_;
  std::shared_ptr<rclcpp::executors::SingleThreadedExecutor> executor_;
  std::thread executor_thread_;
  std::atomic<bool> stop_requested_{false};
  std::mutex buffer_mutex_;
  Snapshot buffer_{};
  // These flags share the callback buffer's lock, not the control-thread flags.
  bool runtime_monitoring_ = false;
  bool runtime_autonomous_seen_ = false;
  int64_t last_received_stamp_ = 0;
  int64_t last_applied_stamp_ = 0;
  uint64_t last_applied_generation_ = 0;
  std::string command_topic_;
  std::string status_topic_;
  double activation_timeout_ = 3.0;
  bool active_ = false;
  bool command_claimed_ = false;
  bool faulted_ = false;
  bool autonomous_seen_ = false;
  uint8_t mode_ = mitt_msgs::msg::DbwStatus::MODE_ESTOP;
  SteadyClock::time_point last_write_{};
};
}  // namespace mitt_hardware
#endif  // MITT_HARDWARE__MITT_SYSTEM_HPP_
