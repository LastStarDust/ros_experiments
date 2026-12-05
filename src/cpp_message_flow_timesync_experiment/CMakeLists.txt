# ##################################################################################################
# CMake configuration for cpp_message_flow_timesync_experiment
# ##################################################################################################

cmake_minimum_required(VERSION 3.24)
project(cpp_message_flow_timesync_experiment VERSION 0.0.0 LANGUAGES C CXX)

# Default to C99
if(NOT CMAKE_C_STANDARD)
  set(CMAKE_C_STANDARD 99)
endif()

# Default to C++17 (the reused test-case code targets C++17)
if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()

# ##################################################################################################
# Dependencies
# ##################################################################################################

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rcpputils REQUIRED)
find_package(message_filters REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(tracetools REQUIRED)

# Test-case nodes from the article's author, reused unmodified (SourceNode, SyncOneToOneNode, utils):
# https://github.com/christophebedard/ros2-message-flow-test-cases
# Only the sources are fetched (SOURCE_SUBDIR does not exist, so the package itself is not built).
# Offline: -DFETCHCONTENT_SOURCE_DIR_ROS2_MESSAGE_FLOW_TESTCASES=/path/to/ros2-message-flow-test-cases
include(FetchContent)
FetchContent_Declare(ros2_message_flow_testcases
  GIT_REPOSITORY https://github.com/christophebedard/ros2-message-flow-test-cases.git
  GIT_TAG 844c48b543134f2ce1bca1ebb08aac7086418bec
  SOURCE_SUBDIR do-not-add-subdirectory
)
FetchContent_MakeAvailable(ros2_message_flow_testcases)

# The message link annotation tracepoints are in ros2_tracing >= 8.10 (rolling). On Jazzy, they
# come from jazzy/ros2_tracing_message_link.patch. Without them, the nodes build but cannot annotate.
set(HAVE_MESSAGE_LINK_TRACEPOINTS OFF)
get_target_property(_tracetools_include_dirs tracetools::tracetools INTERFACE_INCLUDE_DIRECTORIES)
foreach(_dir ${_tracetools_include_dirs})
  if(EXISTS "${_dir}/tracetools/tracetools.h")
    file(STRINGS "${_dir}/tracetools/tracetools.h" _match REGEX "message_link_partial_sync")
    if(_match)
      set(HAVE_MESSAGE_LINK_TRACEPOINTS ON)
    endif()
  endif()
endforeach()
if(NOT HAVE_MESSAGE_LINK_TRACEPOINTS)
  message(WARNING "tracetools has no message_link_* tracepoints: the 'annotate' parameter will have "
    "no effect. On Jazzy, build ros2_tracing with jazzy/ros2_tracing_message_link.patch.")
endif()

# ##################################################################################################
# Add compiler options
# ##################################################################################################

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options("$<$<CONFIG:Debug>:-g;-Wall;-Wextra;-Wpedantic>")
endif()

# ##################################################################################################
# Build targets
# ##################################################################################################

add_library(message_flow_testcases_utils STATIC
  "${ros2_message_flow_testcases_SOURCE_DIR}/src/utils.cpp"
)
target_include_directories(message_flow_testcases_utils PUBLIC
  "${ros2_message_flow_testcases_SOURCE_DIR}/include"
)
# The upstream utils.hpp/utils.cpp rely on <cstdint> and <stdexcept> being included transitively,
# which newer GCC versions no longer do
target_compile_options(message_flow_testcases_utils PUBLIC
  "SHELL:-include cstdint" "SHELL:-include stdexcept"
)
target_link_libraries(message_flow_testcases_utils PUBLIC rcpputils::rcpputils)

foreach(exe stamped_source stamped_relay time_sync)
  add_executable(${exe} "src/${exe}.cpp")
  target_link_libraries(${exe}
    message_flow_testcases_utils
    rclcpp::rclcpp
    message_filters::message_filters
    ${geometry_msgs_TARGETS}
    tracetools::tracetools
  )
endforeach()
if(HAVE_MESSAGE_LINK_TRACEPOINTS)
  target_compile_definitions(time_sync PRIVATE HAVE_MESSAGE_LINK_TRACEPOINTS)
endif()

# ##################################################################################################
# Install targets
# ##################################################################################################

install(DIRECTORY launch DESTINATION share/${PROJECT_NAME})

install(TARGETS
  stamped_source
  stamped_relay
  time_sync
  DESTINATION lib/${PROJECT_NAME}
)

install(PROGRAMS scripts/check_links.py DESTINATION lib/${PROJECT_NAME})

ament_package()
