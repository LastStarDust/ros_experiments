# cpp_tracing_experiment

Can the ROS 2 message flow analysis of
[Bédard et al., *Message Flow Analysis with Complex Causal Links for Distributed ROS 2 Systems*](https://arxiv.org/abs/2204.10208)
link an output of a `message_filters::TimeSynchronizer` (ExactTime) node to **all** of its inputs?

**Yes, if the node emits the `message_link_partial_sync` annotation from its own code.**
`message_filters`, `rclcpp` and `ros2_tracing` stay unmodified. Without the annotation, the
analysis links each output only to the input whose subscription callback completed the pair,
because the synchronizer publishes from inside that callback.

## Experiment

`stamped_source` publishes the same `PointStamped` on `topic_a` and `topic_b` every 100 ms, with
`header.stamp` and `point.x` both set to the tick index. The `time_sync` node feeds the two topics
to a `TimeSynchronizer`, publishes each matched pair on `topic_c`, logs which ticks it used (the
ground truth), and emits the annotation at startup.

`time_sync` comes in three variants, which differ only in how its two subscription callbacks are
executed:

| Variant | Executor | Callback groups | `topic_a` / `topic_b` callbacks |
|---|---|---|---|
| `single_thread` | `SingleThreadedExecutor` | default group | one after the other, on one thread |
| `mutually_exclusive` | `MultiThreadedExecutor`, 2 threads | one mutually exclusive group per subscriber | in parallel; each subscription on one thread at a time |
| `reentrant` | `MultiThreadedExecutor`, 2 threads | one reentrant group for both | in parallel; a subscription can be handed to both threads at once |

Both inputs of a tick arrive well within one period. The analysis links each output to the latest
message received on each annotated input, which here is always the message the synchronizer matched
by stamp. If one input lagged by more than a period, that would no longer hold.

## Result

Rolling binaries on Ubuntu 26.04 (Dec 2026), Fast DDS 3.6.3, tracetools 9.0.0, 10 s run per
variant:

| Variant | Traced `topic_c` outputs linked to exactly the inputs the synchronizer used |
|---|---|
| `single_thread` | **96/96** |
| `mutually_exclusive` | **96/96** |
| `reentrant` | **96/96** |

Each output gets one callback→publication link and one partial-sync link. `time_sync` logged 103
pairs per run; the last few outputs were most likely published after tracing stopped at shutdown.

The `reentrant` variant is not reliable for the analysis. Both executor threads can try to take
the same message: one gets it, the other gets an empty take (`taken=0`) that is still traced. The
Trace Compass ROS 2 plugin does not filter these out, so the empty take replaces the real one and
that callback loses its link to the source; following an element there makes the *Message Flow*
view fail with a `NullPointerException`. This is a race: one run had 2 empty takes on `topic_a`,
the run above had none. The other two variants never produce empty takes, because each
subscription is served by one thread at a time.

These links were computed by applying the rules of the Trace Compass incubator ROS 2 plugin, which
implements the paper's analysis, to the trace:

* A publication made inside a subscription callback (from `rmw_take` to `callback_end`, same
  thread) is linked to that callback's message.
* For a publisher in an annotated `partial_sync` link, each annotated subscription is linked to its
  callback instance at the publication time or, if none, the previous one.
* A publication is matched to its reception by `rmw_publish.timestamp == rmw_take.source_timestamp`
  on the same topic.

In this repository's workspace, a built `message_filters_pr319` overlay is used instead of the
stock `message_filters`; it gives the same result.

### One tick of each variant in Trace Compass

The screenshots below each show a single tick, viewed as described in
[View the message flow in Trace Compass](#view-the-message-flow-in-trace-compass). The time graph
shows these elements:

* **Green bar:** the `source` timer callback, which publishes on `topic_a` and then on `topic_b`.
* **Red and purple bars:** the `topic_a` and `topic_b` subscription callbacks of `time_sync`.
* **Small mark on the `/topic_c` row:** the synchronized output.

The selected events in the table below each graph give the thread (`_vtid`) and the exact timing
of each callback.

**`single_thread`**: the two callbacks never overlap. `time_sync` has a single thread, so the
`topic_b` callback (35 µs) has to finish before the `topic_a` callback (137 µs) can start. The
`topic_a` callback completes the pair and publishes on `topic_c`. Both callbacks are still linked
to the output: `topic_a` directly, `topic_b` through the partial-sync annotation.

![single_thread: the two callbacks run one after the other on one thread](single-threaded-executor.png)

**`mutually_exclusive`**: the callbacks overlap. They run on two threads, and the `topic_b` callback
starts on thread 48130 before the `topic_a` callback on thread 48168 has ended (13 µs overlap).
Here `topic_b` completes the pair and publishes.

![mutually_exclusive: the callbacks overlap on two threads](multi-threaded-executor-mutually-exclusive.png)

**`reentrant`**: the callbacks also overlap, on threads 35075 (`topic_b`, 70 µs) and 35041
(`topic_a`, 259 µs), for 60 µs. This time `topic_a` completes the pair and publishes.

![reentrant: the callbacks overlap on two threads](multi-threaded-executor-reentrant-group.png)

These traces show how the analysis can be used in practice:

* **Checking a design choice.** The traces confirm that the executor change actually lets the two
  subscriptions run in parallel; reading the code alone would not tell you that.
* **Measuring the overlap.** They show how much of the callbacks really runs in parallel. The
  synchronizer matches messages and publishes while holding an internal mutex, so only the rest of
  each callback can overlap.
* **Following the output when the publisher changes.** With two threads, the subscription that
  completes the pair, and so the one that publishes, varies from tick to tick. Without the
  annotation, the flow from a `topic_c` output would sometimes reach only `topic_a` and sometimes
  only `topic_b`. With it, the *Message Flow* view always goes back through both inputs to the same
  `source` timer callback, so the end-to-end latency can be read from it directly.

## Files

| Path | What |
|---|---|
| `src/source_node.cpp` | `stamped_source`, adapted from `SourceNode` in the author's [test cases](https://github.com/christophebedard/ros2-message-flow-test-cases) (commit `844c48b`) |
| `src/test_node_single_thread.cpp`, `src/test_node_mutually_exclusive.cpp`, `src/test_node_reentrant.cpp` | The three `time_sync` variants (executables of the same names) |
| `include/cpp_tracing_experiment/constants.hpp` | Topic names, message type, source period |
| `launch/single_thread.launch.py`, `launch/mutually_exclusive.launch.py`, `launch/reentrant.launch.py` | Run `stamped_source` and one `time_sync` variant with Fast DDS for `length` seconds (default 10) while tracing, after the author's [ros2-message-flow-analysis](https://github.com/christophebedard/ros2-message-flow-analysis) examples |

## Run

```bash
# Once, from the workspace root
rosdep install --from-paths src --ignore-src -y
colcon build --packages-up-to cpp_tracing_experiment
source install/setup.bash
ros2 run tracetools status   # must print "Tracing enabled"

# Each run, one variant at a time; the trace is written to the current directory as
# trace-fastdds-timesync-<variant>-<time>/
ros2 launch cpp_tracing_experiment single_thread.launch.py
ros2 launch cpp_tracing_experiment mutually_exclusive.launch.py
ros2 launch cpp_tracing_experiment reentrant.launch.py
```

The `synced tick_0=k tick_1=k` lines printed by `time_sync` are the ground truth.

## View the message flow in Trace Compass

Install [Trace Compass](https://eclipse.dev/tracecompass/download.html) (it bundles its own Java)
and start it from a VS Code terminal in the devcontainer, which forwards a Wayland display:

```bash
mkdir -p ~/opt && cd ~/opt
curl -LO https://download.eclipse.org/tracecompass/stable/rcp/trace-compass-12.1.0-20260910-0849-linux.gtk.x86_64.tar.gz
tar xzf trace-compass-12.1.0-*.tar.gz && rm trace-compass-12.1.0-*.tar.gz
GDK_BACKEND=wayland ~/opt/trace-compass/tracecompass &
```

1. Add the ROS 2 features (once): *Help* → *Install New Software...*, enter
   `https://download.eclipse.org/tracecompass.incubator/master/repository/`, select
   *Trace Compass ROS 2 (Incubation)* under *Trace Types*, finish the wizard and restart.
   That site follows Trace Compass development; if the install fails on 12.1.0, use the
   [incubator build](https://download.eclipse.org/tracecompass.incubator/master/rcp/) instead,
   which already includes the ROS 2 features.
2. Import the trace: *File* → *Import...*, select the `trace-fastdds-timesync-<variant>-<time>/` directory,
   make sure it is checked in the tree, and click *Finish*.
3. Under *Traces*, select the trace, right-click → *Open As Experiment...* → *ROS 2 Experiment*.
4. Open the *Messages* view (`Ctrl+3`, type *Messages*). It shows the callbacks, publications and
   receptions of each node, with arrows for the links.
5. Click a `/topic_c` publication of `time_sync`, then the *Follow this element* button at the top
   right of the view.
6. Open the *Message Flow* view (`Ctrl+3`, *Message Flow (incubator) (ROS 2)*). The flow should
   reach both `topic_a` and `topic_b`, back to the same `source` timer callback.

Steps 2–6 follow the author's
[analysis instructions](https://github.com/christophebedard/ros2-message-flow-analysis#analysis).
