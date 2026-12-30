cmake_minimum_required(VERSION 3.8)
project(mitt_hardware)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(hardware_interface REQUIRED)
find_package(mitt_msgs REQUIRED)
find_package(pluginlib REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_lifecycle REQUIRED)

add_library(mitt_hardware SHARED src/mitt_system.cpp)
target_compile_features(mitt_hardware PUBLIC cxx_std_17)
target_include_directories(mitt_hardware PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include/${PROJECT_NAME}>)
ament_target_dependencies(mitt_hardware PUBLIC
  hardware_interface mitt_msgs pluginlib rclcpp rclcpp_lifecycle)

# ros2_control finds the plugin through this file (class mitt_hardware/MittSystem).
pluginlib_export_plugin_description_file(hardware_interface mitt_hardware.xml)

install(DIRECTORY include/ DESTINATION include/${PROJECT_NAME})
install(TARGETS mitt_hardware EXPORT export_mitt_hardware
  ARCHIVE DESTINATION lib LIBRARY DESTINATION lib RUNTIME DESTINATION bin)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  # The arithmetic, no ROS (include/mitt_hardware/dbw_mapping.hpp).
  ament_add_gtest(test_dbw_mapping test/test_dbw_mapping.cpp)
  target_include_directories(test_dbw_mapping PRIVATE include)
  # The plugin against the joints of mitt_ros2_control.xacro, on_init only (no ROS graph).
  ament_add_gtest(test_mitt_system_interfaces test/test_mitt_system_interfaces.cpp)
  target_link_libraries(test_mitt_system_interfaces mitt_hardware)
  # configure/activate/read/write against a fake Teensy in the same process. Its topics are
  # private (/mitt_hardware_test_<pid>/...) and it runs in domain 77 on loopback, so it cannot
  # reach a vehicle even from a shell set up for one (vehicles are domains 11-13, 98).
  ament_add_gtest(test_mitt_system_loop test/test_mitt_system_loop.cpp
    ENV ROS_DOMAIN_ID=77 ROS_LOCALHOST_ONLY=1
    TIMEOUT 90)
  target_link_libraries(test_mitt_system_loop mitt_hardware)
  # pluginlib finds mitt_hardware/MittSystem the way ros2_control_node does. Needs this package
  # installed (colcon build before colcon test); not linked to the library on purpose.
  ament_add_gtest(test_plugin_load test/test_plugin_load.cpp
    APPEND_ENV AMENT_PREFIX_PATH=${CMAKE_INSTALL_PREFIX})
  ament_target_dependencies(test_plugin_load hardware_interface pluginlib)
  # The arithmetic against the INSTALLED controller library (SteeringOdometry), not a copy of it.
  find_package(steering_controllers_library REQUIRED)
  ament_add_gtest(test_controller_roundtrip test/test_controller_roundtrip.cpp)
  target_include_directories(test_controller_roundtrip PRIVATE include)
  target_link_libraries(test_controller_roundtrip
    steering_controllers_library::steering_controllers_library)
  # The plugin against the real xacro (sim:=false vehicle:=2), parsed by hardware_interface.
  # Needs mitt_description installed and xacro on PATH; the calibration dir is this clone's.
  find_package(ament_index_cpp REQUIRED)
  get_filename_component(MITT_CALIBRATION_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../config/calibration" ABSOLUTE)
  ament_add_gtest(test_urdf_from_xacro test/test_urdf_from_xacro.cpp
    ENV MITT_CALIBRATION_DIR=${MITT_CALIBRATION_DIR}
    TIMEOUT 60)
  target_link_libraries(test_urdf_from_xacro mitt_hardware)
  ament_target_dependencies(test_urdf_from_xacro ament_index_cpp)
endif()

ament_export_targets(export_mitt_hardware HAS_LIBRARY_TARGET)
ament_export_dependencies(hardware_interface mitt_msgs pluginlib rclcpp rclcpp_lifecycle)
ament_package()
