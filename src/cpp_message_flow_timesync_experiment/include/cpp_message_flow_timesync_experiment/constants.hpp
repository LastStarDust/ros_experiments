#ifndef CPP_MESSAGE_FLOW_TIMESYNC_EXPERIMENT__CONSTANTS_HPP_
#define CPP_MESSAGE_FLOW_TIMESYNC_EXPERIMENT__CONSTANTS_HPP_

#include <chrono>

#include "geometry_msgs/msg/point_stamped.hpp"

namespace message_flow_timesync {

/// Message type on all topics: header.stamp lets message_filters match inputs,
/// point.x carries the source tick index (ground truth).
using MsgT = geometry_msgs::msg::PointStamped;

/// First synchronizer input, published by stamped_source.
inline constexpr const char *kTopicA = "topic_a";
/// Second synchronizer input, published by stamped_source.
inline constexpr const char *kTopicB = "topic_b";
/// Synchronizer output, published by time_sync.
inline constexpr const char *kTopicC = "topic_c";

/// Period of the source timer (10 Hz).
inline constexpr std::chrono::milliseconds kPeriod{100};

} // namespace message_flow_timesync

#endif // CPP_MESSAGE_FLOW_TIMESYNC_EXPERIMENT__CONSTANTS_HPP_
