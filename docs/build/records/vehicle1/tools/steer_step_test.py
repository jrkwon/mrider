#!/usr/bin/env python3
"""
Steering step test: range, rate limit and command latency, from ROS topics only.

Publishes alternating full-lock Twist commands on the joystick input of
twist_mux and records /joint_states. It uses nothing the twin has and the
vehicle lacks, so the same script measures both sides of the "twin against
vehicle" gate:

    twin     python3 steer_step_test.py --out twin.csv
    vehicle  python3 steer_step_test.py --out vehicle.csv --real   (wheels OFF the ground)

Latency is command-publish to first joint motion, on the clock of this node
(simulation time in the twin, wall time on the vehicle). It is NOT the
gamepad-to-wheel gate, which starts at the operator's thumb.
"""
import argparse
import csv

from geometry_msgs.msg import Twist
import rclpy
from rclpy.node import Node
from rclpy.parameter import Parameter
from rclpy.qos import QoSProfile, ReliabilityPolicy
from sensor_msgs.msg import JointState

LEFT, RIGHT = 'front_left_steer_joint', 'front_right_steer_joint'


class StepTest(Node):

    def __init__(self, args):
        super().__init__('steer_step_test', parameter_overrides=[
            Parameter('use_sim_time', value=not args.real)])
        self.args = args
        self.rows = []          # (t, kind, a, b)
        self.pub = self.create_publisher(Twist, args.topic, 10)
        qos = QoSProfile(depth=50, reliability=ReliabilityPolicy.BEST_EFFORT)
        self.create_subscription(JointState, '/joint_states', self.on_joints, qos)
        self.seen = False
        self.sign = 0
        self.switch_at = None
        self.trial = -1
        self.create_timer(1.0 / args.rate, self.tick)

    def now(self):
        return self.get_clock().now().nanoseconds * 1e-9

    def on_joints(self, msg):
        if LEFT not in msg.name:
            return
        self.seen = True
        left = msg.position[msg.name.index(LEFT)]
        right = msg.position[msg.name.index(RIGHT)]
        self.rows.append((self.now(), 'joint', left, right))

    def tick(self):
        if not self.seen or self.now() == 0.0:
            return
        t = self.now()
        if self.switch_at is None or t - self.switch_at >= self.args.hold:
            self.trial += 1
            if self.trial > self.args.trials:
                raise SystemExit
            self.sign = 1 if self.trial % 2 == 0 else -1
            self.switch_at = t
            self.rows.append((t, 'switch', float(self.sign), float(self.trial)))
        cmd = Twist()
        cmd.linear.x = self.args.speed
        cmd.angular.z = self.sign * self.args.yaw_rate
        self.pub.publish(cmd)
        self.rows.append((self.now(), 'cmd', cmd.linear.x, cmd.angular.z))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', required=True)
    ap.add_argument('--real', action='store_true', help='wall clock, not simulation time')
    ap.add_argument('--topic', default='/cmd_vel_joy')
    ap.add_argument('--trials', type=int, default=20)
    ap.add_argument('--hold', type=float, default=2.5, help='seconds per lock')
    ap.add_argument('--speed', type=float, default=0.1, help='m/s; Ackermann needs v != 0')
    ap.add_argument('--yaw-rate', type=float, default=1.0, help='rad/s; large enough to saturate')
    ap.add_argument('--rate', type=float, default=50.0)
    args = ap.parse_args()
    rclpy.init()
    node = StepTest(args)
    try:
        rclpy.spin(node)
    except SystemExit:
        pass
    node.pub.publish(Twist())
    with open(args.out, 'w', newline='') as fh:
        w = csv.writer(fh)
        w.writerow(['t', 'kind', 'a', 'b'])
        w.writerows(node.rows)
    print(f'wrote {args.out}: {len(node.rows)} rows, {node.trial} switches')


if __name__ == '__main__':
    main()
