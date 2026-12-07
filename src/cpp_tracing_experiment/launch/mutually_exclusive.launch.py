# Based on example-4_partial_sync.launch.py from
# https://github.com/christophebedard/ros2-message-flow-analysis

"""
TimeSynchronizer 2-to-1 with message_link_partial_sync annotation: source(a,b) -> time_sync(ab->c).

time_sync variant: 2-thread executor, one mutually exclusive callback group per subscriber.

Both inputs of one tick are published together, so they arrive at time_sync well within one
period of each other.
"""

import os

import launch
import launch_ros
from tracetools_launch.action import Trace


def generate_launch_description():
    length_arg = launch.actions.DeclareLaunchArgument(
        'length', default_value='10.0', description='length of execution in seconds')
    return launch.LaunchDescription([
        length_arg,
        # eProsima Fast DDS
        launch.actions.SetEnvironmentVariable('RMW_IMPLEMENTATION', 'rmw_fastrtps_cpp'),
        Trace(
            session_name='trace-fastdds-timesync-mutually-exclusive',
            append_timestamp=True,
            base_path=os.getcwd(),
            events_kernel=[],
            events_ust=[
                'dds:*',
                'ros2:*',
            ],
        ),
        launch_ros.actions.Node(
            package='cpp_tracing_experiment',
            executable='stamped_source',
            output='screen',
        ),
        launch_ros.actions.Node(
            package='cpp_tracing_experiment',
            executable='test_node_mutually_exclusive',
            output='screen',
        ),
        # Shut down after some time, otherwise the system would run indefinitely
        launch.actions.TimerAction(
            period=launch.substitutions.LaunchConfiguration(length_arg.name),
            actions=[launch.actions.Shutdown(reason='stopping system')],
        ),
    ])
