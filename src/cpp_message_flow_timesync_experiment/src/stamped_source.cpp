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

// Author's SourceNode (ros2_message_flow_testcases/source.hpp), unmodified, instantiated with a
// stamped message. All topics published in the same timer tick get the same header.stamp, so
// message_filters' ExactTime policy can match them. point.x carries the tick index (ground truth).
#include <iostream>
#include <memory>

#include "geometry_msgs/msg/point_stamped.hpp"
#include "rclcpp/rclcpp.hpp"

#include "ros2_message_flow_testcases/source.hpp"
#include "ros2_message_flow_testcases/utils.hpp"

int main(int argc, char * argv[])
{
  auto topics = utils::parse_single_topic_list(argc, argv);
  auto period = utils::parse_period(argc, argv, 1);
  if (!topics || !period) {
    std::cerr << "USAGE: ab 100" << std::endl;
    return 1;
  }
  const uint64_t num_topics = topics.value().size();

  rclcpp::init(argc, argv);
  uint64_t calls = 0;
  rclcpp::spin(std::make_shared<SourceNode<geometry_msgs::msg::PointStamped>>(
    topics.value(),
    period.value(),
    [&calls, num_topics]() {
      // SourceNode calls the generator once per topic per tick, in topic order
      const uint64_t tick = calls++ / num_topics;
      geometry_msgs::msg::PointStamped msg;
      msg.header.stamp.sec = static_cast<int32_t>(1000 + tick);
      msg.header.frame_id = "tick";
      msg.point.x = static_cast<double>(tick);
      return msg;
    }));
  rclcpp::shutdown();
  return 0;
}
