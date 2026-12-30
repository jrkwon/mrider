# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""Drive laps of the loop course in the twin, steered by Gazebo ground truth (pure pursuit).

SIM ONLY: it steers by the simulator's ground truth, which a vehicle does not have. It shows that
the course can be driven on the path Nav2 would plan (corners at the vehicle's planner radius), and
it drives the loop while slam_toolbox maps it - the >= 30 m loop-closure rehearsal of
docs/design/software.md section 8.

usage: ros2 run mitt_bench drive_course --ros-args -p vehicle:=2 -p out_dir:=<dir>
           [-p laps:=1.0] [-p speed:=0.5] [-p lookahead:=1.2] [-p course:=<course.yaml>]
           [-p path:=loop|straight|figure8] [-p length:=20.0]

  loop      laps of the course's centreline loop (corners at the planner radius)
  straight  `length` metres straight on from where the vehicle stands
  figure8   a closed figure-8 through where the vehicle stands, circles at the planner radius

It also logs the wheel odometry and the EKF's /odometry/filtered when they are published, and for
straight and figure8 compares them with the truth (mitt_bench/odometry.py).

Writes <out_dir>/trajectory.csv (t, x, y, yaw, cross-track error, then the two odometries) and
summary.yaml: lap time, the
largest cross-track error, and the smallest gap between the vehicle's footprint and a wall along
the path it actually drove.
"""

import bisect
from datetime import datetime
import math
import os

from ament_index_python.packages import get_package_share_directory
from geometry_msgs.msg import Twist
from rcl_interfaces.msg import ParameterDescriptor
from nav_msgs.msg import Odometry
import rclpy
from rclpy.node import Node
import yaml

from mitt_bench import course as courselib
from mitt_bench import odometry
from mitt_bench.sim_vs_real import _existing_dir, _git_state, _subscribe_truth


def _wrap(a):
    return math.atan2(math.sin(a), math.cos(a))


class DriveCourse(Node):

    def __init__(self):
        super().__init__('drive_course')

        def p(name, default):
            # dynamic typing: laps:=2 or speedup:=2 must not die for not being written 2.0
            return self.declare_parameter(
                name, default, ParameterDescriptor(dynamic_typing=True)).value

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
        self.mode = p('path', 'loop')
        self.length = float(p('length', 20.0))
        if self.mode not in ('loop', 'straight', 'figure8'):
            raise ValueError(f'path must be loop, straight or figure8, not {self.mode!r}')

        self.footprint, self.radius = courselib.vehicle_numbers(self.vehicle)
        self.path = None
        if self.mode == 'loop':
            self._set_path(self.course.loop_path(self.radius))
        self.odom = {'wheel': None, 'ekf': None}
        self.create_subscription(Odometry, '/ackermann_steering_controller/odometry',
                                 lambda m: self._on_odom('wheel', m), 10)
        self.create_subscription(Odometry, '/odometry/filtered', lambda m: self._on_odom('ekf', m), 10)

        self.truth = []
        self.gz = _subscribe_truth(gt_topic, gt_name, self.truth, self.get_logger(), with_yaw=True)
        if self.gz is None:
            raise RuntimeError(f'no ground truth on {gt_topic}: this script runs in the twin only')
        self.pub = self.create_publisher(Twist, cmd_topic, 10)
        self.idx, self.progress, self.t0, self.done = None, 0.0, None, False
        self.log = []
        self.get_logger().info(
            f'{self.course.name}: {self.mode}, corners at {self.radius:.2f} m '
            f'(vehicle {self.vehicle} planner radius), {self.speed} m/s')
        self.timer = self.create_timer(0.05, self.step)

    def _set_path(self, path, closed=True):
        self.path, self.closed = path, closed
        self.s = [0.0]
        for a, b in zip(path, path[1:]):
            self.s.append(self.s[-1] + math.dist(a[:2], b[:2]))
        self.total = courselib.path_length(path) if closed else self.s[-1]

    def _on_odom(self, key, msg):
        q = msg.pose.pose.orientation
        yaw = math.atan2(2 * (q.w * q.z + q.x * q.y), 1 - 2 * (q.y * q.y + q.z * q.z))
        self.odom[key] = (msg.pose.pose.position.x, msg.pose.pose.position.y, yaw)

    def _goal(self):
        """Distance along the path that ends the run."""
        if self.mode == 'loop':
            return self.laps * self.total
        return self.length if self.mode == 'straight' else self.total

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
        if self.path is None:                          # straight and figure8 start where it stands
            if self.mode == 'straight':                # run on past the end, so pursuit has a target
                self._set_path(courselib.straight_path(x, y, yaw, self.length + 3.0), closed=False)
            else:
                self._set_path(courselib.figure8_path(x, y, yaw, self.radius))
        n = len(self.path)

        def d2(i):
            return (self.path[i][0] - x) ** 2 + (self.path[i][1] - y) ** 2

        if self.idx is None:
            j = min(range(n), key=d2)
        else:
            # figure8 passes its own start halfway: search only ahead, never across to the other circle
            j = min(((self.idx + k) % n for k in range(-20, 200)), key=d2)
            ds = (self.s[j] - self.s[self.idx]) % self.total
            if ds < self.total / 2:                  # a backwards jump is noise, not progress
                self.progress += ds
        self.idx = j
        self.log.append((t, x, y, yaw, math.sqrt(d2(j)), self.odom['wheel'], self.odom['ekf']))
        if self.progress >= self._goal() or t - self.t0 > self.timeout:
            self.finish()
            return
        target = self.s[j] + self.lookahead
        k = (bisect.bisect_left(self.s, target % self.total) % n if self.closed
             else min(bisect.bisect_left(self.s, target), n - 1))
        tx, ty, _ = self.path[k]
        alpha = _wrap(math.atan2(ty - y, tx - x) - yaw)
        self.command(self.speed, self.speed * 2.0 * math.sin(alpha) / self.lookahead)

    def finish(self):
        for _ in range(5):
            self.command(0.0, 0.0)
        self.done = True
        poses, last = [], None
        for _, x, y, yaw, *_ in self.log:          # every 5 cm along what was driven
            if last is None or math.dist(last, (x, y)) >= 0.05:
                poses.append((x, y, yaw))
                last = (x, y)
        gap, where = courselib.clearance(poses, self.footprint, self.course.walls())
        completed = self.progress >= self._goal()
        summary = {
            'date': datetime.now().isoformat(timespec='seconds'),
            'commit': _git_state(_existing_dir(self.out_dir)),
            'course': os.path.basename(self.course_file),
            'path': self.mode,
            'vehicle': self.vehicle,
            'planner_radius_m': self.radius,
            'path_length_m': round(self._goal() / (self.laps if self.mode == 'loop' else 1), 3),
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
        if self.mode != 'loop':                       # the odometry gate's two runs
            truth = [(r[1], r[2], r[3]) for r in self.log]
            for key, col in (('wheel_odometry', 5), ('ekf_odometry', 6)):
                rows = [(t, e) for t, e in zip(truth, (r[col] for r in self.log)) if e is not None]
                summary[key] = (odometry.compare([a for a, _ in rows], [b for _, b in rows])
                                if len(rows) > 1 else 'not published')
        self.get_logger().info(f'done: {summary}')
        if self.out_dir:
            os.makedirs(self.out_dir, exist_ok=True)
            with open(os.path.join(self.out_dir, 'trajectory.csv'), 'w') as fh:
                fh.write('t,x,y,yaw,cross_track,odom_x,odom_y,odom_yaw,ekf_x,ekf_y,ekf_yaw\n')
                for row in self.log:
                    cells = [f'{v:.5f}' for v in row[:5]]
                    for est in row[5:]:
                        cells += [f'{v:.5f}' for v in est] if est else ['', '', '']
                    fh.write(','.join(cells) + '\n')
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
