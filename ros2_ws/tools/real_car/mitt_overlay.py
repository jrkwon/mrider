#!/usr/bin/env python3
"""RViz text overlays for the real-car demo: vehicle state (top left) and the map in use (top right).

    mitt_real.sh overlay        (MAP=<map.yaml> for AMCL, unset = live SLAM)
    python3 mitt_overlay.py --ros-args -p map_file:=/abs/map.yaml   (in a sourced shell)

Publishes rviz_2d_overlay_msgs/OverlayText (rviz_2d_overlay_plugins, the ROS 2 port of the
jsk_rviz_plugins OverlayText) at 2 Hz:
    /overlay/state   link, mode, faults, steering, speed, Nav2 goal
    /overlay/map     map file and source (AMCL or live SLAM), map size, AMCL pose and spread
mitt_real_monitor.rviz shows both. Position and colors travel in the message, so the RViz
displays need only the topic.

It also prints mode and fault changes and link gaps to its terminal, like status_watch.py did,
so it replaces that script in the terminator layout. Reads only: it publishes nothing to the car.
Status (~200 Hz) and command (100 Hz) arrive raw and only the latest is decoded, twice a second:
decoding all ~300 msg/s took ~60 % of a core and a link drop followed (2026-12-20 20:56).
Mode and fault changes are therefore sampled at 2 Hz (a 50 ms 'limit' flicker may not print).
Fault bits (mitt_msgs/DbwStatus): 1 angle, 2 setpoint stale, 4 at limit, 8 stall, 16 RC loss,
32 over-current.
"""
import math
import os
import time

import rclpy
import rclpy.executors
from rclpy.node import Node
from rclpy.qos import QoSProfile, DurabilityPolicy, ReliabilityPolicy, qos_profile_sensor_data
from rclpy.serialization import deserialize_message
from action_msgs.msg import GoalStatus, GoalStatusArray
from geometry_msgs.msg import PoseWithCovarianceStamped
from nav_msgs.msg import OccupancyGrid
from nav2_msgs.action import NavigateToPose
from rviz_2d_overlay_msgs.msg import OverlayText
from std_msgs.msg import ColorRGBA
from mitt_msgs.msg import DbwCommand, DbwStatus

MODES = {0: "ESTOP", 1: "MANUAL_RC", 2: "AUTONOMOUS"}
BITS = ((1, "angle"), (2, "stale"), (4, "limit"), (8, "STALL"), (16, "rc_loss"), (32, "overcurrent"))
GOAL = {GoalStatus.STATUS_ACCEPTED: "ACCEPTED", GoalStatus.STATUS_EXECUTING: "EXECUTING",
        GoalStatus.STATUS_CANCELING: "CANCELING", GoalStatus.STATUS_SUCCEEDED: "SUCCEEDED",
        GoalStatus.STATUS_CANCELED: "CANCELED", GoalStatus.STATUS_ABORTED: "ABORTED"}
LINK_LOST_S = 0.5  # mitt_hardware stops commanding after 250 ms without status


def rgba(r, g, b, a=1.0):
    return ColorRGBA(r=r, g=g, b=b, a=a)


WHITE = rgba(1.0, 1.0, 1.0)
BG = {"lost": rgba(0.45, 0.0, 0.0, 0.85), 0: rgba(0.55, 0.05, 0.05, 0.8),
      1: rgba(0.55, 0.40, 0.0, 0.8), 2: rgba(0.0, 0.40, 0.10, 0.8), "map": rgba(0.05, 0.10, 0.25, 0.8)}


def yaw_of(q):
    return math.atan2(2.0 * (q.w * q.z + q.x * q.y), 1.0 - 2.0 * (q.y * q.y + q.z * q.z))


class Overlay(Node):
    def __init__(self):
        super().__init__("mitt_overlay")
        self.map_file = self.declare_parameter("map_file", os.environ.get("MAP", "")).value
        self.status = None
        self.status_t = None
        self.status_n = 0
        self.rate_hz = 0.0
        self.rate_t0 = time.time()
        self.cmd = None
        self.last_key = None
        self.goal = None
        self.remaining = None
        self.grid = None
        self.amcl = None
        latched = QoSProfile(depth=1, durability=DurabilityPolicy.TRANSIENT_LOCAL,
                             reliability=ReliabilityPolicy.RELIABLE)
        self.status_raw = None
        self.cmd_raw = None
        self.create_subscription(DbwStatus, "/mitt/dbw/status", self.on_status, qos_profile_sensor_data, raw=True)
        self.create_subscription(DbwCommand, "/mitt/dbw/command", self.on_cmd, qos_profile_sensor_data, raw=True)
        self.create_subscription(GoalStatusArray, "/navigate_to_pose/_action/status", self.on_goal, latched)
        self.create_subscription(NavigateToPose.Impl.FeedbackMessage, "/navigate_to_pose/_action/feedback",
                                 self.on_feedback, 10)
        self.create_subscription(OccupancyGrid, "/map", self.on_map, latched)
        self.create_subscription(PoseWithCovarianceStamped, "/amcl_pose", self.on_amcl, latched)
        self.pub_state = self.create_publisher(OverlayText, "/overlay/state", 1)
        self.pub_map = self.create_publisher(OverlayText, "/overlay/map", 1)
        self.create_timer(0.5, self.on_timer)
        src = self.map_file or "live SLAM"
        print(time.strftime("%H:%M:%S"), "overlay up, map:", src, flush=True)

    # ---- inputs: keep the latest, do the work in the timer ----
    def on_status(self, raw):  # bytes: no decoding here, ~200 Hz
        now = time.time()
        if self.status_t is not None and now - self.status_t > 2.0:
            print(time.strftime("%H:%M:%S"), "LINK   status back after %.1f s" % (now - self.status_t), flush=True)
        self.status_raw, self.status_t = raw, now
        self.status_n += 1

    def on_cmd(self, raw):
        self.cmd_raw = raw

    def decode_latest(self):
        if self.status_raw is not None:
            m = self.status = deserialize_message(self.status_raw, DbwStatus)
            self.status_raw = None
            key = (m.mode, m.faults)
            if key != self.last_key:
                print(time.strftime("%H:%M:%S"), "CHANGE %-10s faults %-14s steer %+6.2f set %+6.2f deg"
                      % (MODES.get(m.mode, "?"), self.faults(m.faults), math.degrees(m.steering_angle),
                         math.degrees(m.steering_setpoint)), flush=True)
                self.last_key = key
        if self.cmd_raw is not None:
            self.cmd = deserialize_message(self.cmd_raw, DbwCommand)
            self.cmd_raw = None

    def on_goal(self, m):
        if m.status_list:
            self.goal = m.status_list[-1].status
            if self.goal != GoalStatus.STATUS_EXECUTING:
                self.remaining = None

    def on_feedback(self, m):
        self.remaining = m.feedback.distance_remaining

    def on_map(self, m):
        self.grid = m.info  # keep the header only, not the cells

    def on_amcl(self, m):
        self.amcl = m

    @staticmethod
    def faults(bits):
        return ",".join(name for bit, name in BITS if bits & bit) or "-"

    # ---- output ----
    def box(self, text, bg, left, width, height):
        o = OverlayText()
        o.action = OverlayText.ADD
        o.width, o.height = width, height
        o.horizontal_alignment = OverlayText.LEFT if left else OverlayText.RIGHT
        o.vertical_alignment = OverlayText.TOP
        o.horizontal_distance, o.vertical_distance = 10, 10
        o.bg_color, o.fg_color = bg, WHITE
        o.line_width = 2
        o.text_size = 13.0
        o.font = "DejaVu Sans Mono"
        o.text = text
        return o

    def on_timer(self):
        now = time.time()
        self.decode_latest()
        if now - self.rate_t0 >= 2.0:
            self.rate_hz = self.status_n / (now - self.rate_t0)
            self.status_n, self.rate_t0 = 0, now
        self.pub_state.publish(self.state_box(now))
        self.pub_map.publish(self.map_box())

    def state_box(self, now):
        s = self.status
        age = None if self.status_t is None else now - self.status_t
        if s is None or age > LINK_LOST_S:
            why = "never connected" if s is None else "no status for %.1f s" % age
            if age is not None and 2.0 < age < 2.6:
                print(time.strftime("%H:%M:%S"), "LINK   no status for 2 s (agent? Teensy? SwC KILL to reconnect)",
                      flush=True)
            lines = ["LINK   LOST (%s)" % why,
                     "       SwC KILL -> wait for LINK OK -> MANUAL -> AUTO"]
            bg = BG["lost"]
        else:
            lines = ["LINK   OK  %4.0f Hz" % self.rate_hz,
                     "MODE   %s" % MODES.get(s.mode, "? %d" % s.mode),
                     "FAULTS %s" % self.faults(s.faults),
                     "STEER  %+5.1f deg  (set %+5.1f)" % (math.degrees(s.steering_angle),
                                                         math.degrees(s.steering_setpoint)),
                     "SPEED  %+5.2f m/s" % s.wheel_speed
                     + ("  (cmd %+5.2f)" % self.cmd.speed if self.cmd is not None else "")]
            bg = BG.get(s.mode, BG[0])
        nav = GOAL.get(self.goal, "idle") if self.goal is not None else "idle"
        if self.remaining is not None:
            nav += "  %.1f m left" % self.remaining
        lines.append("NAV2   %s" % nav)
        return self.box("\n".join(lines), bg, True, 420, 22 * len(lines) + 12)

    def map_box(self):
        if self.map_file:
            lines = ["MAP    %s" % os.path.basename(self.map_file), "       AMCL on a saved map"]
        else:
            lines = ["MAP    live SLAM (slam_toolbox)", "       saving: mitt_real.sh savemap <name>"]
        g = self.grid
        lines.append("SIZE   %s" % ("%.1f x %.1f m @ %.2f m" % (g.width * g.resolution, g.height * g.resolution,
                                                                g.resolution) if g else "no /map yet"))
        if self.map_file:
            a = self.amcl
            if a is None:
                lines.append("POSE   waiting: 2D Pose Estimate in RViz")
            else:
                p, c = a.pose.pose, a.pose.covariance
                lines.append("POSE   x %+6.2f  y %+6.2f  yaw %+6.1f deg" % (p.position.x, p.position.y,
                                                                         math.degrees(yaw_of(p.orientation))))
                lines.append("SPREAD xy %.2f m  yaw %.1f deg" % (math.sqrt(max(c[0], c[7], 0.0)),
                                                               math.degrees(math.sqrt(max(c[35], 0.0)))))
        return self.box("\n".join(lines), BG["map"], False, 420, 22 * len(lines) + 12)


def main():
    rclpy.init()
    try:
        rclpy.spin(Overlay())
    except (KeyboardInterrupt, rclpy.executors.ExternalShutdownException):
        pass


if __name__ == "__main__":
    main()
