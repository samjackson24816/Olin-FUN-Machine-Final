cmake_minimum_required(VERSION 3.20)
project(fun_core)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)
find_package(rclcpp_action REQUIRED)
find_package(fun_interfaces REQUIRED)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Brain: runs the scenes of docs/Script.md
add_executable(brain
  src/brain.cpp
  src/machine.cpp
  src/steps.cpp
  src/scenes/armed_button_scene.cpp
  src/scenes/aughhh_scene.cpp
  src/scenes/big_problem_scene.cpp
  src/scenes/dollar_eater_scene.cpp
  src/scenes/intro_scene.cpp
  src/scenes/lil_jokes_scene.cpp
  src/scenes/loop_scene.cpp
  src/scenes/press_button_scene.cpp
  src/scenes/punch_scene.cpp
  src/scenes/reboot_scene.cpp
  src/scenes/sliders_chord_scene.cpp
  src/scenes/sliders_scene.cpp
  src/scenes/startup_scene.cpp
  src/number_words.cpp
  src/pixel_art.cpp
  src/matrix_art.cpp
  src/scenes/reconciliation_scene.cpp
)
target_include_directories(brain PRIVATE include)
target_link_libraries(brain PRIVATE
  rclcpp::rclcpp
  rclcpp_action::rclcpp_action
  std_msgs::std_msgs
  ${fun_interfaces_TARGETS}
)
install(TARGETS brain DESTINATION lib/${PROJECT_NAME})



ament_package()
