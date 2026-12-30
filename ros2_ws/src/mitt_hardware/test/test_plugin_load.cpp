// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// ros2_control_node finds the plugin the same way: pluginlib, base class
// hardware_interface::SystemInterface, name mitt_hardware/MittSystem (mitt_ros2_control.xacro).
// A wrong class name in mitt_hardware.xml or a missing pluginlib export fails here, not forty
// lines up a vehicle bring-up log. CMakeLists.txt puts this package's install prefix on
// AMENT_PREFIX_PATH for the test, so it needs `colcon build` before `colcon test`.

#include <gtest/gtest.h>

#include <string>

#include "hardware_interface/system_interface.hpp"
#include "pluginlib/class_loader.hpp"

TEST(PluginLoad, ClassLoaderCreatesMittSystem)
{
  pluginlib::ClassLoader<hardware_interface::SystemInterface> loader(
    "hardware_interface", "hardware_interface::SystemInterface");
  ASSERT_TRUE(loader.isClassAvailable("mitt_hardware/MittSystem"));
  EXPECT_NE(loader.getClassLibraryPath("mitt_hardware/MittSystem").find("libmitt_hardware"),
            std::string::npos);
  // The instance is destroyed before the loader (declared after it).
  auto plugin = loader.createUniqueInstance("mitt_hardware/MittSystem");
  ASSERT_NE(plugin, nullptr);
}
