// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// MittSystem::on_init against the joints mitt_description/urdf/mitt_ros2_control.xacro declares
// for sim:=false. ros2_control refuses to start when plugin and URDF disagree, so this is the
// cheapest place to see it. on_init creates no node: no rclcpp::init needed.

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "hardware_interface/hardware_info.hpp"
#include "mitt_hardware/mitt_system.hpp"

using hardware_interface::CallbackReturn;
using hardware_interface::ComponentInfo;
using hardware_interface::HardwareInfo;
using hardware_interface::InterfaceInfo;

namespace
{
ComponentInfo joint(const std::string & name, std::vector<std::string> cmd,
                    std::vector<std::string> state)
{
  ComponentInfo j;
  j.name = name;
  j.type = "joint";
  for (auto & c : cmd) {InterfaceInfo i; i.name = c; j.command_interfaces.push_back(i);}
  for (auto & s : state) {InterfaceInfo i; i.name = s; j.state_interfaces.push_back(i);}
  return j;
}

// The xacro, sim:=false vehicle:=2, as of 2026-12-20.
HardwareInfo xacro_v2()
{
  HardwareInfo h;
  h.name = "MittSystem";
  h.type = "system";
  h.hardware_class_type = "mitt_hardware/MittSystem";
  h.hardware_parameters = {
    {"vehicle", "2"}, {"wheelbase", "0.535"}, {"track_width", "0.44"}, {"wheel_radius", "0.102"},
    {"meters_per_tick", "0.0178611"}, {"status_topic", "/mitt/dbw/status"},
    {"command_topic", "/mitt/dbw/command"}, {"status_timeout", "0.25"},
    {"first_status_timeout", "10.0"}, {"steer_limit", "0.3927"},
    {"max_speed_forward", "1.0"}, {"max_speed_reverse", "0.5"}};
  h.joints = {
    joint("front_left_steer_joint", {"position"}, {"position"}),
    joint("front_right_steer_joint", {"position"}, {"position"}),
    joint("rear_left_wheel_joint", {"velocity"}, {"velocity", "position"}),
    joint("rear_right_wheel_joint", {"velocity"}, {"velocity", "position"}),
    joint("front_left_wheel_joint", {}, {"position", "velocity"}),
    joint("front_right_wheel_joint", {}, {"position", "velocity"}),
  };
  return h;
}

std::vector<std::string> names(const std::vector<hardware_interface::StateInterface> & v)
{
  std::vector<std::string> out;
  for (const auto & i : v) {out.push_back(i.get_name());}
  std::sort(out.begin(), out.end());
  return out;
}
}  // namespace

TEST(MittSystem, InitsAndExportsExactlyTheXacroInterfaces)
{
  mitt_hardware::MittSystem s;
  ASSERT_EQ(s.on_init(xacro_v2()), CallbackReturn::SUCCESS);
  const auto st = s.export_state_interfaces();
  EXPECT_EQ(names(st), (std::vector<std::string>{
    "front_left_steer_joint/position", "front_left_wheel_joint/position",
    "front_left_wheel_joint/velocity", "front_right_steer_joint/position",
    "front_right_wheel_joint/position", "front_right_wheel_joint/velocity",
    "rear_left_wheel_joint/position", "rear_left_wheel_joint/velocity",
    "rear_right_wheel_joint/position", "rear_right_wheel_joint/velocity"}));
  for (const auto & i : st) {EXPECT_DOUBLE_EQ(i.get_value(), 0.0) << i.get_name();}
  const auto cmd = s.export_command_interfaces();
  ASSERT_EQ(cmd.size(), 4U);
}

TEST(MittSystem, RefusesAMissingVehicleConstant)
{
  auto h = xacro_v2();
  h.hardware_parameters.erase("meters_per_tick");
  mitt_hardware::MittSystem s;
  EXPECT_EQ(s.on_init(h), CallbackReturn::ERROR);
}

TEST(MittSystem, RefusesANonPositiveRadius)
{
  for (const char * bad : {"0", "-0.1", "nan", "abc"}) {
    auto h = xacro_v2();
    h.hardware_parameters["wheel_radius"] = bad;
    mitt_hardware::MittSystem s;
    EXPECT_EQ(s.on_init(h), CallbackReturn::ERROR) << bad;
  }
}

TEST(MittSystem, RefusesAUrdfThatDiffers)
{
  auto extra = xacro_v2();
  extra.joints[4].command_interfaces.push_back(InterfaceInfo{});
  extra.joints[4].command_interfaces.back().name = "velocity";  // front wheel driven: no
  mitt_hardware::MittSystem a;
  EXPECT_EQ(a.on_init(extra), CallbackReturn::ERROR);

  auto missing = xacro_v2();
  missing.joints.pop_back();
  mitt_hardware::MittSystem b;
  EXPECT_EQ(b.on_init(missing), CallbackReturn::ERROR);
}

TEST(MittSystem, RefusesSensorsAndGpios)
{
  auto with_sensor = xacro_v2();
  ComponentInfo imu;
  imu.name = "imu_sensor";
  imu.type = "sensor";
  with_sensor.sensors.push_back(imu);  // the IMU is a topic of the Teensy, not a ros2_control sensor
  mitt_hardware::MittSystem a;
  EXPECT_EQ(a.on_init(with_sensor), CallbackReturn::ERROR);

  auto with_gpio = xacro_v2();
  ComponentInfo gpio;
  gpio.name = "estop";
  gpio.type = "gpio";
  with_gpio.gpios.push_back(gpio);
  mitt_hardware::MittSystem b;
  EXPECT_EQ(b.on_init(with_gpio), CallbackReturn::ERROR);
}

TEST(MittSystem, AcceptsTheOptionalParamsMissing)
{
  // Only the four vehicle numbers are required; topics, timeouts and limits have defaults.
  auto h = xacro_v2();
  for (const char * key : {"status_topic", "command_topic", "status_timeout",
                           "first_status_timeout", "steer_limit", "max_speed_forward",
                           "max_speed_reverse", "vehicle"}) {
    h.hardware_parameters.erase(key);
  }
  mitt_hardware::MittSystem s;
  EXPECT_EQ(s.on_init(h), CallbackReturn::SUCCESS);
}
