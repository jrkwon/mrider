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
Bring up a real MITT vehicle: micro-ROS agent + robot + controllers + sensors.

    MITT_VEHICLE=2 source ros2_ws/setup_env.sh
    ros2 launch mitt_bringup real.launch.py vehicle:=2

This is Track B, and it is sim.launch.py with Gazebo taken out. The table is
the whole design (ADR-SW4, docs/design/software.md 7):

    sim.launch.py                        real.launch.py
    -----------------------------------  -----------------------------------
    xacro sim:=true                      xacro sim:=false
    controller_manager inside Gazebo     ros2_control_node + mitt_hardware
    ros_gz_bridge  -> /scan              sensors.launch.py -> /scan
                   -> /camera/image_raw                    -> /camera/image_raw
                   -> /imu/data          the Teensy, through the agent
    twist_mux, both spawners             the same, from the same files
    use_sim_time true                    use_sim_time false

Everything above the hardware plugin is the SAME file in both columns:
mitt_controllers.yaml, twist_mux.yaml, the URDF. If a node ever has to be
added to one column only, above that line, that is the divergence the twin
exists to prevent.

WRITTEN 2026-11-16 AND NEVER RUN ON A VEHICLE
---------------------------------------------
On that date mitt_hardware did not exist and neither did the vehicle firmware,
so this file has been parsed and its refusals exercised, and nothing more. It
is here so that the day the plugin loads there is exactly one launch to debug,
and so the build pages stop naming a launch file nobody had written.

IT REFUSES TO START RATHER THAN START HALF A VEHICLE
----------------------------------------------------
Before any node runs it checks, and stops with the reason:

  1. `vehicle:=` is 1, 2, 3 or 88, and ROS_DOMAIN_ID in THIS shell is 10 + vehicle.
     Three vehicles share a room. The firmware of vehicle N asks for domain
     10 + N; a laptop in any other domain sees an empty graph and no error,
     and a laptop in a NEIGHBOUR's domain with localhost-only switched off
     drives the neighbour's car. See docs/design/software.md 3.4.
  2. mitt_hardware is installed. Without it ros2_control_node dies with a
     pluginlib error forty lines up the log.
  3. The Teensy's device node exists. A missing /dev/mitt_dbw otherwise
     shows up as an agent that waits forever in silence. The LiDAR and
     camera are checked the same way by sensors.launch.py, which this file
     includes - the sensor nodes are defined there, once, so they can be
     brought up on a bench without the rest of this.

THERE IS NO IMU DRIVER HERE, BECAUSE THE IMU IS NOT THE LAPTOP'S
---------------------------------------------------------------
The BNO085 is wired to the Teensy's second I2C bus and the firmware publishes
sensor_msgs/Imu on /imu/data in frame imu_link (decided 2026-11-16,
docs/design/sensors.md 3). It arrives through the micro-ROS agent with
/mitt/dbw/status, on the same link and the same clock. So no node below
mentions it - and a silent /imu/data is a firmware or wiring fault, not a
missing launch argument.
"""

import os
import sys

from ament_index_python.packages import (
    PackageNotFoundError,
    get_package_prefix,
    get_package_share_directory,
)

# One module for every launch file that needs a vehicle's numbers; it lives
# beside the files it reads (see its docstring).
sys.path.insert(0, os.path.join(
    get_package_share_directory("mitt_description"), "config"))
import vehicle_config  # noqa: E402
from launch import LaunchDescription
from launch.actions import (
    DeclareLaunchArgument,
    IncludeLaunchDescription,
    LogInfo,
    OpaqueFunction,
    RegisterEventHandler,
    Shutdown,
)
from launch.event_handlers import OnProcessExit
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import Command, LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue
from launch_ros.substitutions import FindPackageShare

# Vehicle N lives in ROS domain DOMAIN_BASE + N. Decided 2026-11-16,
# docs/design/software.md 3.4. The firmware and ros2_ws/setup_env.sh use the
# same rule; check 25 in scripts/check_docs.sh keeps the copies in step.
DOMAIN_BASE = vehicle_config.DOMAIN_BASE
# One list, kept in vehicle_config: 1, 2, 3 and 88 (a build outside the course).
VEHICLES = vehicle_config.VEHICLES


def _only_if_it_worked(what, why, then):
    """Chain `then` after a step, but ONLY if that step succeeded.

    Same helper as sim.launch.py, for the same reason: OnProcessExit fires on
    any exit, and a spawner fired at a controller_manager that never came up
    buries the first error under a second one.
    """
    def handler(event, _context):
        rc = event.returncode
        if rc == 0:
            return then
        return [
            LogInfo(msg=f"\n[bringup] {what} FAILED (exit {rc}).\n"
                        f"[bringup] {why}\n"
                        f"[bringup] Not starting what comes next - it would "
                        f"fail for a reason that is not the reason.\n"),
            Shutdown(reason=f"{what} failed with exit code {rc}"),
        ]
    return handler


def _refuse(problems):
    lines = "\n".join(f"[bringup]   - {p}" for p in problems)
    return [
        LogInfo(msg="\n[bringup] NOT STARTING THE VEHICLE.\n" + lines + "\n"),
        Shutdown(reason="real.launch.py preflight failed"),
    ]



def _bringup(context, *_args, **_kwargs):
    def arg(name):
        return LaunchConfiguration(name).perform(context)

    def on(name):
        return arg(name).lower() in ("true", "1", "yes")

    problems = []

    # -- 1. Which vehicle, and is this shell in its domain? -------------------
    vehicle = arg("vehicle")
    if vehicle not in [str(v) for v in VEHICLES]:
        problems.append(
            "vehicle:= must be 1, 2, 3 or 88 - the number on the vehicle you are "
            f"plugged into (got '{vehicle}'). There is no default on purpose.")
    else:
        want = str(DOMAIN_BASE + int(vehicle))
        have = os.environ.get("ROS_DOMAIN_ID", "")
        if have != want:
            problems.append(
                f"vehicle {vehicle} lives in ROS domain {want}, but this shell "
                f"has ROS_DOMAIN_ID='{have or 'unset'}'. In EVERY terminal: "
                f"MITT_VEHICLE={vehicle} source ros2_ws/setup_env.sh")

    # -- 2. Is the software this launch needs actually installed? -------------
    needed = [("mitt_hardware",
               "build the ros2_control plugin with 'colcon build --packages-up-to "
               "mitt_bringup' in ros2_ws, then source install/setup.bash")]
    if on("agent"):
        needed.append(("micro_ros_agent",
                       "built from source, docs/build/05-software.md 5.4. Or "
                       "run it yourself and pass agent:=false"))
    missing = set()
    for pkg, hint in needed:
        try:
            get_package_prefix(pkg)
        except PackageNotFoundError:
            missing.add(pkg)
            problems.append(f"package '{pkg}' is not installed - {hint}")

    # -- 3. Is the Teensy there? ----------------------------------------------
    # The LiDAR and camera are sensors.launch.py's to check.
    if on("agent") and not os.path.exists(arg("dbw_port")):
        problems.append(f"{arg('dbw_port')} does not exist - the Teensy. "
                        "udev rule: 05-software 5.6")

    # -- This vehicle's measured geometry ------------------------------------
    # config/vehicles/vehicle<N>.yaml over the estimates: in the URDF through
    # `xacro vehicle:=N`, and in the controller's own copy of the geometry
    # through a generated parameter file (mitt_description/config/
    # vehicle_config.py). Nav2 is not started here; nav2.launch.py takes the
    # same vehicle:= and does the same for its footprint and planner radius.
    controllers_file = None
    if vehicle in [str(v) for v in VEHICLES]:
        try:
            controllers_file = vehicle_config.controllers_for(
                vehicle,
                get_package_share_directory("mitt_description"),
                os.path.join(get_package_share_directory("mitt_control"),
                             "config", "mitt_controllers.yaml"))
        except (ValueError, PackageNotFoundError) as e:
            problems.append(str(e))

    if problems:
        return _refuse(problems)

    # ------------------------------------------------------------------------
    desc_pkg = FindPackageShare("mitt_description")
    ctrl_pkg = FindPackageShare("mitt_control")
    actions = []

    # -- Robot description: the ONE argument that differs from the twin ------
    robot_description = ParameterValue(
        Command([
            "xacro ",
            PathJoinSubstitution([desc_pkg, "urdf", "mitt.urdf.xacro"]),
            " sim:=false",
            " vehicle:=", vehicle,
        ]),
        value_type=str,
    )

    actions.append(Node(
        package="robot_state_publisher",
        executable="robot_state_publisher",
        output="screen",
        parameters=[{"robot_description": robot_description,
                     "use_sim_time": False}],
    ))

    # -- micro-ROS agent ------------------------------------------------------
    # The Teensy's node joins the graph through this process. It is started
    # here, not in a second terminal, because a vehicle bring-up without it is
    # a controller_manager whose hardware never answers. The DOMAIN is not set
    # here: the firmware names its own.
    if on("agent"):
        actions.append(Node(
            package="micro_ros_agent",
            executable="micro_ros_agent",
            name="micro_ros_agent",
            arguments=["serial", "--dev", arg("dbw_port"), "-b", arg("dbw_baud")],
            output="screen",
        ))

    # -- ros2_control: a controller_manager of our own -----------------------
    # In the twin this lives inside Gazebo. Here it is a process, loading
    # mitt_hardware/MittSystem from the URDF and THE SAME mitt_controllers.yaml
    # - or, once this vehicle has measured geometry, a generated copy of it
    # that differs in those five numbers and nothing else.
    actions.append(Node(
        package="controller_manager",
        executable="ros2_control_node",
        parameters=[
            {"robot_description": robot_description, "use_sim_time": False},
            controllers_file,
        ],
        output="screen",
    ))

    # -- Command arbitration: same include as the twin, wall clock -----------
    actions.append(IncludeLaunchDescription(
        PythonLaunchDescriptionSource([
            PathJoinSubstitution([ctrl_pkg, "launch", "twist_mux.launch.py"])
        ]),
        launch_arguments={"use_sim_time": "false"}.items(),
    ))

    # -- Sensors: what ros_gz_bridge stands in for ---------------------------
    # Defined in sensors.launch.py, once. It does its own preflight (package
    # installed, device present and openable) and refuses the same way.
    actions.append(IncludeLaunchDescription(
        PythonLaunchDescriptionSource([
            PathJoinSubstitution([FindPackageShare("mitt_bringup"), "launch",
                                  "sensors.launch.py"])
        ]),
        launch_arguments={
            "lidar": arg("lidar"),
            "lidar_port": arg("lidar_port"),
            "camera": arg("camera"),
            "camera_device": arg("camera_device"),
            "camera_info_url": arg("camera_info_url"),
            "rviz": "false",
        }.items(),
    ))

    # -- Controllers ----------------------------------------------------------
    # No wall-clock delay here, unlike the twin: that delay waits for Gazebo
    # to finish loading a world, and there is no world. What the spawner waits
    # for instead is the hardware plugin activating, which needs the Teensy.
    jsb_spawner = Node(
        package="controller_manager",
        executable="spawner",
        arguments=[
            "joint_state_broadcaster",
            "--controller-manager", "/controller_manager",
            "--controller-manager-timeout", "30",
        ],
        output="screen",
    )
    ackermann_spawner = Node(
        package="controller_manager",
        executable="spawner",
        arguments=[
            "ackermann_steering_controller",
            "--controller-manager", "/controller_manager",
            "--controller-manager-timeout", "30",
        ],
        output="screen",
    )
    actions += [
        jsb_spawner,
        RegisterEventHandler(
            OnProcessExit(
                target_action=jsb_spawner,
                on_exit=_only_if_it_worked(
                    "spawning joint_state_broadcaster",
                    "controller_manager did not come up. Scroll UP: the first "
                    "error is usually mitt_hardware failing to activate, which "
                    "means no DbwStatus - is the Teensy powered, is the agent "
                    "connected, is the firmware in this vehicle's domain?",
                    [ackermann_spawner],
                ),
            )
        ),
    ]
    return actions


def generate_launch_description():
    return LaunchDescription([
        DeclareLaunchArgument(
            "vehicle", default_value="",
            description="REQUIRED. 1, 2, 3 or 88 - the number on the vehicle. "
                        "Selects ROS domain 10 + vehicle."),
        DeclareLaunchArgument(
            "agent", default_value="true",
            description="Start the micro-ROS agent. false if you run it in "
                        "its own terminal to watch its log."),
        DeclareLaunchArgument("dbw_port", default_value="/dev/mitt_dbw"),
        DeclareLaunchArgument("dbw_baud", default_value="115200"),
        DeclareLaunchArgument("lidar", default_value="true"),
        DeclareLaunchArgument("lidar_port", default_value="/dev/mitt_lidar"),
        DeclareLaunchArgument("camera", default_value="true"),
        DeclareLaunchArgument("camera_device", default_value="/dev/mitt_camera"),
        DeclareLaunchArgument(
            "camera_info_url", default_value="",
            description="file:///abs/path/camera_front.yaml from the "
                        "calibration in 06-bench-test 6.7. Empty = "
                        "uncalibrated."),
        OpaqueFunction(function=_bringup),
    ])
