# Copyright 2026 MRider contributors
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

r"""
The whole laptop stack of a real vehicle in one command.

    MITT_VEHICLE=2 source ros2_ws/setup_env.sh && export ROS_LOCALHOST_ONLY=0
    ros2 launch mitt_bringup real_stack.launch.py vehicle:=2                # drive with the pad
    ros2 launch mitt_bringup real_stack.launch.py vehicle:=2 axis_angular:=2  # F710 in D mode
    ros2 launch mitt_bringup real_stack.launch.py vehicle:=2 slam:=true     # build a map
    ros2 launch mitt_bringup real_stack.launch.py vehicle:=2 nav2:=true \
        localization:=true map:=/abs/map.yaml                              # drive a saved map

Team file (Track E/W, 2026-12-20). It adds NO node of its own. It starts what
the twin starts, from the same files, with use_sim_time false:

    real.launch.py          agent, robot_state_publisher, ros2_control_node with
                            mitt_hardware, twist_mux, rplidar, (usb_cam), spawners
    teleop.launch.py        joy + teleop_twist_joy            teleop:=true (default)
                            its pad arguments are passed through (axis_angular:=...)
    ekf.launch.py           odom -> base_link                 exactly once (ekf:=false: none):
      or slam.launch.py     + slam_toolbox (map -> odom)      slam:=true
      or localization...    + map_server + AMCL               localization:=true map:=
    nav2.launch.py          vehicle:= checks of its own       nav2:=true
    rviz2                   nav2_bringup's default view       rviz:=true

real.launch.py is not included but called: its _bringup() runs here, so its
refusals come first and alone. An include would start teleop, the EKF and the
rest beside a refusal and bury it under their logs, which is what real.launch.py
exists to prevent. For the same reason nav2.launch.py, whose checks raise, is
put first.

Refused (exit status 1, no node started):
  - slam:=true with localization:=true (two map -> odom publishers);
  - localization:=true without map:= an existing absolute path;
  - nav2:=true without slam:=true or localization:=true (Nav2 needs map -> odom);
  - ekf:=false with slam, localization or nav2 (they need odom -> base_link,
    and the controller's enable_odom_tf is false).

ekf:=false is real.launch.py + teleop.launch.py and nothing else: the node set
to record for the twin/vehicle comparison (docs/02_guide/04_simulation/
02_launch_check_guide.md section 2), which an extra EKF would make UNEXPECTED.

The pad: teleop.launch.py's defaults are an F710 in X mode (steering axis 3).
X mode needs the xpad driver, which the WSL2 kernel does not have; in D mode
the right stick's left-right is axis 2, so on WSL pass axis_angular:=2. Check
with `ros2 topic echo /joy`. joy 3.x reads the pad through SDL2 (evdev), so no
/dev/input/js0 is needed; joy_dev is SDL's device index.

Do not run this beside mitt_joy_direct: both command /mitt/dbw/command. If
mitt_hardware sees another publisher there it stops commanding (until it is
activated again), and two joy_nodes would read one pad.

camera:= defaults to false here (true in real.launch.py): nothing in this stack
reads the camera yet.
"""

import importlib.util
import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import (
    DeclareLaunchArgument,
    IncludeLaunchDescription,
    LogInfo,
    OpaqueFunction,
    Shutdown,
)
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


# teleop.launch.py's pad arguments, passed through when given. Empty default =
# teleop.launch.py's own default (an F710 in X mode).
TELEOP_PAD_ARGS = ("axis_linear", "axis_angular", "enable_button",
                   "enable_turbo_button", "scale_linear", "scale_linear_turbo",
                   "scale_angular")


def _real_launch_module():
    """mitt_bringup/launch/real.launch.py as a module, for its _bringup()."""
    path = os.path.join(get_package_share_directory("mitt_bringup"),
                        "launch", "real.launch.py")
    spec = importlib.util.spec_from_file_location("mitt_bringup_real_launch", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def _include(package, launch_file, **launch_arguments):
    return IncludeLaunchDescription(
        PythonLaunchDescriptionSource(os.path.join(
            get_package_share_directory(package), "launch", launch_file)),
        launch_arguments={k: str(v) for k, v in launch_arguments.items()}.items(),
    )


def _stack(context, *_args, **_kwargs):
    def arg(name):
        return LaunchConfiguration(name).perform(context)

    def on(name):
        return arg(name).strip().lower() in ("true", "1", "yes")

    slam, localization, nav2 = on("slam"), on("localization"), on("nav2")
    ekf = on("ekf")
    map_yaml = arg("map")
    if slam and localization:
        raise RuntimeError(
            "real_stack.launch.py will not start: slam:=true and "
            "localization:=true both publish map -> odom. Pick one.")
    if localization and not (os.path.isabs(map_yaml) and os.path.isfile(map_yaml)):
        raise RuntimeError(
            "real_stack.launch.py will not start: localization:=true needs "
            f"map:=/absolute/path/map.yaml of an existing file (got '{map_yaml}').")
    if nav2 and not (slam or localization):
        raise RuntimeError(
            "real_stack.launch.py will not start: nav2:=true needs map -> odom, "
            "so slam:=true or localization:=true map:=...")
    if not ekf and (slam or localization or nav2):
        raise RuntimeError(
            "real_stack.launch.py will not start: ekf:=false leaves nobody "
            "publishing odom -> base_link, which slam, localization and nav2 need.")

    # The vehicle: real.launch.py's own function, its preflight first.
    vehicle_actions = _real_launch_module()._bringup(context)
    if any(isinstance(a, Shutdown) for a in vehicle_actions):
        return vehicle_actions  # refused: its reasons, and nothing else

    actions = []
    if nav2:
        # First: nav2.launch.py raises on a wrong vehicle, domain or turning radius,
        # and that must happen before any process below is started.
        actions.append(_include("mitt_navigation", "nav2.launch.py",
                                vehicle=arg("vehicle"), use_sim_time="false"))
    if slam:
        actions.append(_include("mitt_navigation", "slam.launch.py",
                                use_sim_time="false", ekf="true"))
    elif localization:
        actions.append(_include("mitt_navigation", "localization.launch.py",
                                use_sim_time="false", map=map_yaml, ekf="true"))
    elif ekf:
        actions.append(_include("mitt_localization", "ekf.launch.py",
                                use_sim_time="false"))
    actions += vehicle_actions
    if on("teleop"):
        # Only the arguments given here; the rest keep teleop.launch.py's defaults.
        pad = {name: arg(name) for name in TELEOP_PAD_ARGS if arg(name)}
        actions.append(_include("mitt_control", "teleop.launch.py",
                                use_sim_time="false", joy_dev=arg("joy_dev"), **pad))
    if on("rviz"):
        actions.append(Node(
            package="rviz2",
            executable="rviz2",
            name="rviz2",
            arguments=["-d", os.path.join(get_package_share_directory("nav2_bringup"),
                                          "rviz", "nav2_default_view.rviz")],
            parameters=[{"use_sim_time": False}],
            output="screen",
        ))
    started = ["vehicle"] + [name for name, wanted in (
        ("nav2", nav2), ("slam", slam), ("localization", localization),
        ("ekf", ekf and not (slam or localization)), ("teleop", on("teleop")),
        ("rviz", on("rviz"))) if wanted]
    return [LogInfo(msg=f"[real_stack] vehicle {arg('vehicle')}: {', '.join(started)}")
            ] + actions


def generate_launch_description():
    return LaunchDescription([
        # -- passed to real.launch.py (same names, same meaning) ------------
        DeclareLaunchArgument(
            "vehicle", default_value="",
            description="REQUIRED. 1, 2, 3 or 88 - the number on the vehicle."),
        DeclareLaunchArgument("agent", default_value="true"),
        DeclareLaunchArgument("dbw_port", default_value="/dev/mitt_dbw"),
        DeclareLaunchArgument("dbw_baud", default_value="115200"),
        DeclareLaunchArgument("lidar", default_value="true"),
        DeclareLaunchArgument("lidar_port", default_value="/dev/mitt_lidar"),
        DeclareLaunchArgument(
            "camera", default_value="false",
            description="false here: nothing in this stack reads the camera yet."),
        DeclareLaunchArgument("camera_device", default_value="/dev/video0"),
        DeclareLaunchArgument("camera_info_url", default_value=""),
        DeclareLaunchArgument(
            "calibration_dir", default_value="",
            description="Directory with odom.yaml. Empty = REPO/config/calibration."),
        # -- this file's own -------------------------------------------------
        DeclareLaunchArgument("teleop", default_value="true",
                              description="joy + teleop_twist_joy (deadman LB)."),
        DeclareLaunchArgument("joy_dev", default_value="0",
                              description="joy_node device_id: SDL2's index of "
                                          "the pad (0 = the first), not jsN."),
    ] + [
        DeclareLaunchArgument(
            name, default_value="",
            description="Passed to teleop.launch.py. Empty = its default "
                        "(F710 X mode). D mode on WSL: axis_angular:=2.")
        for name in TELEOP_PAD_ARGS
    ] + [
        DeclareLaunchArgument(
            "ekf", default_value="true",
            description="false: no EKF (only with slam, localization and nav2 "
                        "false) = real.launch.py + teleop, the node set of the "
                        "twin comparison."),
        DeclareLaunchArgument("slam", default_value="false"),
        DeclareLaunchArgument("localization", default_value="false"),
        DeclareLaunchArgument("map", default_value="",
                              description="Absolute path of a saved map .yaml "
                                          "(localization:=true)."),
        DeclareLaunchArgument("nav2", default_value="false"),
        DeclareLaunchArgument("rviz", default_value="false"),
        OpaqueFunction(function=_stack),
    ])
