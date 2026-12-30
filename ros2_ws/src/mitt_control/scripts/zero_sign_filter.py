#!/usr/bin/env python3
# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""zero_sign_filter -- turn every -0.0 in the twist_mux output into +0.0.

twist_mux (cmd_vel_mux) -> this node -> ackermann_steering_controller/reference_unstamped

Why: the ackermann_steering_controller turns a twist into a steering angle as
atan(omega * L / v). With v = -0.0 and omega != 0 the quotient is an infinity of
the opposite sign, so a standing car steers the wrong way (2026-12-20 07:35,
vehicle 2: stick right -> +22.5 deg, i.e. left). The joy driver sends -0.0 at
the stick centre (scale x -0.0 stays -0.0 in teleop_twist_joy), and a planner
can send it at a direction change. -0.0 + 0.0 is +0.0 in IEEE 754, and every
other value, a real reverse speed included, passes unchanged.
"""
import rclpy
from geometry_msgs.msg import Twist
from rclpy.node import Node


def positive_zero(twist: Twist) -> Twist:
    out = Twist()
    for src, dst in ((twist.linear, out.linear), (twist.angular, out.angular)):
        dst.x = src.x + 0.0
        dst.y = src.y + 0.0
        dst.z = src.z + 0.0
    return out


class ZeroSignFilter(Node):
    def __init__(self):
        super().__init__("zero_sign_filter")
        self._pub = self.create_publisher(Twist, "cmd_vel_out", 10)
        self.create_subscription(Twist, "cmd_vel_in", self._cb, 10)

    def _cb(self, msg: Twist):
        self._pub.publish(positive_zero(msg))


def main():
    rclpy.init()
    node = ZeroSignFilter()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == "__main__":
    main()
