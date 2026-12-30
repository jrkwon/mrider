#!/usr/bin/env python3
"""Print /mitt/dbw/status: every mode or fault change at once, otherwise once a second.

    mitt_real.sh status      (or: python3 status_watch.py, in a sourced shell)

Fault bits (mitt_msgs/DbwStatus): 1 angle, 2 setpoint stale, 4 at limit, 8 stall, 16 RC loss,
32 over-current. A gap of more than 2 s is printed too: that is the micro-ROS link going away.
"""
import math
import time

import rclpy
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from mitt_msgs.msg import DbwStatus

MODES = {0: "ESTOP", 1: "MANUAL_RC", 2: "AUTONOMOUS"}
BITS = ((1, "angle"), (2, "stale"), (4, "limit"), (8, "STALL"), (16, "rc_loss"), (32, "overcurrent"))


class StatusWatch(Node):
    def __init__(self):
        super().__init__("mitt_status_watch")
        self.last_key = None
        self.last_print = 0.0
        self.last_msg = time.time()
        self.create_subscription(DbwStatus, "/mitt/dbw/status", self.on_status,
                                 qos_profile_sensor_data)
        self.create_timer(1.0, self.on_timer)

    def on_status(self, m):
        now = time.time()
        if now - self.last_msg > 2.0:
            print(time.strftime("%H:%M:%S"), "LINK   status back after %.1f s" % (now - self.last_msg),
                  flush=True)
        self.last_msg = now
        key = (m.mode, m.faults)
        if key == self.last_key and now - self.last_print < 1.0:
            return
        tag = "CHANGE" if key != self.last_key else "      "
        faults = ",".join(name for bit, name in BITS if m.faults & bit) or "-"
        print(time.strftime("%H:%M:%S"), tag, "%-10s faults %-14s steer %+6.2f set %+6.2f deg  ticks %d"
              % (MODES.get(m.mode, "?"), faults, math.degrees(m.steering_angle),
                 math.degrees(m.steering_setpoint), m.drive_ticks), flush=True)
        self.last_key = key
        self.last_print = now

    def on_timer(self):
        gap = time.time() - self.last_msg
        if 2.0 < gap < 3.0:
            print(time.strftime("%H:%M:%S"), "LINK   no status for 2 s (agent? Teensy? SwC KILL to reconnect)",
                  flush=True)


def main():
    rclpy.init()
    rclpy.spin(StatusWatch())


if __name__ == "__main__":
    main()
