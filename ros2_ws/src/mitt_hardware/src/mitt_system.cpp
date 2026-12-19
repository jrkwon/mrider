// Copyright 2026 junkybox
// SPDX-License-Identifier: Apache-2.0
#include "mitt_hardware/mitt_system.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

#include "hardware_interface/types/hardware_interface_type_values.hpp"
#include "pluginlib/class_list_macros.hpp"

namespace mitt_hardware
{
namespace
{
using CallbackReturn = hardware_interface::CallbackReturn;
using Return = hardware_interface::return_type;
using Status = mitt_msgs::msg::DbwStatus;
const std::array<std::string, 6> joints = {
  "front_left_steer_joint", "front_right_steer_joint", "rear_left_wheel_joint",
  "rear_right_wheel_joint", "front_left_wheel_joint", "front_right_wheel_joint"};
const std::array<std::string, 4> command_names = {
  joints[0] + "/position", joints[1] + "/position",
  joints[2] + "/velocity", joints[3] + "/velocity"};

std::string parameter(
  const hardware_interface::HardwareInfo & info, const std::string & key,
  const std::string & fallback = "")
{
  auto it = info.hardware_parameters.find(key);
  if (it != info.hardware_parameters.end()) {return it->second;}
  if (!fallback.empty()) {return fallback;}
  throw std::invalid_argument("missing hardware parameter: " + key);
}

double number(
  const hardware_interface::HardwareInfo & info, const std::string & key,
  const std::string & fallback = "")
{
  const auto text = parameter(info, key, fallback);
  size_t used = 0;
  const double value = std::stod(text, &used);
  if (used != text.size() || !std::isfinite(value)) {
    throw std::invalid_argument("nonfinite/invalid hardware parameter: " + key);
  }
  return value;
}

bool boolean(const std::string & text)
{
  if (text == "true" || text == "True" || text == "1") {return true;}
  if (text == "false" || text == "False" || text == "0") {return false;}
  throw std::invalid_argument("invalid boolean: " + text);
}

std::set<std::string> names(const std::vector<hardware_interface::InterfaceInfo> & interfaces)
{
  std::set<std::string> result;
  for (const auto & interface : interfaces) {result.insert(interface.name);}
  if (result.size() != interfaces.size()) {throw std::invalid_argument("duplicate interface");}
  return result;
}

size_t own_commands(const std::vector<std::string> & interfaces)
{
  return std::count_if(interfaces.begin(), interfaces.end(), [](const auto & interface) {
    return std::find(command_names.begin(), command_names.end(), interface) != command_names.end();
  });
}

int64_t stamp_ns(const builtin_interfaces::msg::Time & stamp)
{
  if (stamp.sec < 0 || stamp.nanosec >= 1000000000u) {
    throw std::invalid_argument("invalid DbwStatus stamp");
  }
  const int64_t result = static_cast<int64_t>(stamp.sec) * 1000000000LL + stamp.nanosec;
  if (result == 0) {throw std::invalid_argument("zero DbwStatus stamp");}
  return result;
}
}  // namespace

MittSystem::~MittSystem()
{
  active_ = false;
  try {publish_neutral();} catch (const std::exception &) { /* context may already be gone */ }
  stop_transport();
}

CallbackReturn MittSystem::on_init(const hardware_interface::HardwareInfo & info)
{
  if (hardware_interface::SystemInterface::on_init(info) != CallbackReturn::SUCCESS) {
    return CallbackReturn::ERROR;
  }
  states_.fill(std::numeric_limits<double>::quiet_NaN());
  commands_.fill(0.0);
  try {
    // This is an operator attestation about the image actually flashed, not
    // remote firmware identification: DbwStatus carries no build/profile ID.
    // Check before configure can create a publisher. Even a neutral handshake
    // can synthesize an AUTO edge in the vehicle1 bench-only firmware profile.
    if (!boolean(parameter(info, "firmware_drive_verified", "false"))) {
      throw std::invalid_argument(
              "firmware drive profile is unverified: confirm the flashed image and build flags");
    }
    const auto firmware_sha256 = parameter(info, "firmware_build_sha256", "unconfirmed");
    const bool hexadecimal = std::all_of(
      firmware_sha256.begin(), firmware_sha256.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
      });
    if (firmware_sha256.size() != 64 || !hexadecimal) {
      throw std::invalid_argument(
              "firmware_build_sha256 must identify the verified flashed image with 64 hex digits");
    }
    if (!boolean(parameter(info, "calibration_verified", "false"))) {
      throw std::invalid_argument(
              "real calibration is unverified: confirm steering_reference and meters_per_tick");
    }
    config_.wheelbase = number(info, "wheelbase");
    config_.track_width = number(info, "track_width");
    config_.wheel_radius = number(info, "wheel_radius");
    const double turning_radius = number(info, "min_turning_radius");
    if (turning_radius <= 0.0) {throw std::invalid_argument("min_turning_radius must be measured");}
    config_.max_steering_angle = std::min(std::atan(config_.wheelbase / turning_radius), 0.3927);
    config_.meters_per_tick = number(info, "meters_per_tick");
    config_.max_speed = number(info, "max_speed", "0.5");
    config_.status_timeout = number(info, "status_timeout", "0.2");
    config_.future_tolerance = number(info, "future_tolerance", "0.05");
    config_.allow_reverse = boolean(parameter(info, "allow_reverse", "false"));
    config_.steering_pair_tolerance = number(info, "steering_pair_tolerance", "0.02");
    config_.rear_speed_tolerance = number(info, "rear_speed_tolerance", "0.05");
    // Plausibility bound for measured manual motion is independent of the autonomous speed cap.
    config_.max_tick_speed = number(info, "max_tick_speed", "3.0");
    const auto reference = parameter(info, "steering_reference");
    if (reference == "center") {config_.steering_reference = SteeringReference::Center;}
    else if (reference == "left") {config_.steering_reference = SteeringReference::Left;}
    else if (reference == "right") {config_.steering_reference = SteeringReference::Right;}
    else {throw std::invalid_argument("steering_reference must be verified: center/left/right");}
    validate_config(config_);
    if (config_.status_timeout > 0.5 || config_.future_tolerance > 0.05) {
      throw std::invalid_argument("status_timeout must be <=0.5 s and future_tolerance <=0.05 s");
    }
    activation_timeout_ = number(info, "activation_timeout", "3.0");
    if (activation_timeout_ <= 0.0 || activation_timeout_ > 10.0) {
      throw std::invalid_argument("activation_timeout must be in (0,10] seconds");
    }
    command_topic_ = parameter(info, "command_topic", "/mitt/dbw/command");
    status_topic_ = parameter(info, "status_topic", "/mitt/dbw/status");
    if (command_topic_.empty() || status_topic_.empty() || command_topic_ == status_topic_ ||
      command_topic_[0] != '/' || status_topic_[0] != '/')
    {
      throw std::invalid_argument("DBW topics must be distinct absolute names");
    }
    if (info.joints.size() != joints.size()) {
      throw std::invalid_argument("MittSystem requires all six official joints");
    }
    std::set<std::string> found;
    for (const auto & joint : info.joints) {
      const auto it = std::find(joints.begin(), joints.end(), joint.name);
      if (it == joints.end() || !found.insert(joint.name).second) {
        throw std::invalid_argument("unknown/duplicate joint: " + joint.name);
      }
      const auto index = std::distance(joints.begin(), it);
      const std::set<std::string> want_command = index < 2 ? std::set<std::string>{"position"} :
        index < 4 ? std::set<std::string>{"velocity"} : std::set<std::string>{};
      const std::set<std::string> want_state = index < 2 ? std::set<std::string>{"position"} :
        std::set<std::string>{"position", "velocity"};
      if (names(joint.command_interfaces) != want_command || names(joint.state_interfaces) != want_state) {
        throw std::invalid_argument("interface mismatch for " + joint.name);
      }
    }
    feedback_ = std::make_unique<FeedbackTracker>(config_);
  } catch (const std::exception & error) {
    RCLCPP_ERROR(rclcpp::get_logger("mitt_hardware"), "%s", error.what());
    return CallbackReturn::ERROR;
  }
  return CallbackReturn::SUCCESS;
}

std::vector<hardware_interface::StateInterface> MittSystem::export_state_interfaces()
{
  std::vector<hardware_interface::StateInterface> result;
  for (size_t i = 0; i < 2; ++i) {result.emplace_back(joints[i], "position", &states_[i]);}
  for (size_t i = 2; i < 6; ++i) {
    result.emplace_back(joints[i], "position", &states_[2 + (i - 2) * 2]);
    result.emplace_back(joints[i], "velocity", &states_[3 + (i - 2) * 2]);
  }
  return result;
}

std::vector<hardware_interface::CommandInterface> MittSystem::export_command_interfaces()
{
  std::vector<hardware_interface::CommandInterface> result;
  for (size_t i = 0; i < 4; ++i) {
    result.emplace_back(joints[i], i < 2 ? "position" : "velocity", &commands_[i]);
  }
  return result;
}

CallbackReturn MittSystem::on_configure(const rclcpp_lifecycle::State &)
{
  stop_transport();
  active_ = command_claimed_ = faulted_ = autonomous_seen_ = false;
  commands_.fill(0.0);
  feedback_->reset();
  received_feedback_ = std::make_unique<FeedbackTracker>(config_);
  {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    buffer_ = Snapshot{};
    last_received_stamp_ = 0;
    runtime_monitoring_ = runtime_autonomous_seen_ = false;
  }
  last_applied_stamp_ = 0;
  last_applied_generation_ = 0;
  try {
    rclcpp::NodeOptions options;
    // A controller_manager node-name remap must not rename this node, or enable /clock.
    options.use_global_arguments(false);
    node_ = std::make_shared<rclcpp::Node>("mitt_hardware_transport", options);
    publisher_ = node_->create_publisher<mitt_msgs::msg::DbwCommand>(
      command_topic_, rclcpp::QoS(1).reliable().durability_volatile());
    subscriber_ = node_->create_subscription<Status>(
      status_topic_, rclcpp::QoS(1).best_effort().durability_volatile(),
      [this](Status::ConstSharedPtr message) {receive_status(std::move(message));});
    executor_ = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
    executor_->add_node(node_);
    stop_requested_.store(false);
    executor_thread_ = std::thread([this]() {
      try {
        while (!stop_requested_.load() && rclcpp::ok()) {
          executor_->spin_once(std::chrono::milliseconds(10));
        }
      }
      catch (const std::exception & error) {
        std::lock_guard<std::mutex> lock(buffer_mutex_);
        buffer_.error = std::string("transport executor stopped: ") + error.what();
      }
    });
  } catch (const std::exception & error) {
    RCLCPP_ERROR(rclcpp::get_logger("mitt_hardware"), "configure: %s", error.what());
    stop_transport();
    return CallbackReturn::ERROR;
  }
  return CallbackReturn::SUCCESS;
}

void MittSystem::receive_status(Status::ConstSharedPtr message)
{
  std::lock_guard<std::mutex> lock(buffer_mutex_);
  try {
    const auto stamp = stamp_ns(message->stamp);
    if (stamp <= last_received_stamp_) {throw std::invalid_argument("replayed/non-increasing status stamp");}
    const double stamp_age = (node_->now().nanoseconds() - stamp) * 1e-9;
    if (stamp_age > config_.status_timeout || stamp_age < -config_.future_tolerance) {
      throw std::invalid_argument("stale/future DbwStatus stamp");
    }
    if (!std::isfinite(message->steering_angle) || !std::isfinite(message->steering_setpoint) ||
      !std::isfinite(message->wheel_speed))
    {throw std::invalid_argument("nonfinite status measurement");}
    if (message->mode > Status::MODE_AUTONOMOUS) {throw std::invalid_argument("invalid DBW authority mode");}
    const auto received = SteadyClock::now();
    const double measurement_dt = last_received_stamp_ ? (stamp - last_received_stamp_) * 1e-9 : 0.0;
    if (!runtime_monitoring_ && measurement_dt > config_.status_timeout) {
      received_feedback_->reset();
    }
    // Validate every received packet, including transients between control cycles.
    // This tracker is private to the callback and never uses commanded values.
    received_feedback_->update(
      {message->steering_angle, message->wheel_speed, message->drive_ticks}, measurement_dt);
    if (runtime_monitoring_) {
      if (buffer_.generation &&
        std::chrono::duration<double>(received - buffer_.received).count() > config_.status_timeout)
      {buffer_.error = "DbwStatus reception gap";}
      if (message->faults) {buffer_.error = "DbwStatus faults=" + std::to_string(message->faults);}
      if (runtime_autonomous_seen_ && message->mode != Status::MODE_AUTONOMOUS) {
        buffer_.error = "autonomous authority lost";
      }
      runtime_autonomous_seen_ = runtime_autonomous_seen_ || message->mode == Status::MODE_AUTONOMOUS;
    }
    last_received_stamp_ = stamp;
    buffer_.message = *message;
    buffer_.received = received;
    ++buffer_.generation;
    // Do not clear an error on receipt of a later good message: reconfigure is required.
  } catch (const std::exception & error) {buffer_.error = error.what();}
}

MittSystem::Snapshot MittSystem::snapshot()
{
  std::lock_guard<std::mutex> lock(buffer_mutex_);
  return buffer_;
}

std::string MittSystem::validate_snapshot(const Snapshot & sample, bool allow_stale_fault)
{
  if (!sample.error.empty()) {return sample.error;}
  if (!sample.generation) {return "no DbwStatus received";}
  const double receipt_age = std::chrono::duration<double>(SteadyClock::now() - sample.received).count();
  const double stamp_age = (node_->now().nanoseconds() - stamp_ns(sample.message.stamp)) * 1e-9;
  if (receipt_age > config_.status_timeout || stamp_age > config_.status_timeout) {
    return "DbwStatus timeout (receive age or measurement stamp)";
  }
  if (stamp_age < -config_.future_tolerance) {return "DbwStatus stamp is in the future";}
  const auto faults = sample.message.faults;
  if (faults && !(allow_stale_fault && faults == Status::FAULT_SETPOINT_STALE)) {
    return "DbwStatus faults=" + std::to_string(faults);
  }
  return "";
}

void MittSystem::apply_feedback(const Snapshot & sample)
{
  if (sample.generation == last_applied_generation_) {return;}
  const auto stamp = stamp_ns(sample.message.stamp);
  const double dt = last_applied_stamp_ ? (stamp - last_applied_stamp_) * 1e-9 : 0.0;
  const auto state = feedback_->update(
    {sample.message.steering_angle, sample.message.wheel_speed, sample.message.drive_ticks}, dt);
  states_ = {state.left_steer, state.right_steer,
    state.rear_position, state.rear_velocity, state.rear_position, state.rear_velocity,
    state.front_position, state.front_velocity, state.front_position, state.front_velocity};
  last_applied_generation_ = sample.generation;
  last_applied_stamp_ = stamp;
  mode_ = sample.message.mode;
}

CallbackReturn MittSystem::on_activate(const rclcpp_lifecycle::State &)
{
  if (!node_ || faulted_) {return CallbackReturn::ERROR;}
  active_ = command_claimed_ = autonomous_seen_ = false;
  commands_.fill(0.0);
  feedback_->reset();
  last_applied_stamp_ = 0;
  last_applied_generation_ = 0;
  const auto deadline = SteadyClock::now() + std::chrono::duration<double>(activation_timeout_);
  std::string reason = "no feedback";
  while (rclcpp::ok() && SteadyClock::now() < deadline) {
    // Neutral handshake only. Never repeat a moving command on a background timer.
    publish_neutral();
    const auto sample = snapshot();
    reason = validate_snapshot(sample, true);
    if (reason.empty() && !sample.message.faults) {
      try {
        apply_feedback(sample);
        {
          std::lock_guard<std::mutex> lock(buffer_mutex_);
          if (buffer_.generation != sample.generation || !buffer_.error.empty()) {continue;}
          runtime_monitoring_ = true;
          runtime_autonomous_seen_ = mode_ == Status::MODE_AUTONOMOUS;
        }
        active_ = true;
        autonomous_seen_ = mode_ == Status::MODE_AUTONOMOUS;
        last_write_ = SteadyClock::now();
        return CallbackReturn::SUCCESS;
      } catch (const std::exception & error) {reason = error.what(); break;}
    }
    if (!sample.error.empty()) {break;}
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  publish_neutral();
  RCLCPP_ERROR(node_->get_logger(), "activation refused: %s", reason.c_str());
  return CallbackReturn::ERROR;
}

hardware_interface::return_type MittSystem::fail(const std::string & reason)
{
  if (!faulted_) {RCLCPP_ERROR(node_->get_logger(), "DBW stopped; reconfigure required: %s", reason.c_str());}
  faulted_ = true;
  command_claimed_ = false;
  commands_.fill(0.0);
  publish_neutral();
  return Return::ERROR;
}

hardware_interface::return_type MittSystem::read(const rclcpp::Time &, const rclcpp::Duration &)
{
  if (!active_) {return Return::OK;}
  if (faulted_) {return fail("latched fault");}
  try {
    const auto sample = snapshot();
    const auto reason = validate_snapshot(sample);
    if (!reason.empty()) {return fail(reason);}
    if (autonomous_seen_ && sample.message.mode != Status::MODE_AUTONOMOUS) {
      return fail("autonomous authority lost");
    }
    apply_feedback(sample);
    autonomous_seen_ = autonomous_seen_ || mode_ == Status::MODE_AUTONOMOUS;
  } catch (const std::exception & error) {return fail(error.what());}
  return Return::OK;
}

hardware_interface::return_type MittSystem::write(const rclcpp::Time &, const rclcpp::Duration &)
{
  if (!active_) {publish_neutral(); return Return::OK;}
  if (faulted_) {return fail("latched fault");}
  try {
    const auto sample = snapshot();
    const auto reason = validate_snapshot(sample);
    if (!reason.empty()) {return fail(reason);}
    if (autonomous_seen_ && sample.message.mode != Status::MODE_AUTONOMOUS) {
      return fail("autonomous authority lost");
    }
    const auto now = SteadyClock::now();
    // A new sample can arrive between read() and write(); validate its physical
    // feedback too, before using it as permission for a moving command.
    apply_feedback(sample);
    if (command_claimed_ && std::chrono::duration<double>(now - last_write_).count() > 0.1) {
      return fail("controller write gap exceeded 100 ms");
    }
    last_write_ = now;
    if (!command_claimed_ || sample.message.mode != Status::MODE_AUTONOMOUS) {
      commands_.fill(0.0);
      publish_neutral();
      return Return::OK;
    }
    autonomous_seen_ = true;
    const auto command = to_dbw({commands_[0], commands_[1], commands_[2], commands_[3]}, config_);
    mitt_msgs::msg::DbwCommand message;
    message.stamp = node_->now();
    message.steering_angle = static_cast<float>(command.steering_angle);
    message.speed = static_cast<float>(command.speed);
    publisher_->publish(message);
  } catch (const std::exception & error) {return fail(error.what());}
  return Return::OK;
}

hardware_interface::return_type MittSystem::prepare_command_mode_switch(
  const std::vector<std::string> & start, const std::vector<std::string> & stop)
{
  for (const auto * interfaces : {&start, &stop}) {
    const auto count = own_commands(*interfaces);
    if (count != 0 && count != commands_.size()) {return Return::ERROR;}
    std::set<std::string> unique;
    for (const auto & interface : *interfaces) {
      const bool ours = std::any_of(joints.begin(), joints.end(), [&](const auto & joint) {
        return interface.rfind(joint + "/", 0) == 0;
      });
      if (ours && (!unique.insert(interface).second ||
        std::find(command_names.begin(), command_names.end(), interface) == command_names.end()))
      {return Return::ERROR;}
    }
  }
  return Return::OK;
}

hardware_interface::return_type MittSystem::perform_command_mode_switch(
  const std::vector<std::string> & start, const std::vector<std::string> & stop)
{
  if (prepare_command_mode_switch(start, stop) != Return::OK) {return Return::ERROR;}
  if (own_commands(stop)) {command_claimed_ = false; commands_.fill(0.0); publish_neutral();}
  if (own_commands(start)) {
    if (!active_ || faulted_) {return Return::ERROR;}
    commands_.fill(0.0);
    command_claimed_ = true;
    last_write_ = SteadyClock::now();
  }
  return Return::OK;
}

void MittSystem::publish_neutral()
{
  if (!publisher_ || !node_ || !rclcpp::ok()) {return;}
  mitt_msgs::msg::DbwCommand message;
  message.stamp = node_->now();
  message.steering_angle = 0.0F;
  message.speed = 0.0F;
  publisher_->publish(message);
}

void MittSystem::stop_transport()
{
  stop_requested_.store(true);
  if (executor_) {executor_->cancel();}
  if (executor_thread_.joinable()) {executor_thread_.join();}
  executor_.reset();
  subscriber_.reset();
  publisher_.reset();
  node_.reset();
}

CallbackReturn MittSystem::on_deactivate(const rclcpp_lifecycle::State &)
{
  active_ = command_claimed_ = false;
  commands_.fill(0.0);
  states_.fill(std::numeric_limits<double>::quiet_NaN());
  {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    runtime_monitoring_ = runtime_autonomous_seen_ = false;
  }
  publish_neutral();
  return CallbackReturn::SUCCESS;
}

CallbackReturn MittSystem::on_cleanup(const rclcpp_lifecycle::State & state)
{
  on_deactivate(state);
  stop_transport();
  return CallbackReturn::SUCCESS;
}

CallbackReturn MittSystem::on_shutdown(const rclcpp_lifecycle::State & state)
{
  return on_cleanup(state);
}

CallbackReturn MittSystem::on_error(const rclcpp_lifecycle::State & state)
{
  // A fresh configure/activate cycle is needed after a runtime fault.
  return on_cleanup(state);
}
}  // namespace mitt_hardware

PLUGINLIB_EXPORT_CLASS(mitt_hardware::MittSystem, hardware_interface::SystemInterface)
