#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>

#include "rclcpp/rclcpp.hpp"

#include "cpp_message_flow_timesync_experiment/constants.hpp"

using message_flow_timesync::kPeriod;
using message_flow_timesync::MsgT;

/// \brief Source node ("timer-to-N" in the message flow paper): only publishes.
///
/// On every timer tick k, publishes the same message on topic_a and topic_b
/// (topic names in constants.hpp):
/// - header.stamp = k seconds, identical on both topics, so
///   message_filters' ExactTime policy can match them;
/// - point.x = k, the tick index, used as ground truth by
///   scripts/check_links.py.
///
/// A timer-to-N link needs no instrumentation: the analysis attributes the
/// published messages to the timer callback.
class SourceNode : public rclcpp::Node {
public:
  SourceNode() : Node("source") {
    pub_a_ = create_publisher<MsgT>(message_flow_timesync::kTopicA, 10);
    pub_b_ = create_publisher<MsgT>(message_flow_timesync::kTopicB, 10);
    timer_ = create_wall_timer(kPeriod,
                               std::bind(&SourceNode::timer_callback, this));
    RCLCPP_INFO(get_logger(), "Source topics: %s %s @ %ld ms",
                message_flow_timesync::kTopicA, message_flow_timesync::kTopicB,
                static_cast<long>(kPeriod.count()));
  }

private:
  /// Publish the message of the current tick on topic_a, then topic_b.
  void timer_callback() {
    MsgT msg;
    msg.header.stamp.sec = tick_;
    msg.header.frame_id = "tick";
    msg.point.x = tick_;
    pub_a_->publish(msg);
    pub_b_->publish(msg);
    ++tick_;
  }

  rclcpp::TimerBase::SharedPtr timer_;
  rclcpp::Publisher<MsgT>::SharedPtr pub_a_;
  rclcpp::Publisher<MsgT>::SharedPtr pub_b_;
  std::int32_t tick_ = 0;
};

int main(int argc, char *argv[]) {
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<SourceNode>());
  rclcpp::shutdown();
  return EXIT_SUCCESS;
}
