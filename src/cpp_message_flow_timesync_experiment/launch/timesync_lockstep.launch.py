# Based on example-4_partial_sync.launch.py from
# https://github.com/christophebedard/ros2-message-flow-analysis

"""TimeSynchronizer 2-to-1, inputs arrive in lockstep: source(a,b) -> time_sync(ab->c)."""

import os

import launch
import launch_ros
from tracetools_launch.action import Trace


def generate_launch_description():
    length_arg = launch.actions.DeclareLaunchArgument(
        'length', default_value='10.0', description='length of execution in seconds')
    annotate_arg = launch.actions.DeclareLaunchArgument(
        'annotate', default_value='false', description='emit message_link_partial_sync')
    return launch.LaunchDescription([
        length_arg,
        annotate_arg,
        # Jazzy default middleware: eProsima Fast DDS
        launch.actions.SetEnvironmentVariable('RMW_IMPLEMENTATION', 'rmw_fastrtps_cpp'),
        Trace(
            session_name=['trace-fastdds-timesync-lockstep-annotate-',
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
            arguments=['ab', '100'],
            output='screen',
        ),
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
