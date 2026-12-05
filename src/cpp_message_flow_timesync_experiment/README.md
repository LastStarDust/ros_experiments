# cpp_message_flow_timesync_experiment

Can the ROS 2 message flow analysis of
[Bédard et al., *Message Flow Analysis with Complex Causal Links for Distributed ROS 2 Systems*](https://arxiv.org/abs/2204.10208)
link one output message to **all** of its inputs when the node uses
`message_filters::TimeSynchronizer` (ExactTime)?

Target: **ROS 2 Jazzy, eProsima Fast DDS (`rmw_fastrtps_cpp`)**.

## Short answer

* **Without annotation: no.** The synchronizer callback runs inside the callback of the input that
  completes the set, so the analysis only links the output to that one input.
* **With the `message_link_partial_sync` annotation, emitted from the node's own code: yes**, the
  output is linked to every input. `message_filters`, `rclcpp` and `ros2_tracing` do not need to be modified.
  On Jazzy, the tracepoint itself has to be added to ros2_tracing (see below). It is upstream from
  ros2_tracing 8.10 (rolling).
* **Limit:** the analysis takes, for each input, the most recent message *received* before the
  output. TimeSynchronizer matches by `header.stamp`. When one input lags the other by more than one
  period, the link points to the wrong message.

## Results (Jazzy, Fast DDS, 10 Hz, 10 s)

| Scenario | `annotate` | Input links per output | Linked inputs == inputs used by TimeSynchronizer |
|---|---|---|---|
| lockstep (inputs arrive together) | false | 1 | 0/99 (one input missing) |
| lockstep | true | 2 | **97/97** |
| lag (input b ~120 ms late) | false | 1 | 0/97 (one input missing) |
| lag | true | 2 | **0/97** (a(k+1) or later linked instead of a(k)) |

## Contents

| Path | What |
|---|---|
| `src/time_sync.cpp` | 2-to-1 `TimeSynchronizer` node, optional `message_link_partial_sync` annotation (parameter `annotate`) |
| `src/stamped_source.cpp` | Author's `SourceNode`, unmodified, with a `PointStamped` generator: same `header.stamp` on all topics of one tick |
| `src/stamped_relay.cpp` | Author's `SyncOneToOneNode`, unmodified, with a busy-wait, used to delay one input |
| `launch/timesync_lockstep.launch.py` | `source(a,b) -> time_sync(ab->c)` |
| `launch/timesync_lag.launch.py` | `source(a,d)`, `d -> relay -> e -> relay -> f -> relay -> b`, `time_sync(ab->c)` |
| `scripts/check_links.py` | Applies the Trace Compass link rules to a trace and compares with the node's ground truth |
| `jazzy/` | ros2_tracing (Jazzy) + patch adding the `message_link_*` tracepoints |

The launch files follow the author's
[ros2-message-flow-analysis](https://github.com/christophebedard/ros2-message-flow-analysis)
examples (`tracetools_launch` `Trace` action, `ros2:*` UST events). They set
`RMW_IMPLEMENTATION=rmw_fastrtps_cpp`. The author's
[test-case nodes](https://github.com/christophebedard/ros2-message-flow-test-cases) are fetched by
CMake at a pinned commit and reused as is.

## Setup (Jazzy)

```bash
sudo apt install lttng-tools liblttng-ust-dev liblttng-ctl-dev python3-lttng python3-babeltrace
# from the workspace root, with this repository in src/
vcs import src < src/ros_experiments/src/cpp_message_flow_timesync_experiment/jazzy/ros2_tracing.repos
git -C src/ros2_tracing apply \
  ../ros_experiments/src/cpp_message_flow_timesync_experiment/jazzy/ros2_tracing_message_link.patch
rosdep install --from-paths src --ignore-src -y
colcon build --packages-up-to cpp_message_flow_timesync_experiment tracetools_launch
source install/setup.bash
ros2 run tracetools status   # must print "Tracing enabled"
```

On rolling (ros2_tracing >= 8.10), skip the `vcs import` and `git apply` steps.
If tracetools has no `message_link_*` tracepoints, CMake prints a warning and `annotate:=true` only logs a warning.

## Run and check

```bash
lttng-sessiond --daemonize   # if no session daemon is running
export ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST
for s in lockstep lag; do for a in false true; do
  ros2 launch cpp_message_flow_timesync_experiment timesync_$s.launch.py annotate:=$a > ${s}_$a.log 2>&1
done; done

# Traces are written to the current directory: trace-fastdds-timesync-<scenario>-annotate-<a>-<time>/
ros2 run cpp_message_flow_timesync_experiment check_links.py trace-fastdds-timesync-lag-annotate-true-*/ lag_true.log
```

`check_links.py` loads the trace with `tracetools_analysis`/`tracetools_read`. It then applies the
rules of the Trace Compass incubator ROS 2 plugin, which is the paper's analysis:

* A subscription callback instance spans from `rmw_take` to `callback_end`. A publication on the same thread inside it is a callback→publication link.
* For an annotated `partial_sync` publisher, each annotated subscription is linked to the callback
  instance at the publication time or, if none, the previous one
  (`getWaitPartialSyncSegmentsBeforePublication`, `getPreviousSubCallbackInstanceInterval`).
* A publication is matched to its reception by `rmw_publish.timestamp == rmw_take.source_timestamp`
  on the same topic. With Jazzy's rmw-level tracepoints, no DDS fork is needed.

To view the flows in Trace Compass, open the trace folders, install the ROS 2 features of the
Trace Compass Incubator, and run *Message Flow* on a `/topic_c` publication.
