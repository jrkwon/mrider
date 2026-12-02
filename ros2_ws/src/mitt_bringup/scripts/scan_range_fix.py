#!/usr/bin/env python3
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
Republish /scan_raw as /scan with a usable range_min / range_max.

WHY THIS EXISTS (found 2026-12-02 on an A1M8, firmware 1.20, rplidar_ros 2.1.4)
------------------------------------------------------------------------------
rplidar_ros asks the LiDAR which scan modes it supports and takes the mode's
max distance as LaserScan.range_max. Firmware 1.20 answers that query with an
empty list, so the driver publishes range_max = 0.0. Consumers that drop
points beyond range_max (laser_geometry, hence the Nav2 costmaps) would then
see nothing at all, and say nothing about it.

The same empty answer is why real.launch.py runs the driver with
angle_compensate off: with it on, the driver sizes an array from a garbage
sample rate and aborts with std::bad_array_new_length.

The real fix is newer LiDAR firmware. This node only touches a message whose
limits are unusable (range_max <= range_min), so on a fixed LiDAR it is a
plain relay and can be removed at leisure. The defaults are the twin's
(mitt_sensors.xacro: 0.15 m .. 12.0 m), so real and simulated /scan agree.
"""

import rclpy
from rclpy.executors import ExternalShutdownException
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from sensor_msgs.msg import LaserScan


class ScanRangeFix(Node):

    def __init__(self):
        super().__init__("scan_range_fix")
        self.range_min = self.declare_parameter("range_min", 0.15).value
        self.range_max = self.declare_parameter("range_max", 12.0).value
        self.warned = False
        self.pub = self.create_publisher(LaserScan, "scan", 10)
        self.create_subscription(
            LaserScan, "scan_raw", self.on_scan, qos_profile_sensor_data)

    def on_scan(self, msg):
        if not msg.range_max > msg.range_min:
            if not self.warned:
                self.get_logger().warn(
                    f"driver reports range_min={msg.range_min} "
                    f"range_max={msg.range_max}; publishing "
                    f"{self.range_min}..{self.range_max} instead. LiDAR "
                    "firmware too old for the driver's scan-mode query?")
                self.warned = True
            msg.range_min = self.range_min
            msg.range_max = self.range_max
        self.pub.publish(msg)


def main():
    rclpy.init()
    node = ScanRangeFix()
    try:
        rclpy.spin(node)
    except (KeyboardInterrupt, ExternalShutdownException):
        pass
    finally:
        node.destroy_node()
        rclpy.try_shutdown()


if __name__ == "__main__":
    main()
