#!/usr/bin/env python3
"""Log mode and fault changes, and gaps in the command and status topics, one line each.

    python3 ros2_ws/tools/real_car/gap_watch.py | tee gap_watch.log      (in a sourced vehicle shell)

Lines:
    mode 2 faults 4 speed 0.18 angle +0.210 | cmd v 0.25 st 0.20   a change of mode or faults (status_watch.py
                                                        explains the numbers)
    COMMAND GAP arrival 0.34 s, sender stamps 0.01 s    nothing received for more than 0.2 s by the
                                                        monotonic clock; the stamps tell whether the
                                                        sender's clock moved as much
    VM/SCHED STALL 0.15 s                               the whole VM or this process stood still
Much lighter than a bag. Used for docs/03_validation/06_ros_stack/02_demo_runs_20261221.md.
"""
import datetime
import multiprocessing as mp
import os
import time

import rclpy
from rclpy.qos import qos_profile_sensor_data
from mitt_msgs.msg import DbwCommand, DbwStatus

GAP_S = 0.2


def log(*args):
    print(datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3], *args, flush=True)


def watch_stalls():
    """A separate process: a 5 ms sleep that takes over 100 ms means nothing was scheduled."""
    last = time.monotonic()
    while True:
        time.sleep(0.005)
        now = time.monotonic()
        if now - last > 0.1:
            log(f"VM/SCHED STALL {now - last:.2f} s load {os.getloadavg()[0]:.1f}")
        last = now


def main():
    mp.Process(target=watch_stalls, daemon=True).start()
    rclpy.init()
    node = rclpy.create_node("gap_watch")
    seen = {}
    state = {"mode": None, "cmd": None}

    def gap(name, msg):
        now = time.monotonic()
        stamp = msg.stamp.sec + msg.stamp.nanosec * 1e-9
        if name in seen and now - seen[name][0] > GAP_S:
            log(f"{name} GAP arrival {now - seen[name][0]:.2f} s, sender stamps "
                f"{stamp - seen[name][1]:.2f} s, load {os.getloadavg()[0]:.1f}")
        seen[name] = (now, stamp)

    def on_status(msg):
        gap("STATUS", msg)
        if (msg.mode, msg.faults) != state["mode"]:
            state["mode"] = (msg.mode, msg.faults)
            log(f"mode {msg.mode} faults {msg.faults} speed {msg.wheel_speed:.2f} "
                f"angle {msg.steering_angle:+.3f} | cmd {state['cmd']}")

    def on_command(msg):
        gap("COMMAND", msg)
        state["cmd"] = f"v {msg.speed:.2f} st {msg.steering_angle:.2f}"

    node.create_subscription(DbwStatus, "/mitt/dbw/status", on_status, qos_profile_sensor_data)
    node.create_subscription(DbwCommand, "/mitt/dbw/command", on_command, qos_profile_sensor_data)
    log("watch started")
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
