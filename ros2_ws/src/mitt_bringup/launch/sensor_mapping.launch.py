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

"""Map from an existing real /scan using LiDAR odometry and the vehicle URDF."""

import os
from pathlib import Path
import sys

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, IncludeLaunchDescription, OpaqueFunction
from launch.conditions import IfCondition
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue
import xacro

DESCRIPTION = Path(get_package_share_directory('mitt_description'))
sys.path.insert(0, str(DESCRIPTION / 'config'))
import vehicle_config  # noqa: E402


def _sensor_mapping(context):
    vehicle = vehicle_config.parse_vehicle(LaunchConfiguration('vehicle').perform(context))
    if vehicle not in vehicle_config.VEHICLES:
        raise ValueError('sensor mapping requires a real vehicle')
    problem = vehicle_config.domain_problem(vehicle, os.environ.get('ROS_DOMAIN_ID'))
    if problem:
        raise ValueError(problem)

    model = xacro.process_file(
        str(DESCRIPTION / 'urdf' / 'mitt.urdf.xacro'),
        mappings={'vehicle': str(vehicle), 'sim': 'false'})
    nav_share = Path(get_package_share_directory('mitt_navigation'))
    slam_launch = nav_share / 'launch' / 'slam.launch.py'
    rviz_config = Path(get_package_share_directory('mitt_bringup')) / 'rviz' / 'mapping.rviz'
    return [
        Node(
            package='robot_state_publisher', executable='robot_state_publisher',
            parameters=[{'robot_description': ParameterValue(model.toxml(), value_type=str),
                         'use_sim_time': False}], output='screen'),
        Node(
            package='mitt_localization', executable='laser_odometry',
            parameters=[{'use_sim_time': False}], output='screen'),
        IncludeLaunchDescription(
            PythonLaunchDescriptionSource(str(slam_launch)),
            launch_arguments={'use_sim_time': 'false', 'ekf': 'false'}.items()),
        Node(
            package='rviz2', executable='rviz2', name='mapping_rviz',
            arguments=['-d', str(rviz_config)], parameters=[{'use_sim_time': False}],
            condition=IfCondition(LaunchConfiguration('rviz')), output='screen'),
    ]


def generate_launch_description():
    """Start laser odometry and SLAM alongside the vehicle's existing LiDAR driver."""
    return LaunchDescription([
        DeclareLaunchArgument('vehicle', description='Vehicle number matching ROS domain 10 + N.'),
        DeclareLaunchArgument('rviz', default_value='false', description='Open the mapping view.'),
        OpaqueFunction(function=_sensor_mapping),
    ])
