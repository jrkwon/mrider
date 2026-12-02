# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""The twin's side of the sim-vs-real comparison (Merge 2, docs/course/weeks/w12.md).

software.md 8 asks the twin's wheelbase, steering range, steering rate limit and
command latency to match the vehicle within 10 %. This drives the running twin,
measures each of them and the full-lock turning radius they add up to:

  wheelbase        read back from the URDF the twin is running
  turning radius   base_link circle at full lock, left and right. Fitted to the
                   Gazebo ground-truth pose (what chalk on the floor measures)
                   and to the controller's odometry (lab4's method)
  steering range   settled steer-joint angles at full lock, and the bicycle angle
  steering rate    10-90 % slew of the bicycle angle on each lock-to-lock change
  command latency  command change -> first steering motion, p50 and p95

With the twin up (ros2 launch mitt_bringup sim.launch.py vehicle:=2):

    ros2 run mitt_bench sim_vs_real --ros-args -p out_dir:=<dir> \\
        -p real_radius_left:=2.15 -p real_radius_right:=2.085

It publishes straight onto the controller's reference topic, so teleop and Nav2
must not be running. It always runs on sim time; about 2 minutes of it.
"""

import csv
import math
import os
import subprocess
import time
from datetime import datetime

from geometry_msgs.msg import Twist
from nav_msgs.msg import Odometry
from rcl_interfaces.msg import ParameterDescriptor
import rclpy
from rclpy.executors import ExternalShutdownException
from rclpy.node import Node
from rclpy.parameter import Parameter
from rclpy.qos import DurabilityPolicy, QoSProfile, ReliabilityPolicy
from sensor_msgs.msg import JointState
from std_msgs.msg import String
import yaml

from mitt_bench import analysis

ANY_TYPE = ParameterDescriptor(dynamic_typing=True)

# Vehicle numbers to compare against. NaN = not measured on the vehicle yet.
REAL_KEYS = (
    'real_wheelbase',        # m
    'real_radius_left',      # m, base_link at full left lock (calibration.md 1.5)
    'real_radius_right',     # m
    'real_steer_deg',        # deg, road-wheel angle at full lock
    'real_steer_rate',       # rad/s, road-wheel slew
    'real_latency_p95_ms',   # ms, command -> wheel motion
)

TOLERANCE_PCT = 10.0         # software.md 8


def _stamp(msg):
    return msg.header.stamp.sec + msg.header.stamp.nanosec * 1e-9


def _twist(v, w):
    msg = Twist()
    msg.linear.x = float(v)
    msg.angular.z = float(w)
    return msg


def _within(samples, t0, t1):
    return [s for s in samples if t0 <= s[0] < t1]


def _finite(x):
    return x is not None and math.isfinite(x)


def _subscribe_truth(topic, name, sink, log, with_yaw=False):
    """Append (t, x, y) - or (t, x, y, yaw) - of Gazebo entity `name` to sink.

    Returns the gz node, or None.
    """
    try:
        from gz.msgs10.pose_v_pb2 import Pose_V
        from gz.transport13 import Node as GzNode
    except ImportError as e:
        log.warning(f'no Gazebo transport bindings ({e}); radius from odometry only')
        return None

    def on_poses(msg):
        for pose in msg.pose:
            if pose.name == name:
                t = msg.header.stamp.sec + msg.header.stamp.nsec * 1e-9
                if with_yaw:
                    q = pose.orientation
                    yaw = math.atan2(2 * (q.w * q.z + q.x * q.y), 1 - 2 * (q.y * q.y + q.z * q.z))
                    sink.append((t, pose.position.x, pose.position.y, yaw))
                else:
                    sink.append((t, pose.position.x, pose.position.y))
                return

    node = GzNode()
    if not node.subscribe(Pose_V, topic, on_poses):
        log.warning(f'cannot subscribe to {topic}; radius from odometry only')
        return None
    return node


def _existing_dir(path):
    """`path`, or its nearest ancestor that exists: out_dir is created only at the end."""
    path = os.path.abspath(path or os.getcwd())
    while not os.path.isdir(path) and os.path.dirname(path) != path:
        path = os.path.dirname(path)
    return path


def _csv_row(row):
    """Floats to 5 decimals: 10 us and 10 um, a third of repr's size."""
    return [f'{v:.5f}' if isinstance(v, float) else v for v in row]


def _git_state(path):
    """Short commit of the checkout at `path`, with -dirty for uncommitted tracked changes."""
    try:
        head = subprocess.run(['git', '-C', path, 'rev-parse', '--short', 'HEAD'],
                              capture_output=True, text=True, timeout=5)
        if head.returncode != 0:
            return None
        dirty = subprocess.run(['git', '-C', path, 'status', '--porcelain',
                                '--untracked-files=no'],
                               capture_output=True, text=True, timeout=5)
        return head.stdout.strip() + ('-dirty' if dirty.stdout.strip() else '')
    except (OSError, subprocess.SubprocessError):
        return None


class SimVsReal(Node):
    """Collects samples while it drives the twin. The arithmetic is in analysis.py."""

    def __init__(self):
        super().__init__('sim_vs_real', parameter_overrides=[
            Parameter('use_sim_time', Parameter.Type.BOOL, True)])

        def num(name, default):
            return float(self.declare_parameter(name, default, ANY_TYPE).value)

        self.speed = num('speed', 0.5)            # m/s on the circles
        self.yaw_rate = num('yaw_rate', 2.0)      # rad/s: asks for 0.25 m, so steering saturates
        self.circle_s = num('circle_s', 30.0)     # sim s per full-lock circle
        self.settle_s = num('settle_s', 3.0)
        self.steps = int(num('steps', 10))        # lock-to-lock changes timed for rate, latency
        self.step_s = num('step_s', 2.0)
        self.step_speed = num('step_speed', 0.08)  # creep: steering slew does not need speed
        self.move_threshold = math.radians(num('move_threshold_deg', 0.5))
        self.ready_timeout = num('ready_timeout_s', 120.0)
        self.joint_names = list(self.declare_parameter(
            'steer_joints', ['front_left_steer_joint', 'front_right_steer_joint']).value)
        cmd_topic = self.declare_parameter(
            'cmd_topic', '/ackermann_steering_controller/reference_unstamped').value
        odom_topic = self.declare_parameter(
            'odom_topic', '/ackermann_steering_controller/odometry').value
        gt_topic = self.declare_parameter('gt_topic', '/world/depot/dynamic_pose/info').value
        gt_name = self.declare_parameter('gt_name', 'mitt').value
        self.out_dir = self.declare_parameter('out_dir', '').value
        self.label = self.declare_parameter('label', '').value
        self.real = {k: num(k, float('nan')) for k in REAL_KEYS}

        self.pub = self.create_publisher(Twist, cmd_topic, 10)
        self.create_subscription(Odometry, odom_topic, self._on_odom, 50)
        self.create_subscription(JointState, '/joint_states', self._on_joints, 100)
        latched = QoSProfile(depth=1, durability=DurabilityPolicy.TRANSIENT_LOCAL,
                             reliability=ReliabilityPolicy.RELIABLE)
        self.create_subscription(String, '/robot_description', self._on_description, latched)

        self.odom = []       # (t, x, y) controller odometry
        self.truth = []      # (t, x, y) Gazebo pose of the model
        self.joints = []     # (t, left, right) steer-joint positions, rad
        self.commands = []   # (t, v, w, phase)
        self.geometry = None
        self._gz = _subscribe_truth(gt_topic, gt_name, self.truth, self.get_logger())

    # -- samples ---------------------------------------------------------------
    def _now(self):
        return self.get_clock().now().nanoseconds * 1e-9

    def _on_odom(self, msg):
        p = msg.pose.pose.position
        self.odom.append((_stamp(msg), p.x, p.y))

    def _on_joints(self, msg):
        try:
            i, j = (msg.name.index(n) for n in self.joint_names)
        except ValueError:
            return
        t = _stamp(msg) or self._now()
        self.joints.append((t, msg.position[i], msg.position[j]))

    def _on_description(self, msg):
        try:
            self.geometry = analysis.vehicle_geometry(msg.data, self.joint_names[0])
        except Exception as e:  # a malformed URDF must not kill the run silently
            self.get_logger().error(f'cannot read the URDF: {e}')

    # -- driving ---------------------------------------------------------------
    def wait_ready(self):
        """Spin until sim time runs and the twin publishes everything this reads."""
        end = time.monotonic() + self.ready_timeout
        while rclpy.ok() and time.monotonic() < end:
            rclpy.spin_once(self, timeout_sec=0.1)
            if (self._now() > 0 and self.geometry and len(self.joints) > 20
                    and len(self.odom) > 20):
                return
        missing = [name for name, ok in (('/clock', self._now() > 0),
                                         ('/robot_description', self.geometry),
                                         ('/joint_states', self.joints),
                                         ('controller odometry', self.odom)) if not ok]
        raise RuntimeError(f'twin not ready after {self.ready_timeout:.0f} s: '
                           f'nothing on {", ".join(missing)}')

    def drive(self, v, w, sim_s, phase):
        """Publish (v, w) at 20 Hz for sim_s seconds of sim time."""
        msg = _twist(v, w)
        t_start = self._now()
        self.commands.append((t_start, v, w, phase))
        wall_end = time.monotonic() + max(60.0, 20.0 * sim_s)
        next_pub = 0.0
        while rclpy.ok() and self._now() - t_start < sim_s:
            if time.monotonic() > wall_end:
                raise RuntimeError(f'sim time stopped during {phase}')
            if time.monotonic() >= next_pub:
                self.pub.publish(msg)
                next_pub = time.monotonic() + 0.05
            rclpy.spin_once(self, timeout_sec=0.005)

    def run(self):
        self.wait_ready()
        self.get_logger().info(
            'twin: wheelbase {wheelbase:.3f} m, track {track_width:.3f} m, wheel radius '
            '{wheel_radius:.3f} m, steering +-{steer_limit_deg:.1f} deg'.format(**self.geometry))
        if not self.truth:
            self.get_logger().warning('no Gazebo ground truth yet; radius may be odometry only')
        # Left circle, the steps at a creep where it ended, right circle: the whole run stays
        # within about 6 x 4 m, clear of the depot's shelves.
        self.drive(0.0, 0.0, self.settle_s, 'settle')
        self._circle_run('left', 1.0)
        self.get_logger().info(f'{self.steps} lock-to-lock steps')
        for i in range(self.steps):
            sign = 1.0 if i % 2 == 0 else -1.0
            self.drive(self.step_speed, sign * self.yaw_rate, self.step_s, f'step_{i}')
        self.drive(0.0, 0.0, self.settle_s, 'settle')
        self._circle_run('right', -1.0)
        return self.summarise()

    def _circle_run(self, side, sign):
        self.get_logger().info(f'full {side} lock, {self.circle_s:.0f} s')
        self.drive(self.speed, sign * self.yaw_rate, self.circle_s, f'circle_{side}')
        self.drive(0.0, 0.0, self.settle_s, 'settle' if side == 'left' else 'stop')

    # -- numbers ---------------------------------------------------------------
    def _segments(self):
        for i, (t0, _v, _w, phase) in enumerate(self.commands):
            t1 = self.commands[i + 1][0] if i + 1 < len(self.commands) else math.inf
            yield phase, t0, t1

    def summarise(self):
        g = self.geometry
        bicycle = [(t, analysis.equivalent_steer(a, b)) for t, a, b in self.joints]
        circles, latencies, rates = {}, [], []
        for phase, t0, t1 in self._segments():
            if not phase.startswith(('circle_', 'step_')):
                continue
            before = [d for t, d in bicycle if t0 - 0.3 <= t < t0]
            during = _within(bicycle, t0, t1)
            if before and len(during) > 10:
                window = [s for s in bicycle if t0 - 0.3 <= s[0] < t1]
                latency, rate = analysis.step_response(
                    [t for t, _ in window], [d for _, d in window], t0,
                    analysis.settled(before, 1.0), analysis.settled([d for _, d in during]),
                    self.move_threshold)
                if latency is not None:
                    latencies.append(latency)
                if rate is not None:
                    rates.append(rate)
            if phase.startswith('circle_'):
                circles[phase.split('_', 1)[1]] = self._circle(t0, t1)

        best = {side: c['radius_truth_m'] if _finite(c['radius_truth_m'])
                else c['radius_odom_m'] for side, c in circles.items()}
        measured = {
            'circles': circles,
            'radius_source': 'gazebo ground truth' if all(
                _finite(c['radius_truth_m']) for c in circles.values()) else 'controller odometry',
            'steer_rate_rad_s': {
                'median': analysis.settled(rates, 1.0) if rates else None,
                'samples': len(rates)},
            'latency_ms': {
                'p50': 1e3 * analysis.percentile(latencies, 50) if latencies else None,
                'p95': 1e3 * analysis.percentile(latencies, 95) if latencies else None,
                'samples': len(latencies)},
        }
        return {
            'label': self.label,
            'date': datetime.now().isoformat(timespec='seconds'),
            'commit': _git_state(_existing_dir(self.out_dir)),
            'drive': {'speed': self.speed, 'yaw_rate': self.yaw_rate,
                      'circle_s': self.circle_s, 'steps': self.steps},
            'twin_geometry': g,
            'measured': measured,
            'vehicle': {k: (v if math.isfinite(v) else None) for k, v in self.real.items()},
            'comparison': self._compare(g, best, circles, measured),
        }

    def _circle(self, t0, t1):
        joints = _within(self.joints, t0, t1)
        left = analysis.settled([a for _, a, _ in joints])
        right = analysis.settled([b for _, _, b in joints])
        bicycle = analysis.equivalent_steer(left, right)
        out = {
            'steer_left_joint_deg': math.degrees(left),
            'steer_right_joint_deg': math.degrees(right),
            'steer_bicycle_deg': math.degrees(bicycle),
            'radius_from_steering_m': (self.geometry['wheelbase'] / abs(math.tan(bicycle))
                                       if abs(bicycle) > 1e-6 else None),
        }
        for key, samples in (('radius_truth_m', self.truth), ('radius_odom_m', self.odom)):
            seg = _within(samples, t0, t1)
            pts = [(x, y) for _, x, y in seg[len(seg) // 3:]]   # drop the slew (lab4 Part 3)
            out[key] = analysis.fit_circle(pts)[2] if len(pts) >= 10 else None
        return out

    def _compare(self, g, best, circles, measured):
        real = self.real
        wheelbase = real['real_wheelbase'] if math.isfinite(real['real_wheelbase']) \
            else g['wheelbase']
        rows = [('wheelbase [m]', g['wheelbase'], real['real_wheelbase'], 'measured')]
        for side in ('left', 'right'):
            rows.append((f'radius {side} [m]', best.get(side),
                         real[f'real_radius_{side}'], 'measured'))
        for side in ('left', 'right'):
            twin = abs(circles[side]['steer_bicycle_deg']) if side in circles else None
            vehicle, source = real['real_steer_deg'], 'measured'
            radius = real[f'real_radius_{side}']
            if not math.isfinite(vehicle) and math.isfinite(radius):
                vehicle, source = math.degrees(math.atan(wheelbase / radius)), 'from radius'
            rows.append((f'steering {side} [deg]', twin, vehicle, source))
        rows.append(('steering rate [rad/s]', measured['steer_rate_rad_s']['median'],
                     real['real_steer_rate'], 'measured'))
        rows.append(('latency p95 [ms]', measured['latency_ms']['p95'],
                     real['real_latency_p95_ms'], 'measured'))

        out = []
        for name, twin, vehicle, source in rows:
            diff = analysis.pct_diff(twin, vehicle)
            if diff is None:
                verdict = 'vehicle not measured' if _finite(twin) else 'twin not measured'
            else:
                verdict = 'within 10%' if abs(diff) <= TOLERANCE_PCT else 'DISAGREE'
            out.append({'quantity': name, 'twin': twin,
                        'vehicle': vehicle if _finite(vehicle) else None,
                        'vehicle_source': source if _finite(vehicle) else None,
                        'diff_pct': diff, 'verdict': verdict})
        return out

    # -- output ----------------------------------------------------------------
    def report(self, summary):
        def fmt(x, spec='.3f'):
            return format(x, spec) if _finite(x) else '-'

        lines = ['', f"sim vs real  {summary['label']}  {summary['date']}  "
                     f"commit {summary['commit']}",
                 f"radius from {summary['measured']['radius_source']}", '',
                 f"{'quantity':24s} {'twin':>9s} {'vehicle':>9s} {'diff':>8s}  verdict"]
        for r in summary['comparison']:
            vehicle = fmt(r['vehicle'])
            if r['vehicle_source'] == 'from radius':
                vehicle += '*'
            diff = fmt(r['diff_pct'], '+.1f') + ' %' if r['diff_pct'] is not None else '-'
            lines.append(f"{r['quantity']:24s} {fmt(r['twin']):>9s} {vehicle:>9s} "
                         f"{diff:>8s}  {r['verdict']}")
        if any(r['vehicle_source'] == 'from radius' for r in summary['comparison']):
            lines.append('* vehicle steering derived from its measured radius: '
                         'atan(wheelbase / radius)')
        print('\n'.join(lines), flush=True)

        if not self.out_dir:
            return
        os.makedirs(self.out_dir, exist_ok=True)
        with open(os.path.join(self.out_dir, 'summary.yaml'), 'w') as fh:
            yaml.safe_dump(_rounded(summary), fh, sort_keys=False, allow_unicode=True)
        for name, header, rows in (
                ('commands.csv', ('t', 'v', 'w', 'phase'), self.commands),
                ('joint_states.csv', ('t', 'steer_left', 'steer_right'), self.joints),
                ('odometry.csv', ('t', 'x', 'y'), self.odom),
                ('ground_truth.csv', ('t', 'x', 'y'), self.truth)):
            with open(os.path.join(self.out_dir, name), 'w', newline='') as fh:
                writer = csv.writer(fh)
                writer.writerow(header)
                writer.writerows(_csv_row(r) for r in rows)
        self.get_logger().info(f'written to {self.out_dir}')


def _rounded(x):
    if isinstance(x, float):
        return round(x, 4) if math.isfinite(x) else None
    if isinstance(x, dict):
        return {k: _rounded(v) for k, v in x.items()}
    if isinstance(x, (list, tuple)):
        return [_rounded(v) for v in x]
    return x


def main(args=None):
    rclpy.init(args=args)
    node = SimVsReal()
    code = 0
    try:
        node.report(node.run())
    except RuntimeError as e:
        node.get_logger().error(str(e))
        code = 1
    except (KeyboardInterrupt, ExternalShutdownException):
        code = 130
    finally:
        if rclpy.ok():
            for _ in range(3):
                node.pub.publish(_twist(0.0, 0.0))
        node.destroy_node()
        rclpy.try_shutdown()
    return code


if __name__ == '__main__':
    raise SystemExit(main())
