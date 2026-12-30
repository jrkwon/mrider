cmake_minimum_required(VERSION 3.8)
project(mitt_control)

find_package(ament_cmake REQUIRED)

install(DIRECTORY
  config
  launch
  DESTINATION share/${PROJECT_NAME}
)

# zero_sign_filter: -0.0 -> +0.0 between twist_mux and the controller (launch/twist_mux.launch.py)
install(PROGRAMS
  scripts/zero_sign_filter.py
  DESTINATION lib/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()
