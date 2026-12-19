# Copyright 2026 MRider team contributors
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Compose the existing real bringup, EKF, SLAM and optional mapping RViz.

This launch starts no teleop, Nav2 or goal publisher. Real hardware activation
can still publish neutral DBW commands; firmware and calibration gates remain
in MittSystem. Configure and verify the vehicle before starting this launch.
"""

import os
import sys

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, IncludeLaunchDescription, OpaqueFunction
from launch.conditions import IfCondition
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare

sys.path.insert(0, os.path.join(
    get_package_share_directory('mitt_description'), 'config'))
import vehicle_config  # noqa: E402


def _mapping(context, *_args, **_kwargs):
    # Return no child action until both checks succeed. In particular, the
    # shared real launch's graceful refusal must not leave a separate SLAM
    # process running or turn an invalid vehicle/domain into exit status zero.
    raw_vehicle = LaunchConfiguration('vehicle').perform(context)
    try:
        vehicle = vehicle_config.parse_vehicle(raw_vehicle)
        if vehicle not in vehicle_config.VEHICLES:
            raise ValueError('mapping requires a real vehicle; vehicle 0 is simulation only')
        problem = vehicle_config.domain_problem(vehicle, os.environ.get('ROS_DOMAIN_ID', ''))
        if problem:
            raise ValueError(problem)
    except ValueError as error:
        raise RuntimeError(f'[mapping] will not start: {error}') from error

    # Includes share launch configurations. real -> sensors sets rviz=false;
    # capture the wrapper's choice before those children can overwrite it.
    captured_rviz = LaunchConfiguration('rviz').perform(context)
    real_arguments = {
        name: LaunchConfiguration(name).perform(context)
        for name in (
            'agent', 'dbw_port', 'dbw_baud', 'lidar', 'lidar_port',
            'camera', 'camera_device', 'camera_info_url',
        )
    }
    # The shared real launch accepts canonical vehicle strings (not "01").
    real_arguments['vehicle'] = str(vehicle)
    return [
        IncludeLaunchDescription(
            PythonLaunchDescriptionSource(PathJoinSubstitution([
                FindPackageShare('mitt_bringup'), 'launch', 'real.launch.py',
            ])),
            launch_arguments=real_arguments.items(),
        ),
        IncludeLaunchDescription(
            PythonLaunchDescriptionSource(PathJoinSubstitution([
                FindPackageShare('mitt_navigation'), 'launch', 'slam.launch.py',
            ])),
            # The existing SLAM launch owns the single included EKF instance.
            launch_arguments={'use_sim_time': 'false', 'ekf': 'true'}.items(),
        ),
        Node(
            package='rviz2', executable='rviz2', name='mapping_rviz',
            arguments=['-d', PathJoinSubstitution([
                FindPackageShare('mitt_bringup'), 'rviz', 'mapping.rviz',
            ])],
            parameters=[{'use_sim_time': False}],
            condition=IfCondition(captured_rviz),
            output='screen',
        ),
    ]


def generate_launch_description():
    """Expose the real launch arguments unchanged, plus optional RViz."""
    return LaunchDescription([
        DeclareLaunchArgument(
            'vehicle', default_value='',
            description=f'REQUIRED. Vehicle number in {vehicle_config.VEHICLES}. '
                        'Shell domain must be 10 + vehicle.'),
        DeclareLaunchArgument(
            'agent', default_value='true',
            description='Start micro-ROS agent; false only when an external agent is running.'),
        DeclareLaunchArgument('dbw_port', default_value='/dev/mitt_dbw'),
        DeclareLaunchArgument('dbw_baud', default_value='115200'),
        DeclareLaunchArgument('lidar', default_value='true'),
        DeclareLaunchArgument('lidar_port', default_value='/dev/mitt_lidar'),
        DeclareLaunchArgument('camera', default_value='true'),
        DeclareLaunchArgument('camera_device', default_value='/dev/mitt_camera'),
        DeclareLaunchArgument(
            'camera_info_url', default_value='',
            description='file:///abs/path/camera_front.yaml; empty means uncalibrated.'),
        DeclareLaunchArgument(
            'rviz', default_value='true',
            description='Open map/scan/TF/robot visualization; false for a headless session.'),
        OpaqueFunction(function=_mapping),
    ])
