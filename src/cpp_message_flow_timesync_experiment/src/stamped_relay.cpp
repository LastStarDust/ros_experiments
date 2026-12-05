// Copyright 2026 Giorgio Pintaudi
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// Author's SyncOneToOneNode (ros2_message_flow_testcases/sync_one_to_one.hpp), unmodified,
// instantiated with a stamped message. Same busy-wait work function as the author's
// sync_one_to_one_timestamp.cpp. Used to delay one input of the synchronizer.
#include <chrono>
#include <iostream>
#include <memory>

#include "geometry_msgs/msg/point_stamped.hpp"
#include "rclcpp/rclcpp.hpp"

#include "ros2_message_flow_testcases/sync_one_to_one.hpp"
#include "ros2_message_flow_testcases/utils.hpp"

int main(int argc, char * argv[])
{
  auto topics = utils::parse_single_topic_pair(argc, argv);
  auto wait = utils::parse_period(argc, argv, 2);
  if (!topics || !wait) {
    std::cerr << "USAGE: a b 50" << std::endl;
    return 1;
  }
  auto wait_time = std::chrono::milliseconds(wait.value());

  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<SyncOneToOneNode<geometry_msgs::msg::PointStamped>>(
    topics.value(),
    [wait_time]() {
      auto start = std::chrono::system_clock::now();
      while (std::chrono::system_clock::now() - start < wait_time) {
        // Do nothing
      }
    }));
  rclcpp::shutdown();
  return 0;
}
