#!/usr/bin/env python3
# Copyright 2026 MRider team contributors
# SPDX-License-Identifier: Apache-2.0
"""Synthetic Joy -> official teleop launch -> official twist_mux launch.

No joystick, Teensy, agent, hardware plugin or controller is started here.
This validates software mapping/arbitration, not an F710's USB mapping or
electrical RC takeover. Dedicated domain 173 and localhost are mandatory.
"""

import json
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import threading
import time
import unittest

from geometry_msgs.msg import Twist
from rcl_interfaces.srv import GetParameters
import rclpy
from rclpy.executors import SingleThreadedExecutor
from rclpy.node import Node
from sensor_msgs.msg import Joy


class TeleopPeer(Node):
    def __init__(self):
        super().__init__('mitt_synthetic_joy_test')
        self.lock = threading.Lock()
        self.joy = None
        self.nav_speed = None
        self.samples = {'joy': [], 'mux': []}
        self.joy_pub = self.create_publisher(Joy, '/joy', 10)
        self.nav_pub = self.create_publisher(Twist, '/cmd_vel', 10)
        self.joy_sub = self.create_subscription(
            Twist, '/cmd_vel_joy', lambda m: self.record('joy', m), 10)
        self.mux_sub = self.create_subscription(
            Twist, '/ackermann_steering_controller/reference_unstamped',
            lambda m: self.record('mux', m), 10)
        self.parameters = self.create_client(
            GetParameters, '/teleop_twist_joy_node/get_parameters')
        self.timer = self.create_timer(0.04, self.tick)

    def record(self, name, message):
        with self.lock:
            self.samples[name].append((time.monotonic(), message.linear.x, message.angular.z))

    def since(self, name, start):
        with self.lock:
            return [sample for sample in self.samples[name] if sample[0] >= start]

    def set_joy(self, linear, angular, button=None):
        # Official F710 X-mode defaults. This does not assert the physical
        # unit reports those indices; the operator must inspect /joy first.
        axes, buttons = [0.0] * 8, [0] * 11
        axes[1], axes[3] = float(linear), float(angular)
        if button is not None:
            buttons[button] = 1
        with self.lock:
            self.joy = (axes, buttons)

    def set_navigation(self, speed):
        with self.lock:
            self.nav_speed = speed

    def tick(self):
        with self.lock:
            joy, nav_speed = self.joy, self.nav_speed
        if joy is not None:
            message = Joy()
            message.header.stamp = self.get_clock().now().to_msg()
            message.axes, message.buttons = joy
            self.joy_pub.publish(message)
        if nav_speed is not None:
            message = Twist()
            message.linear.x = float(nav_speed)
            self.nav_pub.publish(message)


class TeleopContractTest(unittest.TestCase):
    def setUp(self):
        self.assertEqual(os.environ.get('ROS_DOMAIN_ID'), '173')
        self.assertEqual(os.environ.get('ROS_LOCALHOST_ONLY'), '1')
        self.work = tempfile.TemporaryDirectory(prefix='mitt-teleop-contract-')
        self.work_path = Path(self.work.name)
        self.processes, self.logs = [], []
        self.profile = ('bench' if self._testMethodName == 'test_restricted_bench_profile'
                        else 'default')
        self.report = {
            'result': 'FAILED',
            'scope': 'synthetic Joy and official teleop/mux, no real F710 or vehicle',
            'ros_domain_id': 173, 'localhost_only': True, 'profile': self.profile, 'checks': [],
        }
        self.addCleanup(self.cleanup)
        rclpy.init()
        self.peer = TeleopPeer()
        self.executor = SingleThreadedExecutor()
        self.executor.add_node(self.peer)
        self.thread = threading.Thread(target=self.executor.spin, daemon=True)
        self.thread.start()
        overrides = []
        if self.profile == 'bench':
            overrides = ['enable_turbo_button:=-1', 'scale_linear:=0.5',
                         'scale_linear_turbo:=0.5', 'scale_angular:=0.1']
        self.report['launch_overrides'] = overrides
        self.launch('teleop', 'teleop.launch.py', 'joy_dev:=999999', *overrides)
        self.launch('mux', 'twist_mux.launch.py')
        self.wait_for(
            lambda: self.peer.parameters.service_is_ready()
            and self.peer.joy_pub.get_subscription_count() > 0
            and self.peer.nav_pub.get_subscription_count() > 0
            and self.peer.count_publishers(
                '/ackermann_steering_controller/reference_unstamped') > 0,
            timeout=12, description='official teleop and mux discovery')

    def launch(self, name, filename, *args):
        log = (self.work_path / f'{name}.log').open('w')
        self.logs.append(log)
        self.processes.append(subprocess.Popen(
            ['ros2', 'launch', 'mitt_control', filename, 'use_sim_time:=false', *args],
            stdout=log, stderr=subprocess.STDOUT, start_new_session=True))

    def wait_for(self, predicate, timeout=3, description='condition'):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            for process in self.processes:
                self.assertIsNone(process.poll(), 'owned ROS launch exited')
            if predicate():
                return
            time.sleep(0.01)
        self.fail(f'Timed out: {description}')

    def expect_twist(self, topic, start, linear, angular):
        self.wait_for(
            lambda: any(abs(v - linear) < 1e-5 and abs(w - angular) < 1e-5
                        for _, v, w in self.peer.since(topic, start)),
            description=f'{topic}: linear={linear}, angular={angular}')

    def check_joy(self, name, linear_axis, angular_axis, button, linear, angular):
        start = time.monotonic()
        self.peer.set_joy(linear_axis, angular_axis, button)
        self.expect_twist('joy', start, linear, angular)
        self.expect_twist('mux', start, linear, angular)
        self.report['checks'].append({'name': name, 'result': 'PASS',
                                      'linear_mps': linear, 'yaw_rate_rad_s': angular})

    def check_parameters(self, expected):
        names = [
            'require_enable_button', 'enable_button', 'enable_turbo_button',
            'axis_linear.x', 'axis_angular.yaw', 'scale_linear.x',
            'scale_linear_turbo.x', 'scale_angular.yaw',
            'scale_angular_turbo.yaw', 'use_sim_time',
        ]
        request = self.peer.parameters.call_async(GetParameters.Request(names=names))
        self.wait_for(request.done, description='official teleop parameters')
        values = request.result().values
        actual = [values[0].bool_value, values[1].integer_value, values[2].integer_value,
                  values[3].integer_value, values[4].integer_value,
                  values[5].double_value, values[6].double_value,
                  values[7].double_value, values[8].double_value, values[9].bool_value]
        self.assertEqual(actual, expected)
        self.report['official_parameters'] = dict(zip(names, actual))

    def test_official_f710_mapping_deadman_and_mux_priority(self):
        self.check_parameters([True, 4, 5, 1, 3, 0.5, 1.0, 0.8, 1.0, False])
        start = time.monotonic()
        self.peer.set_navigation(0.11)
        self.expect_twist('mux', start, 0.11, 0.0)
        self.check_joy('LB_forward_left', 0.4, 0.25, 4, 0.2, 0.2)
        # Navigation remains live, but joystick has higher software priority.
        time.sleep(0.1)
        start = time.monotonic()
        time.sleep(0.15)
        output = self.peer.since('mux', start)
        self.assertTrue(output)
        self.assertTrue(all(abs(v - 0.2) < 1e-5 and abs(w - 0.2) < 1e-5
                            for _, v, w in output))
        self.report['checks'].append({'name': 'joystick_priority_over_live_navigation',
                                      'result': 'PASS'})
        self.peer.set_navigation(None)
        self.check_joy('LB_forward_right', 0.4, -0.25, 4, 0.2, -0.2)
        self.check_joy('release_enable_sends_zero', 1.0, 1.0, None, 0.0, 0.0)
        time.sleep(0.1)
        start = time.monotonic()
        time.sleep(0.15)
        for topic in ('joy', 'mux'):
            self.assertTrue(all(v == 0.0 and w == 0.0
                                for _, v, w in self.peer.since(topic, start)))

        # RB is an alternative enable in the upstream defaults, not an extra
        # LB requirement. Pure Twist is observed here; no hardware receives it.
        self.check_joy('RB_default_turbo_speed_and_yaw', 1.0, 0.25, 5, 1.0, 0.25)
        self.check_joy('release_turbo_sends_zero', 1.0, 0.0, None, 0.0, 0.0)
        self.report['limitations'] = [
            'Default turbo 1.0 m/s exceeds MittSystem initial 0.5 m/s limit.',
            'Default turbo yaw scale 1.0 is independent of the scale_angular argument.',
            'Synthetic axes do not prove the physical F710 mapping or USB behavior.',
            'Software deadman/mux does not prove RC override, E-stop or motor stopping.',
        ]
        self.report['result'] = 'PASS'

    def test_restricted_bench_profile(self):
        # The common launch exposes no turbo-yaw argument. Disabling turbo
        # avoids RB selecting the still-present default yaw scale of 1.0.
        self.check_parameters([True, 4, -1, 1, 3, 0.5, 0.5, 0.1, 1.0, False])
        self.check_joy('restricted_LB_left', 0.4, 0.25, 4, 0.2, 0.025)
        self.check_joy('restricted_LB_right', 0.4, -0.25, 4, 0.2, -0.025)
        self.check_joy('RB_only_does_not_enable', 1.0, 1.0, 5, 0.0, 0.0)
        time.sleep(0.1)
        start = time.monotonic()
        time.sleep(0.15)
        for topic in ('joy', 'mux'):
            self.assertTrue(all(v == 0.0 and w == 0.0
                                for _, v, w in self.peer.since(topic, start)))
        self.report['limitations'] = [
            'Software launch profile check only, not actual F710 or real vehicle validation.',
            'Reduced scales do not guarantee feasible Ackermann curvature for every stick pair.',
            'Physical calibration, RC authority, E-stop and stopping behavior remain bench tests.',
        ]
        self.report['result'] = 'PASS'

    def cleanup(self):
        if hasattr(self, 'peer'):
            self.peer.set_navigation(None)
            self.peer.set_joy(0.0, 0.0)
            time.sleep(0.1)
        for process in reversed(self.processes):
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGINT)
                try:
                    process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid, signal.SIGKILL)
                    process.wait(timeout=2)
        if hasattr(self, 'executor'):
            self.executor.shutdown(timeout_sec=2)
            self.thread.join(timeout=2)
            self.peer.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()
        for log in self.logs:
            log.close()
        output = os.environ.get('MRIDER_HARDWARE_REPORT_DIR')
        if output:
            destination = Path(output)
            destination.mkdir(parents=True, exist_ok=True)
            (destination / f'teleop-contract-{self.profile}.json').write_text(
                json.dumps(self.report, indent=2) + '\n')
            for source in self.work_path.glob('*.log'):
                (destination / f'teleop-contract-{self.profile}-{source.name}').write_bytes(
                    source.read_bytes())
        if self.report.get('result') != 'PASS':
            for source in self.work_path.glob('*.log'):
                print(f'\n{source.name}:\n{source.read_text()[-12000:]}')
        self.work.cleanup()


if __name__ == '__main__':
    unittest.main()
