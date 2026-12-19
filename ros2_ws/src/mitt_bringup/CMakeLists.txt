cmake_minimum_required(VERSION 3.8)
project(mitt_bringup)

find_package(ament_cmake REQUIRED)

install(DIRECTORY
  launch
  rviz
  DESTINATION share/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()

  # Functional tests: these assert behaviour, not style.
  find_package(ament_cmake_pytest REQUIRED)
  ament_add_pytest_test(test_vehicle_geometry test/test_vehicle_geometry.py TIMEOUT 120)
  ament_add_pytest_test(test_launch_refusal test/test_launch_refusal.py TIMEOUT 300)
  ament_add_pytest_test(test_mapping_launch test/test_mapping_launch.py TIMEOUT 300)
endif()

ament_package()
