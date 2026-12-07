# ##################################################################################################
# CMake configuration for cpp_message_flow_timesync_experiment
# ##################################################################################################

cmake_minimum_required(VERSION 3.24)
project(cpp_message_flow_timesync_experiment VERSION 0.0.0 LANGUAGES C CXX)

# Default to C99
if(NOT CMAKE_C_STANDARD)
  set(CMAKE_C_STANDARD 99)
endif()

# Default to C++23
if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 23)
endif()

# ##################################################################################################
# Dependencies
# ##################################################################################################

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(message_filters REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(tracetools REQUIRED)

# ##################################################################################################
# Add compiler options
# ##################################################################################################

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options("$<$<CONFIG:Debug>:-g;-Wall;-Wextra;-Wpedantic>")
endif()

# ##################################################################################################
# Build targets
# ##################################################################################################

add_executable(stamped_source src/source_node.cpp)
set(TEST_NODES
  test_node_single_thread
  test_node_mutually_exclusive
  test_node_reentrant
)
foreach(exe ${TEST_NODES})
  add_executable(${exe} src/${exe}.cpp)
endforeach()

foreach(exe stamped_source ${TEST_NODES})
  target_include_directories(${exe} PRIVATE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
  )
  target_link_libraries(${exe}
    rclcpp::rclcpp
    message_filters::message_filters
    ${geometry_msgs_TARGETS}
    tracetools::tracetools
  )
endforeach()

# ##################################################################################################
# Install targets
# ##################################################################################################

install(DIRECTORY launch DESTINATION share/${PROJECT_NAME})

install(TARGETS
  stamped_source
  ${TEST_NODES}
  DESTINATION lib/${PROJECT_NAME}
)

ament_package()
