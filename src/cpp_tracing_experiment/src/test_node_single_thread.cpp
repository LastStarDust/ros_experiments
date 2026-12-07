#include <memory>
#include <vector>

#include <rclcpp/rclcpp.hpp>

#include "message_filters/subscriber.hpp"
#include "message_filters/time_synchronizer.hpp"
#include "tracetools/tracetools.h"

#include "cpp_tracing_experiment/constants.hpp"

// Node purpose:
// - 2-to-1 node using message_filters::TimeSynchronizer (ExactTime policy),
// traced with ros2_tracing
//   to check what the ROS 2 message flow analysis (Bedard et al.,
//   arXiv:2204.10208) links an output message to.
//
// Logic summary:
// 1) Subscribes to topic_a and topic_b through message_filters::Subscriber,
//    publishes topic_c from inside the synchronizer callback (topic names in
//    constants.hpp).
// 2) Emits the message_link_partial_sync tracepoint once at startup, like the
//    author's PartialSyncNtoMNode does. The rcl subscription handles are taken
//    from the rclcpp::Subscription wrapped by message_filters::Subscriber
//    (getSubscriber()).
// 3) Logs the tick index (point.x) of the two synchronized input messages, as
//    ground truth to compare with the message flow analysis.
// 4) Variant "single thread": both subscribers are in the node's default
//    callback group and the node is spun by a SingleThreadedExecutor, so the
//    topic_a and topic_b callbacks run one after the other on one thread.

using message_flow_timesync::MsgT;

class TestNode : public rclcpp::Node {
public:
  TestNode()
      : Node("time_sync"),
        sub_0_(this, message_flow_timesync::kTopicA, rclcpp::QoS(10)),
        sub_1_(this, message_flow_timesync::kTopicB, rclcpp::QoS(10)),
        sync_(10, sub_0_, sub_1_) {
    pub_ = this->create_publisher<MsgT>(message_flow_timesync::kTopicC, 10);
    sync_.registerCallback(std::bind(&TestNode::sync_callback, this,
                                     std::placeholders::_1,
                                     std::placeholders::_2));

    RCLCPP_INFO(this->get_logger(), "TimeSynchronizer topics: %s, %s -> %s",
                message_flow_timesync::kTopicA, message_flow_timesync::kTopicB,
                message_flow_timesync::kTopicC);

    // Annotate the message link: every output on pub_ is caused by one message
    // from each of the two subscriptions. Without this, the analysis only links
    // an output to the input whose callback completed the pair.
    std::vector<const void *> link_subs = {
        sub_0_.getSubscriber()->get_subscription_handle().get(),
        sub_1_.getSubscriber()->get_subscription_handle().get(),
    };
    std::vector<const void *> link_pubs = {
        pub_->get_publisher_handle().get(),
    };
    TRACETOOLS_TRACEPOINT(message_link_partial_sync, link_subs.data(),
                          link_subs.size(), link_pubs.data(), link_pubs.size());
  }

private:
  void sync_callback(const MsgT::ConstSharedPtr &m0,
                     const MsgT::ConstSharedPtr &m1) {
    RCLCPP_INFO(this->get_logger(), "synced tick_0=%d tick_1=%d",
                static_cast<int>(m0->point.x), static_cast<int>(m1->point.x));
    MsgT out = *m0;
    pub_->publish(out);
  }

  message_filters::Subscriber<MsgT> sub_0_;
  message_filters::Subscriber<MsgT> sub_1_;
  message_filters::TimeSynchronizer<MsgT, MsgT> sync_;
  rclcpp::Publisher<MsgT>::SharedPtr pub_;
};

int main(int argc, char *argv[]) {
  rclcpp::init(argc, argv);
  // Keep the node alive: the executor only holds a weak reference to it
  auto node = std::make_shared<TestNode>();
  rclcpp::executors::SingleThreadedExecutor executor;
  executor.add_node(node);
  executor.spin();
  rclcpp::shutdown();
  return 0;
}
