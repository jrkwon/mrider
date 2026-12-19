cmake_minimum_required(VERSION 3.16)
project(mitt_hardware)

find_package(ament_cmake REQUIRED)
find_package(hardware_interface REQUIRED)
find_package(pluginlib REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_lifecycle REQUIRED)
find_package(mitt_msgs REQUIRED)

add_library(mitt_dbw_core STATIC src/dbw_core.cpp)
set_target_properties(mitt_dbw_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(mitt_dbw_core PUBLIC cxx_std_17)
target_include_directories(mitt_dbw_core PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)

add_library(mitt_system SHARED src/mitt_system.cpp)
target_compile_features(mitt_system PUBLIC cxx_std_17)
target_compile_options(mitt_system PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(mitt_system mitt_dbw_core)
ament_target_dependencies(mitt_system hardware_interface pluginlib rclcpp rclcpp_lifecycle mitt_msgs)
pluginlib_export_plugin_description_file(hardware_interface mitt_hardware.xml)

install(TARGETS mitt_dbw_core mitt_system EXPORT export_mitt_hardware
  ARCHIVE DESTINATION lib LIBRARY DESTINATION lib RUNTIME DESTINATION bin)
install(DIRECTORY include/ DESTINATION include)
install(DIRECTORY config DESTINATION share/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  find_package(ament_cmake_pytest REQUIRED)
  ament_add_gtest(test_dbw_core test/test_dbw_core.cpp)
  target_link_libraries(test_dbw_core mitt_dbw_core)
  ament_add_gtest(test_mitt_system test/test_mitt_system.cpp TIMEOUT 90)
  ament_target_dependencies(test_mitt_system hardware_interface pluginlib rclcpp rclcpp_lifecycle mitt_msgs)
  target_link_libraries(test_mitt_system mitt_system)
  # Never use a real vehicle domain or the default domain for transport tests.
  set_tests_properties(test_mitt_system PROPERTIES
    ENVIRONMENT "ROS_DOMAIN_ID=173;ROS_LOCALHOST_ONLY=1"
    RUN_SERIAL TRUE)
  ament_add_pytest_test(test_controller_round_trip test/test_controller_round_trip.py TIMEOUT 75)
  set_tests_properties(test_controller_round_trip PROPERTIES
    ENVIRONMENT "ROS_DOMAIN_ID=173;ROS_LOCALHOST_ONLY=1"
    RUN_SERIAL TRUE)
  ament_add_pytest_test(test_teleop_contract test/test_teleop_contract.py TIMEOUT 60)
  set_tests_properties(test_teleop_contract PROPERTIES
    ENVIRONMENT "ROS_DOMAIN_ID=173;ROS_LOCALHOST_ONLY=1"
    RUN_SERIAL TRUE)
endif()

ament_export_targets(export_mitt_hardware HAS_LIBRARY_TARGET)
ament_export_dependencies(hardware_interface pluginlib rclcpp rclcpp_lifecycle mitt_msgs)
ament_package()
