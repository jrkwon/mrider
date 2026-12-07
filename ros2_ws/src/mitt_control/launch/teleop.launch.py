# Copyright 2026 Jaerock Kwon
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

"""
Joystick teleop for the MITT twin.

    ros2 launch mitt_control teleop.launch.py

Publishes Twist on cmd_vel_joy, which twist_mux forwards to the
ackermann_steering_controller reference topic.

twist_mux itself is NOT launched here - it is part of bringup
(mitt_control/launch/twist_mux.launch.py, included by sim.launch.py), because
autonomy needs it whether or not a joystick is connected. See that file.

The deadman button is deliberate and matches the real vehicle's philosophy:
nothing moves unless a human is actively holding it. On hardware the
equivalent guarantee is electrical, not software (docs/design/safety.md 1.2).

The pad is a Logitech F710 with its back slider in X mode (Xbox layout). The
button/axis map and the scales are launch arguments, so a pad that reports a
different map is fixed on the command line, not in this file:

    ros2 launch mitt_control teleop.launch.py use_sim_time:=false axis_angular:=2

require_enable_button is deliberately NOT an argument: the deadman is always on.
"""

from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue


def generate_launch_description():
    # true for the twin. On a vehicle pass use_sim_time:=false: there is no
    # /clock there, and a joystick node waiting on one never times anything out.
    use_sim_time = ParameterValue(
        LaunchConfiguration("use_sim_time"), value_type=bool)

    def as_int(name):
        return ParameterValue(LaunchConfiguration(name), value_type=int)

    def as_float(name):
        return ParameterValue(LaunchConfiguration(name), value_type=float)

    return LaunchDescription([
        DeclareLaunchArgument("joy_dev", default_value="0"),
        DeclareLaunchArgument("use_sim_time", default_value="true"),

        # Mapping for an Xbox-layout pad (F710 in X mode). Check yours with
        # `ros2 topic echo /joy` and override here; record the map per unit.
        DeclareLaunchArgument(
            "enable_button", default_value="4",
            description="Deadman button index (LB). Nothing moves unless held."),
        DeclareLaunchArgument(
            "enable_turbo_button", default_value="5",
            description="Turbo button index (RB)."),
        DeclareLaunchArgument(
            "axis_linear", default_value="1",
            description="Speed axis index (left stick, fore-aft)."),
        DeclareLaunchArgument(
            "axis_angular", default_value="3",
            description="Steering axis index (right stick, left-right)."),
        # Speed cap: 0.5 m/s at full stick is well under the 1.4 m/s
        # walking-speed cap. Raising scale_linear (or scale_linear_turbo) above
        # walking speed invalidates the safety case, which holds only at
        # <= walking speed (docs/design/safety.md).
        DeclareLaunchArgument(
            "scale_linear", default_value="0.5",
            description="m/s at full stick. Keep at or below walking speed."),
        DeclareLaunchArgument(
            "scale_linear_turbo", default_value="1.0",
            description="m/s at full stick with turbo held. Keep at or below "
                        "walking speed."),
        DeclareLaunchArgument(
            "scale_angular", default_value="0.8",
            description="rad/s at full stick."),

        Node(
            package="joy",
            executable="joy_node",
            name="joy_node",
            parameters=[{
                "device_id": LaunchConfiguration("joy_dev"),
                "deadzone": 0.05,
                "autorepeat_rate": 20.0,
                "use_sim_time": use_sim_time,
            }],
            output="screen",
        ),

        Node(
            package="teleop_twist_joy",
            executable="teleop_node",
            name="teleop_twist_joy_node",
            parameters=[{
                "use_sim_time": use_sim_time,
                # Deadman on button 4 (LB on an Xbox-style pad) by default.
                # Nothing moves without it held. Always required: deliberately
                # not a launch argument.
                "require_enable_button": True,
                "enable_button": as_int("enable_button"),
                "enable_turbo_button": as_int("enable_turbo_button"),
                "axis_linear.x": as_int("axis_linear"),
                # 0.5 m/s default: well under the 1.4 m/s cap (see above)
                "scale_linear.x": as_float("scale_linear"),
                "scale_linear_turbo.x": as_float("scale_linear_turbo"),
                "axis_angular.yaw": as_int("axis_angular"),
                "scale_angular.yaw": as_float("scale_angular"),
            }],
            remappings=[("/cmd_vel", "/cmd_vel_joy")],
            output="screen",
        ),
    ])
