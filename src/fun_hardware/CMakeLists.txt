cmake_minimum_required(VERSION 3.20)
project(fun_hardware)

set(CMAKE_CXX_STANDARD 20)
add_compile_options(-Wall -Wextra)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_action REQUIRED)
find_package(std_msgs REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(fun_interfaces REQUIRED)
find_package(OpenCV REQUIRED COMPONENTS core imgproc videoio dnn)
include(FetchContent)

add_executable(teensy_node src/teensy_node.cpp src/serial_port.cpp)
target_include_directories(teensy_node PRIVATE include)
target_link_libraries(teensy_node rclcpp::rclcpp ${std_msgs_TARGETS} ${fun_interfaces_TARGETS})

add_executable(clip_player_node src/clip_player_node.cpp src/mpv_session.cpp src/media_process.cpp)
target_include_directories(clip_player_node PRIVATE include)
target_link_libraries(clip_player_node rclcpp::rclcpp rclcpp_action::rclcpp_action
  ${fun_interfaces_TARGETS})

add_executable(camera_node src/camera_node.cpp)
target_include_directories(camera_node PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(camera_node rclcpp::rclcpp ament_index_cpp::ament_index_cpp
  ${std_msgs_TARGETS} ${fun_interfaces_TARGETS} ${OpenCV_LIBS})

# Button LEDs: the rpi_ws281x library, at a fixed commit.
FetchContent_Declare(rpi_ws281x
  GIT_REPOSITORY https://github.com/jgarff/rpi_ws281x.git
  GIT_TAG 22f2e35012704845d82e06d2fa2e10fbc810ecaa
  EXCLUDE_FROM_ALL)
set(BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(BUILD_TEST OFF CACHE BOOL "" FORCE)
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)  # its CMakeLists is too old for new CMake otherwise
FetchContent_MakeAvailable(rpi_ws281x)
add_executable(button_led_node src/button_led_node.cpp)
target_include_directories(button_led_node PRIVATE ${rpi_ws281x_SOURCE_DIR})
target_link_libraries(button_led_node rclcpp::rclcpp ${fun_interfaces_TARGETS} ws2811)

# LED matrix: the rpi-rgb-led-matrix library, at a fixed commit. Only its lib/ folder is built
# (its own CMakeLists also builds Python bindings), with the file list of its lib/Makefile.
FetchContent_Declare(rgb_matrix
  GIT_REPOSITORY https://github.com/hzeller/rpi-rgb-led-matrix.git
  GIT_TAG a8dd6854580b7e2b18d0f697cec94415dd8824cd
  SOURCE_SUBDIR do-not-build)
FetchContent_MakeAvailable(rgb_matrix)
set(RGBM ${rgb_matrix_SOURCE_DIR}/lib)
add_library(rgbmatrix STATIC
  ${RGBM}/bdf-font.cc ${RGBM}/content-streamer.cc ${RGBM}/content-streamer-c.cc
  ${RGBM}/frame-sequence.cc ${RGBM}/frame-sequence-c.cc ${RGBM}/framebuffer.cc ${RGBM}/gpio.cc
  ${RGBM}/graphics.cc ${RGBM}/hardware-mapping.c ${RGBM}/led-matrix.cc ${RGBM}/led-matrix-c.cc
  ${RGBM}/multiplex-mappers.cc ${RGBM}/options-initialize.cc ${RGBM}/pixel-mapper.cc
  ${RGBM}/rp1/rp1_pio_backend.cc ${RGBM}/rp1/rp1_pio_support.c ${RGBM}/rp1/rp1_rio_backend.cc
  ${RGBM}/thread.cc)
set_target_properties(rgbmatrix PROPERTIES CXX_STANDARD 17)
target_compile_options(rgbmatrix PRIVATE -w)  # not our code: hide its warnings
target_include_directories(rgbmatrix SYSTEM PUBLIC ${rgb_matrix_SOURCE_DIR}/include
  PRIVATE ${RGBM}/rp1/rp1_pio_vendor/piolib/include ${RGBM}/rp1/rp1_pio_vendor/include)
target_link_libraries(rgbmatrix pthread rt m)
add_executable(matrix_node src/matrix_node.cpp)
target_link_libraries(matrix_node rclcpp::rclcpp ${fun_interfaces_TARGETS} rgbmatrix)

install(TARGETS teensy_node clip_player_node camera_node button_led_node matrix_node
  DESTINATION lib/${PROJECT_NAME})
install(DIRECTORY config models DESTINATION share/${PROJECT_NAME})

ament_package()
