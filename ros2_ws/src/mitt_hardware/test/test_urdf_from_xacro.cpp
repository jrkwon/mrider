// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// MittSystem against the REAL robot description, not a hand copy of it: run the installed
// mitt_description/urdf/mitt.urdf.xacro the way real.launch.py does (sim:=false vehicle:=2
// calibration_dir:=REPO/config/calibration), parse it with hardware_interface's own parser (what
// ros2_control_node uses), and on_init the plugin with that. A joint, interface or <param> change
// in the xacro that the plugin does not follow fails here. CMakeLists.txt passes the calibration
// directory of this clone in MITT_CALIBRATION_DIR. Runs xacro only; no ROS graph.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "ament_index_cpp/get_package_share_directory.hpp"
#include "hardware_interface/component_parser.hpp"
#include "hardware_interface/hardware_info.hpp"
#include "mitt_hardware/mitt_system.hpp"

using hardware_interface::CallbackReturn;
using hardware_interface::HardwareInfo;

namespace
{
// stdout of `cmd`, and its exit status.
std::string run(const std::string & cmd, int & status)
{
  std::string out;
  FILE * p = ::popen(cmd.c_str(), "r");
  if (p == nullptr) {
    status = -1;
    return out;
  }
  std::array<char, 4096> buf{};
  size_t n = 0;
  while ((n = std::fread(buf.data(), 1, buf.size(), p)) > 0) {out.append(buf.data(), n);}
  status = ::pclose(p);
  return out;
}

std::string xacro(const std::string & args, int & status)
{
  const std::string file =
    ament_index_cpp::get_package_share_directory("mitt_description") + "/urdf/mitt.urdf.xacro";
  return run("xacro '" + file + "' " + args + " 2>&1", status);
}

std::string calibration_dir()
{
  const char * d = std::getenv("MITT_CALIBRATION_DIR");
  return d ? d : "";
}

const HardwareInfo * mitt_system(const std::vector<HardwareInfo> & all)
{
  for (const auto & h : all) {
    if (h.hardware_class_type == "mitt_hardware/MittSystem") {return &h;}
  }
  return nullptr;
}
}  // namespace

TEST(UrdfFromXacro, RealVehicle2InitsTheExactInterfacesAndNumbers)
{
  ASSERT_FALSE(calibration_dir().empty()) << "MITT_CALIBRATION_DIR not set (CMakeLists.txt)";
  int status = 0;
  const auto urdf = xacro("sim:=false vehicle:=2 calibration_dir:=" + calibration_dir(), status);
  ASSERT_EQ(status, 0) << urdf;
  const auto all = hardware_interface::parse_control_resources_from_urdf(urdf);
  const auto * h = mitt_system(all);
  ASSERT_NE(h, nullptr) << "no mitt_hardware/MittSystem in the sim:=false URDF";
  EXPECT_EQ(all.size(), 1U);

  // The numbers come from the same files the launch uses; the plugin checks they are positive.
  const auto & p = h->hardware_parameters;
  for (const char * key : {"wheelbase", "track_width", "wheel_radius", "meters_per_tick"}) {
    ASSERT_TRUE(p.count(key)) << key;
    EXPECT_GT(std::stod(p.at(key)), 0.0) << key;
  }
  EXPECT_EQ(p.at("vehicle"), "2");
  EXPECT_EQ(p.at("calibration_dir"), calibration_dir());
  EXPECT_EQ(p.at("status_topic"), "/mitt/dbw/status");
  EXPECT_EQ(p.at("command_topic"), "/mitt/dbw/command");

  mitt_hardware::MittSystem s;
  ASSERT_EQ(s.on_init(*h), CallbackReturn::SUCCESS);
  std::vector<std::string> state, command;
  for (const auto & i : s.export_state_interfaces()) {state.push_back(i.get_name());}
  for (const auto & i : s.export_command_interfaces()) {command.push_back(i.get_name());}
  // what the plugin exports is exactly what the URDF declares
  std::vector<std::string> urdf_state, urdf_command;
  for (const auto & j : h->joints) {
    for (const auto & i : j.state_interfaces) {urdf_state.push_back(j.name + "/" + i.name);}
    for (const auto & i : j.command_interfaces) {urdf_command.push_back(j.name + "/" + i.name);}
  }
  for (auto * v : {&state, &command, &urdf_state, &urdf_command}) {std::sort(v->begin(), v->end());}
  EXPECT_EQ(state, urdf_state);
  EXPECT_EQ(command, urdf_command);
  // ... and what ackermann_steering_controller and joint_state_broadcaster claim by name
  EXPECT_EQ(command, (std::vector<std::string>{
    "front_left_steer_joint/position", "front_right_steer_joint/position",
    "rear_left_wheel_joint/velocity", "rear_right_wheel_joint/velocity"}));
}

TEST(UrdfFromXacro, RealWithoutCalibrationDirIsRefusedByXacro)
{
  int status = 0;
  const auto out = xacro("sim:=false vehicle:=2", status);
  EXPECT_NE(status, 0) << out;
  EXPECT_NE(out.find("calibration_dir"), std::string::npos) << out;
}
