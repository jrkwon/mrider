#!/usr/bin/env python3
"""Send one start pose to AMCL so that map->odom exists and RViz (Fixed Frame map) draws the map.

    python3 send_initial_pose.py X Y YAW      (m, m, rad; mitt_real.sh role loc runs it, INIT_POSE)

- Waits until AMCL itself subscribes to /initialpose. `ros2 topic pub -w 1` was not enough: RViz's
  SLAM panel also subscribes, matched first, and the one message never reached AMCL (2026-12-20 20:35).
- Does nothing if map->odom already exists: the user has set the pose with 2D Pose Estimate, and a
  start pose at the map origin must not overwrite it.
- Publishes 3 times, 0.5 s apart: AMCL takes the same pose again without harm.
"""
import math
import sys
import time

import rclpy
from rclpy.node import Node
from geometry_msgs.msg import PoseWithCovarianceStamped
from tf2_ros import Buffer, TransformListener


def main():
    x, y, yaw = (float(v) for v in sys.argv[1:4])
    rclpy.init()
    node = Node("mitt_send_initial_pose")
    tf_buffer = Buffer()
    TransformListener(tf_buffer, node)
    pub = node.create_publisher(PoseWithCovarianceStamped, "/initialpose", 10)

    def spin(seconds):
        end = time.time() + seconds
        while time.time() < end:
            rclpy.spin_once(node, timeout_sec=0.1)

    def amcl_subscribed():
        return any(i.node_name == "amcl" for i in node.get_subscriptions_info_by_topic("/initialpose"))

    deadline = time.time() + 120
    while not amcl_subscribed():
        if time.time() > deadline:
            print("AMCL never subscribed to /initialpose: use 2D Pose Estimate", flush=True)
            return 1
        spin(0.5)
    spin(1.5)  # let our publisher match AMCL's subscription, and fill the TF buffer
    if tf_buffer.can_transform("map", "odom", rclpy.time.Time()):
        print("map->odom already exists (pose set in RViz): start pose not sent", flush=True)
        return 0

    msg = PoseWithCovarianceStamped()
    msg.header.frame_id = "map"  # stamp 0: AMCL uses the latest odom
    msg.pose.pose.position.x = x
    msg.pose.pose.position.y = y
    msg.pose.pose.orientation.z = math.sin(yaw / 2)
    msg.pose.pose.orientation.w = math.cos(yaw / 2)
    cov = [0.0] * 36
    cov[0] = cov[7] = 0.25  # 0.5 m 1-sigma
    cov[35] = 0.07          # ~15 deg 1-sigma
    msg.pose.covariance = cov
    for _ in range(3):
        if tf_buffer.can_transform("map", "odom", rclpy.time.Time()):
            break  # AMCL took it (or the user set one meanwhile)
        pub.publish(msg)
        spin(0.5)
    spin(2.0)
    ok = tf_buffer.can_transform("map", "odom", rclpy.time.Time())
    print("start pose (%g, %g, %g) sent: map->odom %s" % (x, y, yaw, "up" if ok else "NOT up yet"), flush=True)
    node.destroy_node()
    rclpy.shutdown()
    return 0


if __name__ == "__main__":
    sys.exit(main())
