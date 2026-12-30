#!/usr/bin/env python3
"""Record a bag while the car is in AUTONOMOUS, by itself.

    mitt_real.sh autobag      (or: python3 autobag.py, in a sourced shell; BAG_DIR, MITT_VEHICLE)

- Starts `ros2 bag record` when /mitt/dbw/status shows mode AUTONOMOUS (2).
- Stops it when AUTONOMOUS has not been seen for AUTOBAG_HOLD_S seconds (default 10): leaving AUTO
  (SwC, E-stop) or the status link going away. AUTO again within that time keeps the same bag, so a
  short drop does not split a run.
- One bag per run: BAG_DIR/mitt_v<N>_auto_<date_time>. Ctrl-C stops a running recording cleanly.
"""
import os
import signal
import subprocess
import time

import rclpy
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from rclpy.serialization import deserialize_message
from mitt_msgs.msg import DbwStatus

AUTONOMOUS = 2
HOLD_S = float(os.environ.get("AUTOBAG_HOLD_S", "10"))
BAG_DIR = os.environ.get("BAG_DIR", os.path.expanduser("~/mitt_bags"))
VEHICLE = os.environ.get("MITT_VEHICLE", "2")
TOPICS = [
    "/scan", "/tf", "/tf_static", "/imu/data", "/odometry/filtered",
    "/ackermann_steering_controller/odometry", "/ackermann_steering_controller/reference_unstamped",
    "/mitt/dbw/status", "/mitt/dbw/command", "/joy", "/cmd_vel_joy", "/cmd_vel", "/joint_states",
    "/map", "/amcl_pose", "/initialpose", "/goal_pose", "/plan", "/local_plan",
]


def log(text):
    print(time.strftime("%H:%M:%S"), text, flush=True)


class AutoBag(Node):
    def __init__(self):
        super().__init__("mitt_autobag")
        self.proc = None
        self.path = None
        self.last_auto = 0.0
        self.started = 0.0
        # raw, decode only the latest twice a second: decoding all ~200 msg/s took ~35 % of a core
        self.raw = None
        self.raw_t = 0.0
        self.create_subscription(DbwStatus, "/mitt/dbw/status", self.on_status, qos_profile_sensor_data, raw=True)
        self.create_timer(0.5, self.on_timer)
        os.makedirs(BAG_DIR, exist_ok=True)
        log("waiting for AUTONOMOUS (records into %s, stops %g s after AUTO ends)" % (BAG_DIR, HOLD_S))

    def on_status(self, raw):
        self.raw, self.raw_t = raw, time.time()

    def on_timer(self):
        if self.raw is not None and time.time() - self.raw_t < 1.0:
            m = deserialize_message(self.raw, DbwStatus)
            self.raw = None
            if m.mode == AUTONOMOUS:
                self.last_auto = time.time()
                if self.proc is None:
                    self.start()
        if self.proc is None:
            return
        if self.proc.poll() is not None:
            log("ros2 bag record ended by itself (code %s): %s" % (self.proc.returncode, self.path))
            self.proc = None
            return
        if time.time() - self.last_auto > HOLD_S:
            self.stop("no AUTONOMOUS for %g s" % HOLD_S)

    def start(self):
        self.path = os.path.join(BAG_DIR, "mitt_v%s_auto_%s" % (VEHICLE, time.strftime("%Y%m%d_%H%M%S")))
        # own process group: Ctrl-C in this pane reaches us first, and we stop the recorder cleanly
        self.proc = subprocess.Popen(["ros2", "bag", "record", "-o", self.path] + TOPICS,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                     start_new_session=True)
        self.started = time.time()
        log("AUTONOMOUS: recording -> %s" % self.path)

    def stop(self, why):
        if self.proc is None:
            return
        self.proc.send_signal(signal.SIGINT)  # rosbag2 closes the file on SIGINT
        try:
            self.proc.wait(timeout=15)
        except subprocess.TimeoutExpired:
            self.proc.kill()
        log("stopped (%s), %.0f s: %s" % (why, time.time() - self.started, self.path))
        self.proc = None


def main():
    rclpy.init()
    node = AutoBag()
    try:
        while rclpy.ok():
            try:
                rclpy.spin_once(node, timeout_sec=0.5)
            except RuntimeError as e:  # one bad take (Teensy reboot, link glitch) must not end the recorder
                log("skipped a message: %s" % e)
    except KeyboardInterrupt:
        pass
    finally:
        node.stop("Ctrl-C")
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == "__main__":
    main()
