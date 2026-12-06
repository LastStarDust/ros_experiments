# cpp_message_flow_timesync_experiment

Can the ROS 2 message flow analysis of
[Bédard et al., *Message Flow Analysis with Complex Causal Links for Distributed ROS 2 Systems*](https://arxiv.org/abs/2204.10208)
link an output of a `message_filters::TimeSynchronizer` (ExactTime) node to **all** of its inputs?

**Yes, if the node emits the `message_link_partial_sync` annotation from its own code.**
`message_filters`, `rclcpp` and `ros2_tracing` stay unmodified. Without the annotation, the
analysis links each output only to the input whose subscription callback completed the pair,
because the synchronizer publishes from inside that callback.

## Experiment

`stamped_source` publishes the same `PointStamped` on `topic_a` and `topic_b` every 100 ms, with
`header.stamp` and `point.x` both set to the tick index. `time_sync` feeds the two topics to a
`TimeSynchronizer`, publishes each matched pair on `topic_c`, logs which ticks it used (the ground
truth), and emits the annotation at startup. `check_links.py` applies the analysis' link rules to
the trace and compares the result with that log.

Both inputs of a tick arrive well within one period. The analysis links each output to the latest
message received on each annotated input, which here is always the message the synchronizer matched
by stamp. If one input lagged by more than a period, that would no longer hold.

## Result

Rolling binaries on Ubuntu 26.04 (Dec 2026), Fast DDS 3.6.3, tracetools 9.0.0,
message_filters 8.0.5, 10 s run: **98/98** traced `topic_c` outputs are linked to exactly the two
inputs the synchronizer used (one callback→publication link and one partial-sync link each).
`time_sync` logged 105 pairs; the last few outputs were most likely published after tracing
stopped at shutdown.

In this repository's workspace, a built `message_filters_pr319` overlay is used instead of the
stock `message_filters`; it gives the same result.

## Files

| Path | What |
|---|---|
| `src/source_node.cpp` | `stamped_source`, adapted from `SourceNode` in the author's [test cases](https://github.com/christophebedard/ros2-message-flow-test-cases) (commit `844c48b`) |
| `src/test_node.cpp` | `time_sync`: the `TimeSynchronizer` node with the annotation |
| `include/cpp_message_flow_timesync_experiment/constants.hpp` | Topic names, message type, source period |
| `launch/launch.py` | Runs both nodes with Fast DDS for `length` seconds (default 10) while tracing, after the author's [ros2-message-flow-analysis](https://github.com/christophebedard/ros2-message-flow-analysis) examples |
| `scripts/check_links.py` | Computes the links from the trace and compares them with the `time_sync` log |

## Run

```bash
# Once, from the workspace root
rosdep install --from-paths src --ignore-src -y
colcon build --packages-up-to cpp_message_flow_timesync_experiment
source install/setup.bash
ros2 run tracetools status   # must print "Tracing enabled"

# Each run; the trace is written to the current directory
ros2 launch cpp_message_flow_timesync_experiment launch.py > timesync.log 2>&1
ros2 run cpp_message_flow_timesync_experiment check_links.py $(ls -d trace-fastdds-timesync-* | tail -1)/ timesync.log
```

`check_links.py` applies the rules of the Trace Compass incubator ROS 2 plugin, which implements
the paper's analysis:

* A publication made inside a subscription callback (from `rmw_take` to `callback_end`, same
  thread) is linked to that callback's message.
* For a publisher in an annotated `partial_sync` link, each annotated subscription is linked to its
  callback instance at the publication time or, if none, the previous one.
* A publication is matched to its reception by `rmw_publish.timestamp == rmw_take.source_timestamp`
  on the same topic.

To see the flows graphically, open the trace in Trace Compass with the Incubator's ROS 2 features
and run *Message Flow* on a `/topic_c` publication.
