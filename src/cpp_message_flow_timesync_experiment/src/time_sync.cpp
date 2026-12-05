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

#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <rclcpp/rclcpp.hpp>

#include "geometry_msgs/msg/point_stamped.hpp"
#include "message_filters/subscriber.hpp"
#include "message_filters/time_synchronizer.hpp"
#include "tracetools/tracetools.h"

#include "ros2_message_flow_testcases/utils.hpp"

// Node purpose:
// - 2-to-1 node using message_filters::TimeSynchronizer (ExactTime policy), traced with ros2_tracing
//   to check what the ROS 2 message flow analysis (Bedard et al., arXiv:2204.10208) links an output
//   message to.
//
// Logic summary:
// 1) Subscribes to topic_<x> and topic_<y> through message_filters::Subscriber, publishes topic_<z>
//    from inside the synchronizer callback (usage: "time_sync xy z").
// 2) With the ROS parameter `annotate` set to true, emits the message_link_partial_sync tracepoint
//    once, like the author's PartialSyncNtoMNode does. The rcl subscription handles are taken from
//    the rclcpp::Subscription wrapped by message_filters::Subscriber (getSubscriber()).
//    message_filters, rclcpp and ros2_tracing are not modified.
// 3) Logs the tick index (point.x) of the two synchronized input messages, as ground truth for
//    scripts/check_links.py.

using MsgT = geometry_msgs::msg::PointStamped;

class TimeSyncNode : public rclcpp::Node
{
public:
  explicit TimeSyncNode(const std::pair<std::vector<char>, std::vector<char>> & topics)
  : Node("time_sync"),
    sub_0_(this, std::string("topic_") + topics.first.at(0)),
    sub_1_(this, std::string("topic_") + topics.first.at(1)),
    sync_(sub_0_, sub_1_, 10)
  {
    pub_ = this->create_publisher<MsgT>(std::string("topic_") + topics.second.at(0), 10);
    sync_.registerCallback(
      std::bind(&TimeSyncNode::sync_callback, this, std::placeholders::_1, std::placeholders::_2));

    const bool annotate = this->declare_parameter<bool>("annotate", false);
    RCLCPP_INFO(
      this->get_logger(), "TimeSynchronizer topics: %c%c-%c, annotate=%s",
      topics.first.at(0), topics.first.at(1), topics.second.at(0), annotate ? "true" : "false");

    if (annotate) {
#ifdef HAVE_MESSAGE_LINK_TRACEPOINTS
      // Annotate message links (as in the author's PartialSyncNtoMNode)
      std::vector<const void *> link_subs = {
        static_cast<const void *>(sub_0_.getSubscriber()->get_subscription_handle().get()),
        static_cast<const void *>(sub_1_.getSubscriber()->get_subscription_handle().get()),
      };
      std::vector<const void *> link_pubs = {
        static_cast<const void *>(pub_->get_publisher_handle().get()),
      };
      TRACETOOLS_TRACEPOINT(
        message_link_partial_sync,
        link_subs.data(), link_subs.size(), link_pubs.data(), link_pubs.size());
#else
      RCLCPP_WARN(
        this->get_logger(),
        "annotate=true, but tracetools has no message_link_* tracepoints (see README)");
#endif
    }
  }

private:
  void sync_callback(const MsgT::ConstSharedPtr & m0, const MsgT::ConstSharedPtr & m1)
  {
    // Ground truth: which input messages (tick index in point.x) were synchronized
    RCLCPP_INFO(
      this->get_logger(), "synced tick_0=%d tick_1=%d",
      static_cast<int>(m0->point.x), static_cast<int>(m1->point.x));
    MsgT out = *m0;
    pub_->publish(out);
  }

  message_filters::Subscriber<MsgT> sub_0_;
  message_filters::Subscriber<MsgT> sub_1_;
  message_filters::TimeSynchronizer<MsgT, MsgT> sync_;
  rclcpp::Publisher<MsgT>::SharedPtr pub_;
};

int main(int argc, char * argv[])
{
  auto topics = utils::parse_topic_list_pair(argc, argv);
  if (!topics || topics.value().first.size() != 2 || topics.value().second.size() != 1) {
    std::cerr << "USAGE: xy z" << std::endl;
    return 1;
  }
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<TimeSyncNode>(topics.value()));
  rclcpp::shutdown();
  return 0;
}
