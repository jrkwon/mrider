// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "mitt_hardware/mitt_system.hpp"

#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>
#include <sstream>
#include <utility>

#include "hardware_interface/types/hardware_interface_type_values.hpp"

namespace mitt_hardware
{
namespace
{
using hardware_interface::CallbackReturn;
using hardware_interface::HW_IF_POSITION;
using hardware_interface::HW_IF_VELOCITY;

static_assert(mitt_msgs::msg::DbwStatus::FAULT_ENCODER == kFaultEncoder,
              "dbw_mapping.hpp kFaultEncoder must match DbwStatus.msg");
static_assert(mitt_msgs::msg::DbwStatus::MODE_AUTONOMOUS == kModeAutonomous,
              "dbw_mapping.hpp kModeAutonomous must match DbwStatus.msg");

struct Slot
{
  const char * joint;
  const char * iface;
  size_t index;
};

// Exactly what mitt_description/urdf/mitt_ros2_control.xacro declares (sim:=false).
const std::vector<Slot> kStateSlots = {
  {"front_right_steer_joint", HW_IF_POSITION, 0}, {"front_left_steer_joint", HW_IF_POSITION, 1},
  {"rear_right_wheel_joint", HW_IF_POSITION, 2}, {"rear_right_wheel_joint", HW_IF_VELOCITY, 3},
  {"rear_left_wheel_joint", HW_IF_POSITION, 4}, {"rear_left_wheel_joint", HW_IF_VELOCITY, 5},
  {"front_right_wheel_joint", HW_IF_POSITION, 6}, {"front_right_wheel_joint", HW_IF_VELOCITY, 7},
  {"front_left_wheel_joint", HW_IF_POSITION, 8}, {"front_left_wheel_joint", HW_IF_VELOCITY, 9},
};
const std::vector<Slot> kCommandSlots = {
  {"front_right_steer_joint", HW_IF_POSITION, 0}, {"front_left_steer_joint", HW_IF_POSITION, 1},
  {"rear_right_wheel_joint", HW_IF_VELOCITY, 2}, {"rear_left_wheel_joint", HW_IF_VELOCITY, 3},
};

std::set<std::string> names(const std::vector<Slot> & slots)
{
  std::set<std::string> out;
  for (const auto & s : slots) {out.insert(std::string(s.joint) + "/" + s.iface);}
  return out;
}

std::string diff(const std::set<std::string> & want, const std::set<std::string> & have)
{
  std::ostringstream o;
  for (const auto & n : want) {if (!have.count(n)) {o << " missing " << n << ";";}}
  for (const auto & n : have) {if (!want.count(n)) {o << " unexpected " << n << ";";}}
  return o.str();
}

const char * env_or(const char * name, const char * fallback)
{
  const char * v = std::getenv(name);
  return v ? v : fallback;
}

const char * mode_name(uint8_t m)
{
  switch (m) {
    case 0: return "ESTOP";
    case 1: return "MANUAL_RC";
    case 2: return "AUTONOMOUS";
    default: return "?";
  }
}
}  // namespace

MittSystem::~MittSystem() {stop_node();}

double MittSystem::steady_s()
{
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

CallbackReturn MittSystem::on_init(const hardware_interface::HardwareInfo & info)
{
  if (hardware_interface::SystemInterface::on_init(info) != CallbackReturn::SUCCESS) {
    return CallbackReturn::ERROR;
  }
  const auto & p = info_.hardware_parameters;
  bool ok = true;
  auto number = [&](const char * key, bool required, double fallback) {
      auto it = p.find(key);
      if (it == p.end()) {
        if (required) {
          RCLCPP_FATAL(logger_, "<hardware><param name=\"%s\"> is missing", key);
          ok = false;
        }
        return fallback;
      }
      double v = std::numeric_limits<double>::quiet_NaN();
      try {v = std::stod(it->second);} catch (const std::exception &) {}
      if (!std::isfinite(v) || v <= 0.0) {
        RCLCPP_FATAL(logger_, "param %s must be a positive number, got '%s'", key, it->second.c_str());
        ok = false;
      }
      return v;
    };
  auto text = [&](const char * key, const std::string & fallback) {
      auto it = p.find(key);
      return it == p.end() || it->second.empty() ? fallback : it->second;
    };
  geom_.wheelbase = number("wheelbase", true, 0.0);
  geom_.track = number("track_width", true, 0.0);
  geom_.wheel_radius = number("wheel_radius", true, 0.0);
  meters_per_tick_ = number("meters_per_tick", true, 0.0);
  status_timeout_ = number("status_timeout", false, 0.25);
  first_status_timeout_ = number("first_status_timeout", false, 10.0);
  limits_.steer_limit = number("steer_limit", false, 0.3927);
  limits_.max_speed_forward = number("max_speed_forward", false, 1.0);
  limits_.max_speed_reverse = number("max_speed_reverse", false, 0.5);
  status_topic_ = text("status_topic", "/mitt/dbw/status");
  command_topic_ = text("command_topic", "/mitt/dbw/command");
  vehicle_ = text("vehicle", "?");
  calibration_dir_ = text("calibration_dir", "?");
  if (!ok) {return CallbackReturn::ERROR;}

  std::set<std::string> have_state, have_cmd;
  for (const auto & j : info_.joints) {
    for (const auto & s : j.state_interfaces) {have_state.insert(j.name + "/" + s.name);}
    for (const auto & c : j.command_interfaces) {have_cmd.insert(j.name + "/" + c.name);}
  }
  const auto ds = diff(names(kStateSlots), have_state);
  const auto dc = diff(names(kCommandSlots), have_cmd);
  if (!ds.empty() || !dc.empty() || !info_.sensors.empty() || !info_.gpios.empty()) {
    RCLCPP_FATAL(logger_, "URDF <ros2_control> does not match MittSystem: state%s command%s",
                 ds.c_str(), dc.c_str());
    return CallbackReturn::ERROR;
  }
  states_.fill(0.0);
  commands_.fill(std::numeric_limits<double>::quiet_NaN());
  odometer_ = std::make_unique<TickOdometer>(meters_per_tick_, geom_.wheel_radius, status_timeout_,
                                             3.0 /* m/s, plausibility [POLICY] */);
  mapper_ = std::make_unique<CommandMapper>(geom_, limits_);
  RCLCPP_INFO(logger_, "vehicle %s: wheelbase %.3f m, track %.3f m, wheel radius %.3f m, "
              "meters_per_tick %.7f m (%s/odom.yaml)", vehicle_.c_str(), geom_.wheelbase,
              geom_.track, geom_.wheel_radius, meters_per_tick_, calibration_dir_.c_str());
  return CallbackReturn::SUCCESS;
}

std::vector<hardware_interface::StateInterface> MittSystem::export_state_interfaces()
{
  std::vector<hardware_interface::StateInterface> out;
  for (const auto & s : kStateSlots) {out.emplace_back(s.joint, s.iface, &states_[s.index]);}
  return out;
}

std::vector<hardware_interface::CommandInterface> MittSystem::export_command_interfaces()
{
  std::vector<hardware_interface::CommandInterface> out;
  for (const auto & s : kCommandSlots) {out.emplace_back(s.joint, s.iface, &commands_[s.index]);}
  return out;
}

CallbackReturn MittSystem::on_configure(const rclcpp_lifecycle::State &)
{
  stop_node();
  // Own node, own executor thread: controller_manager activates hardware inside its constructor,
  // before anything spins its node, and on_activate must already receive DbwStatus.
  node_ = std::make_shared<rclcpp::Node>(
    "mitt_hardware", rclcpp::NodeOptions().use_global_arguments(false)
    .start_parameter_services(false).start_parameter_event_publisher(false));
  {
    std::lock_guard<std::mutex> lock(mutex_);
    tracker_ = StatusTracker{};
  }
  status_sub_ = node_->create_subscription<mitt_msgs::msg::DbwStatus>(
    status_topic_, rclcpp::SensorDataQoS(),  // the Teensy publishes best-effort only
    [this](const mitt_msgs::msg::DbwStatus::SharedPtr msg) {on_status(*msg);});
  command_pub_ = node_->create_publisher<mitt_msgs::msg::DbwCommand>(
    command_topic_, rclcpp::QoS(rclcpp::KeepLast(1)).best_effort());
  // Two commanders on one topic interleave their targets at the Teensy (best-effort, no
  // arbitration there). Checked in this node's thread, not in the control loop: a graph query.
  publisher_check_timer_ = node_->create_wall_timer(
    std::chrono::milliseconds(200), [this]() {check_command_publishers();});
  executor_ = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
  executor_->add_node(node_);
  stop_spin_ = false;
  spin_thread_ = std::thread([this]() {
      while (!stop_spin_ && rclcpp::ok()) {executor_->spin_once(std::chrono::milliseconds(50));}
    });
  return CallbackReturn::SUCCESS;
}

void MittSystem::on_status(const mitt_msgs::msg::DbwStatus & msg)
{
  StatusSample s;
  s.steering_angle = msg.steering_angle;
  s.wheel_speed = msg.wheel_speed;
  s.drive_ticks = msg.drive_ticks;
  s.mode = msg.mode;
  s.faults = msg.faults;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    tracker_.on_sample(s, steady_s());
  }
  first_status_.notify_all();
}

CallbackReturn MittSystem::on_activate(const rclcpp_lifecycle::State &)
{
  StatusTracker snap;
  {
    std::unique_lock<std::mutex> lock(mutex_);
    const bool got = first_status_.wait_for(
      lock, std::chrono::duration<double>(first_status_timeout_),
      [this] {return tracker_.has_sample();});
    if (!got) {
      const std::string localhost_only = env_or("ROS_LOCALHOST_ONLY", "unset");
      RCLCPP_FATAL(logger_, "no %s in %.1f s: is the micro-ROS agent running, the Teensy "
                   "powered and connected, this shell in the vehicle's ROS domain "
                   "(ROS_DOMAIN_ID=%s), and ROS_LOCALHOST_ONLY=0 (it is %s)?%s",
                   status_topic_.c_str(), first_status_timeout_,
                   env_or("ROS_DOMAIN_ID", "unset"), localhost_only.c_str(),
                   localhost_only == "1" ?
                   " The micro-ROS agent ignores ROS_LOCALHOST_ONLY, and with 1 this process "
                   "cannot see it: `export ROS_LOCALHOST_ONLY=0` after setup_env.sh." : "");
      return CallbackReturn::ERROR;
    }
    snap = tracker_;
  }
  // New tick baseline. The position carries on from where it was (0 on the first activation):
  // the controller differentiates it, and a jump back to 0 on a re-activation would be a spike.
  odometer_->reset();
  odometer_->update(snap.latest().drive_ticks, snap.rx_s());
  const auto js = joint_states(snap.good_angle(), odometer_->position(), snap.wheel_speed(),
                               false, geom_);
  states_ = {js.steer_right, js.steer_left, js.rear_pos, js.rear_vel, js.rear_pos, js.rear_vel,
             js.front_pos, js.front_vel, js.front_pos, js.front_vel};
  commands_.fill(std::numeric_limits<double>::quiet_NaN());
  mapper_->reset(js.steer_right);
  stale_ = false;
  last_mode_ = snap.latest().mode;
  warned_geometry_ = false;
  active_ = true;
  foreign_command_pub_ = false;  // a new chance; checked again right now, then every 200 ms
  check_command_publishers();
  RCLCPP_INFO(logger_, "active: mode %s, faults 0x%04x, steering %.2f deg%s",
              mode_name(last_mode_), snap.latest().faults, js.steer_right * 180.0 / M_PI,
              snap.has_good_angle() ? "" : " (NO usable angle yet: FAULT_ENCODER)");
  return CallbackReturn::SUCCESS;
}

hardware_interface::return_type MittSystem::read(const rclcpp::Time &, const rclcpp::Duration &)
{
  StatusTracker snap;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    snap = tracker_;
  }
  const bool stale = is_stale(snap.has_sample(), snap.rx_s(), steady_s(), status_timeout_);
  if (active_ && stale && !stale_) {
    RCLCPP_ERROR(logger_, "no %s for more than %.0f ms: commanding speed 0 and holding the "
                 "steering (safety.md section 2 row 2). This plugin does not stop Nav2.",
                 status_topic_.c_str(), status_timeout_ * 1e3);
  } else if (active_ && !stale && stale_) {
    RCLCPP_WARN(logger_, "%s is back; speed stays 0 until the controller asks for 0",
                status_topic_.c_str());
  }
  stale_ = stale;
  // Ticks are integrated only while active. Humble also calls read() on an INACTIVE component;
  // what the car rolls then is skipped by the new baseline on_activate takes.
  if (active_ && !stale && odometer_->update(snap.latest().drive_ticks, snap.rx_s())) {
    // Throttled: with a meters_per_tick far too large (it is a placeholder) or a noisy encoder,
    // EVERY sample is a "jump", the odometry silently stops, and this would be 100 lines/s.
    ++rebaselines_;
    RCLCPP_WARN_THROTTLE(logger_, *log_clock_, 2000, "drive_ticks re-baselined, %lu time(s) "
                         "since start (gap or jump: Teensy reboot? If it keeps counting, the "
                         "odometry is frozen: check meters_per_tick and the encoder)",
                         static_cast<unsigned long>(rebaselines_));
  }
  const auto js = joint_states(snap.good_angle(), odometer_->position(), snap.wheel_speed(),
                               stale, geom_);
  states_ = {js.steer_right, js.steer_left, js.rear_pos, js.rear_vel, js.rear_pos, js.rear_vel,
             js.front_pos, js.front_vel, js.front_pos, js.front_vel};
  if (!stale && snap.latest().mode != last_mode_) {
    RCLCPP_INFO(logger_, "DBW mode %s -> %s", mode_name(last_mode_), mode_name(snap.latest().mode));
    last_mode_ = snap.latest().mode;
  }
  if (!stale && !angle_usable(snap.latest())) {
    RCLCPP_WARN_THROTTLE(logger_, *log_clock_, 2000, "steering angle not usable (FAULT_ENCODER "
                         "or NaN): reporting the last good one, %.2f deg",
                         snap.good_angle() * 180.0 / M_PI);
  }
  // Never ERROR: Humble would call on_error, drop the interfaces and never call write() again
  // until the process restarts (docs/01_development/06_ros_stack/01_mitt_hardware_development.md).
  return hardware_interface::return_type::OK;
}

hardware_interface::return_type MittSystem::write(const rclcpp::Time & time, const rclcpp::Duration &)
{
  if (!active_ || foreign_command_pub_) {
    // inactive, or someone else commands the Teensy: send nothing (firmware 500 ms rule)
    return hardware_interface::return_type::OK;
  }
  const JointCommands c{commands_[kCmdSteerRight], commands_[kCmdSteerLeft],
                        commands_[kCmdRearRight], commands_[kCmdRearLeft]};
  if (!warned_geometry_ && CommandMapper::left_command_inconsistent(c, geom_, 1e-3)) {
    warned_geometry_ = true;
    RCLCPP_ERROR(logger_, "the controller's wheelbase/track differ from this plugin's: was the "
                 "controller started with the same vehicle:=?");
  }
  publish(time, mapper_->map(c, stale_, last_mode_, states_[kSteerRightPos]));
  return hardware_interface::return_type::OK;
}

void MittSystem::check_command_publishers()
{
  if (!active_ || foreign_command_pub_ || !node_) {
    return;
  }
  // Includes this plugin's own publisher.
  const auto pubs = node_->get_publishers_info_by_topic(command_topic_);
  if (pubs.size() <= 1 || foreign_command_pub_.exchange(true)) {
    return;
  }
  std::string who;
  for (const auto & p : pubs) {
    who += " " + p.node_namespace() + (p.node_namespace() == "/" ? "" : "/") + p.node_name();
  }
  RCLCPP_ERROR(logger_, "%zu publishers on %s:%s. Two commanders would interleave their targets "
               "at the Teensy, so this plugin STOPS sending commands (state, odometry and status "
               "go on) until it is activated again: stop the other one (mitt_joy_direct? "
               "`ros2 topic pub`? a second laptop in this domain?) and restart this launch. "
               "Without commands from anyone the firmware ESTOPs after 500 ms in AUTONOMOUS.",
               pubs.size(), command_topic_.c_str(), who.c_str());
}

void MittSystem::publish(const rclcpp::Time & stamp, const DbwCommandValue & cmd)
{
  if (!command_pub_) {return;}
  mitt_msgs::msg::DbwCommand msg;
  msg.stamp = stamp;
  msg.steering_angle = static_cast<float>(cmd.steering_angle);
  msg.speed = static_cast<float>(cmd.speed);
  command_pub_->publish(msg);
}

CallbackReturn MittSystem::on_deactivate(const rclcpp_lifecycle::State &)
{
  if (active_.exchange(false) && !foreign_command_pub_) {
    const JointCommands none{std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::quiet_NaN()};
    publish(rclcpp::Clock().now(),
            mapper_->map(none, stale_, last_mode_, states_[kSteerRightPos]));
  }
  return CallbackReturn::SUCCESS;
}

CallbackReturn MittSystem::on_cleanup(const rclcpp_lifecycle::State &)
{
  active_ = false;
  stop_node();
  return CallbackReturn::SUCCESS;
}

CallbackReturn MittSystem::on_shutdown(const rclcpp_lifecycle::State & s) {return on_cleanup(s);}

CallbackReturn MittSystem::on_error(const rclcpp_lifecycle::State & s) {return on_cleanup(s);}

void MittSystem::stop_node()
{
  stop_spin_ = true;
  if (spin_thread_.joinable()) {spin_thread_.join();}
  if (executor_ && node_) {executor_->remove_node(node_);}
  publisher_check_timer_.reset();
  command_pub_.reset();
  status_sub_.reset();
  executor_.reset();
  node_.reset();
}

}  // namespace mitt_hardware

#include "pluginlib/class_list_macros.hpp"
PLUGINLIB_EXPORT_CLASS(mitt_hardware::MittSystem, hardware_interface::SystemInterface)
