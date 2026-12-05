# Based on example-4_partial_sync.launch.py and overhead/end_to_end_tracing.launch.py from
# https://github.com/christophebedard/ros2-message-flow-analysis

"""
TimeSynchronizer 2-to-1, input b lags input a by more than one period.

source(a,d) -> a ------------------------------> time_sync(ab->c)
            -> d -> relay -> e -> relay -> f -> relay -> b
"""

import os

import launch
import launch_ros
from tracetools_launch.action import Trace


def generate_launch_description():
    length_arg = launch.actions.DeclareLaunchArgument(
        'length', default_value='10.0', description='length of execution in seconds')
    annotate_arg = launch.actions.DeclareLaunchArgument(
        'annotate', default_value='false', description='emit message_link_partial_sync')
    relays = [
        launch_ros.actions.Node(
            package='cpp_message_flow_timesync_experiment',
            executable='stamped_relay',
            arguments=[src, dst, wait_ms],
            output='screen',
        )
        for src, dst, wait_ms in [('d', 'e', '40'), ('e', 'f', '40'), ('f', 'b', '40')]
    ]
    return launch.LaunchDescription([
        length_arg,
        annotate_arg,
        # Jazzy default middleware: eProsima Fast DDS
        launch.actions.SetEnvironmentVariable('RMW_IMPLEMENTATION', 'rmw_fastrtps_cpp'),
        Trace(
            session_name=['trace-fastdds-timesync-lag-annotate-',
                          launch.substitutions.LaunchConfiguration('annotate')],
            append_timestamp=True,
            base_path=os.getcwd(),
            events_kernel=[],
            events_ust=[
                'dds:*',
                'ros2:*',
            ],
        ),
        launch_ros.actions.Node(
            package='cpp_message_flow_timesync_experiment',
            executable='stamped_source',
            arguments=['ad', '100'],
            output='screen',
        ),
        *relays,
        launch_ros.actions.Node(
            package='cpp_message_flow_timesync_experiment',
            executable='time_sync',
            arguments=['ab', 'c'],
            parameters=[{'annotate': launch.substitutions.LaunchConfiguration('annotate')}],
            output='screen',
        ),
        # Shut down after some time, otherwise the system would run indefinitely
        launch.actions.TimerAction(
            period=launch.substitutions.LaunchConfiguration(length_arg.name),
            actions=[launch.actions.Shutdown(reason='stopping system')],
        ),
    ])
