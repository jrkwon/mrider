# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""Drive laps of the loop course in the twin, steered by Gazebo ground truth (pure pursuit).

SIM ONLY: it steers by the simulator's ground truth, which a vehicle does not have. It shows that
the course can be driven on the path Nav2 would plan (corners at the vehicle's planner radius), and
it drives the loop while slam_toolbox maps it - the >= 30 m loop-closure rehearsal of
docs/design/software.md section 8.

usage: ros2 run mitt_bench drive_course --ros-args -p vehicle:=2 -p out_dir:=<dir>
           [-p laps:=1.0] [-p speed:=0.5] [-p lookahead:=1.2] [-p course:=<course.yaml>]

Writes <out_dir>/trajectory.csv (t, x, y, yaw, cross-track error) and summary.yaml: lap time, the
largest cross-track error, and the smallest gap between the vehicle's footprint and a wall along
the path it actually drove.
"""

import bisect
from datetime import datetime
import math
import os

from ament_index_python.packages import get_package_share_directory
from geometry_msgs.msg import Twist
import rclpy
from rclpy.node import Node
import yaml

from mitt_bench import course as courselib
from mitt_bench.sim_vs_real import _existing_dir, _git_state, _subscribe_truth


def _wrap(a):
    return math.atan2(math.sin(a), math.cos(a))


class DriveCourse(Node):

    def __init__(self):
        super().__init__('drive_course')

        def p(name, default):
            return self.declare_parameter(name, default).value

        share = get_package_share_directory('mitt_sim')
        self.course_file = p('course', os.path.join(share, 'config', 'courses', 'loop_course.yaml'))
        self.vehicle = int(p('vehicle', 2))
        self.speed = float(p('speed', 0.5))
        self.lookahead = float(p('lookahead', 1.2))
        self.laps = float(p('laps', 1.0))
        self.out_dir = p('out_dir', '')
        self.timeout = float(p('timeout_s', 400.0))
        cmd_topic = p('cmd_topic', '/ackermann_steering_controller/reference_unstamped')
        self.course = courselib.Course.load(self.course_file)
        gt_topic = p('gt_topic', f'/world/{self.course.name}/dynamic_pose/info')
        gt_name = p('gt_name', 'mitt')

        self.footprint, self.radius = courselib.vehicle_numbers(self.vehicle)
        self.path = self.course.loop_path(self.radius)
        self.s = [0.0]
        for a, b in zip(self.path, self.path[1:]):
            self.s.append(self.s[-1] + math.dist(a[:2], b[:2]))
        self.total = courselib.path_length(self.path)

        self.truth = []
        self.gz = _subscribe_truth(gt_topic, gt_name, self.truth, self.get_logger(), with_yaw=True)
        if self.gz is None:
            raise RuntimeError(f'no ground truth on {gt_topic}: this script runs in the twin only')
        self.pub = self.create_publisher(Twist, cmd_topic, 10)
        self.idx, self.progress, self.t0, self.done = None, 0.0, None, False
        self.log = []
        self.get_logger().info(
            f'{self.course.name}: {self.laps:g} lap(s) of {self.total:.1f} m, corners at '
            f'{self.radius:.2f} m (vehicle {self.vehicle} planner radius), {self.speed} m/s')
        self.timer = self.create_timer(0.05, self.step)

    def command(self, v, w):
        msg = Twist()
        msg.linear.x, msg.angular.z = float(v), float(w)
        self.pub.publish(msg)

    def step(self):
        if self.done:
            return
        if not self.truth:
            self.command(0.0, 0.0)
            return
        t, x, y, yaw = self.truth[-1]
        if self.t0 is None:
            self.t0 = t
        n = len(self.path)

        def d2(i):
            return (self.path[i][0] - x) ** 2 + (self.path[i][1] - y) ** 2

        if self.idx is None:
            j = min(range(n), key=d2)
        else:
            j = min(((self.idx + k) % n for k in range(-20, 200)), key=d2)
            ds = (self.s[j] - self.s[self.idx]) % self.total
            if ds < self.total / 2:                  # a backwards jump is noise, not progress
                self.progress += ds
        self.idx = j
        self.log.append((t, x, y, yaw, math.sqrt(d2(j))))
        if self.progress >= self.laps * self.total or t - self.t0 > self.timeout:
            self.finish()
            return
        k = bisect.bisect_left(self.s, (self.s[j] + self.lookahead) % self.total) % n
        tx, ty, _ = self.path[k]
        alpha = _wrap(math.atan2(ty - y, tx - x) - yaw)
        self.command(self.speed, self.speed * 2.0 * math.sin(alpha) / self.lookahead)

    def finish(self):
        for _ in range(5):
            self.command(0.0, 0.0)
        self.done = True
        poses, last = [], None
        for _, x, y, yaw, _ in self.log:           # every 5 cm along what was driven
            if last is None or math.dist(last, (x, y)) >= 0.05:
                poses.append((x, y, yaw))
                last = (x, y)
        gap, where = courselib.clearance(poses, self.footprint, self.course.walls())
        completed = self.progress >= self.laps * self.total
        summary = {
            'date': datetime.now().isoformat(timespec='seconds'),
            'commit': _git_state(_existing_dir(self.out_dir)),
            'course': os.path.basename(self.course_file),
            'vehicle': self.vehicle,
            'planner_radius_m': self.radius,
            'path_length_m': round(self.total, 3),
            'laps_asked': self.laps,
            'completed': bool(completed),
            'driven_m': round(self.progress, 3),
            'sim_time_s': round(self.log[-1][0] - self.t0, 2),
            'speed_cmd_m_s': self.speed,
            'max_cross_track_m': round(max(r[4] for r in self.log), 3),
            'min_wall_gap_m': round(gap, 3),
            'tightest_pose': [round(v, 3) for v in where] if where else None,
            'footprint': [[round(u, 3), round(v, 3)] for u, v in self.footprint],
        }
        self.get_logger().info(f'done: {summary}')
        if self.out_dir:
            os.makedirs(self.out_dir, exist_ok=True)
            with open(os.path.join(self.out_dir, 'trajectory.csv'), 'w') as fh:
                fh.write('t,x,y,yaw,cross_track\n')
                for row in self.log:
                    fh.write(','.join(f'{v:.5f}' for v in row) + '\n')
            with open(os.path.join(self.out_dir, 'summary.yaml'), 'w') as fh:
                yaml.safe_dump(summary, fh, sort_keys=False)


def main():
    rclpy.init()
    node = DriveCourse()
    try:
        while rclpy.ok() and not node.done:
            rclpy.spin_once(node, timeout_sec=0.1)
    finally:
        node.destroy_node()
        rclpy.shutdown()


if __name__ == '__main__':
    main()
