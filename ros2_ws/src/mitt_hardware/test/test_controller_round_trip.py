#!/usr/bin/env python3
# Copyright 2026 MRider team contributors
# SPDX-License-Identifier: Apache-2.0
"""Official controller -> real plugin -> synthetic DBW -> measured interfaces.

This is a transport/controller integration test, not a physical vehicle test.
It changes only a generated URDF, uses synthetic calibration/image attestation, and runs
on a localhost-only non-vehicle domain with dedicated DBW topic names.
"""

import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import threading
import time
import types
import unittest
import xml.etree.ElementTree as ET

from ament_index_python.packages import get_package_prefix, get_package_share_directory
from controller_manager_msgs.srv import ListControllers, ListHardwareComponents
from geometry_msgs.msg import Twist
from mitt_msgs.msg import DbwCommand, DbwStatus
import rclpy
from rclpy.executors import SingleThreadedExecutor
from rclpy.node import Node
from rclpy.qos import QoSProfile, ReliabilityPolicy


# This marker represents the synthetic peer, not a flashable or verified image.
SYNTHETIC_FIRMWARE_SHA256 = hashlib.sha256(
    b'mitt_hardware synthetic firmware fixture; no binary flashed\n').hexdigest()


class FakeDbw(Node):
    """A deterministic test plant; feedback is tagged as synthetic in the report."""

    def __init__(self):
        super().__init__('mitt_controller_test_peer')
        self.lock = threading.Lock()
        self.status_enabled = True
        self.reference = None
        self.command_speed = 0.0
        self.command_angle = 0.0
        self.measured_speed = 0.0
        self.measured_angle = 0.0
        self.distance = 0.0
        self.commands = []
        self.last_update = time.monotonic()
        self.last_reference = 0.0
        self.status_pub = self.create_publisher(
            DbwStatus, '/mitt_hardware_test/status',
            QoSProfile(depth=1, reliability=ReliabilityPolicy.BEST_EFFORT))
        self.command_sub = self.create_subscription(
            DbwCommand, '/mitt_hardware_test/command', self.on_command,
            QoSProfile(depth=10, reliability=ReliabilityPolicy.BEST_EFFORT))
        self.reference_pub = self.create_publisher(
            Twist, '/ackermann_steering_controller/reference_unstamped', 10)
        self.controller_client = self.create_client(
            ListControllers, '/controller_manager/list_controllers')
        self.hardware_client = self.create_client(
            ListHardwareComponents, '/controller_manager/list_hardware_components')
        self.timer = self.create_timer(0.01, self.tick)

    def on_command(self, msg):
        with self.lock:
            self.command_speed = float(msg.speed)
            self.command_angle = float(msg.steering_angle)
            self.commands.append({
                'monotonic_s': time.monotonic(),
                'speed_mps': float(msg.speed),
                'steering_rad': float(msg.steering_angle),
                'stamp_ns': msg.stamp.sec * 1_000_000_000 + msg.stamp.nanosec,
            })

    def set_reference(self, speed=None, yaw_rate=0.0):
        with self.lock:
            self.reference = None if speed is None else (speed, yaw_rate)

    def stop_feedback(self):
        with self.lock:
            self.status_enabled = False

    def restore_feedback(self):
        with self.lock:
            self.status_enabled = True

    def samples(self, since=0.0):
        with self.lock:
            return [dict(item) for item in self.commands if item['monotonic_s'] >= since]

    def tick(self):
        now = time.monotonic()
        with self.lock:
            dt = min(max(now - self.last_update, 0.0), 0.05)
            self.last_update = now
            # Measured response differs from the requested setpoint on purpose.
            # This test model has no claims about the real motors' response.
            alpha = 1.0 - math.exp(-dt / 0.04)
            self.measured_speed += alpha * (self.command_speed - self.measured_speed)
            self.measured_angle += alpha * (self.command_angle - self.measured_angle)
            self.distance += self.measured_speed * dt
            status = DbwStatus()
            status.stamp = self.get_clock().now().to_msg()
            status.mode = DbwStatus.MODE_AUTONOMOUS
            status.faults = 0
            status.steering_angle = self.measured_angle
            status.steering_setpoint = self.command_angle
            status.wheel_speed = self.measured_speed
            # Synthetic calibration only: 1 tick = 1 mm; preserve sub-tick distance.
            status.drive_ticks = int(round(self.distance / 0.001))
            enabled = self.status_enabled
            reference = self.reference
            send_reference = reference is not None and now - self.last_reference >= 0.04
            if send_reference:
                self.last_reference = now
        if enabled:
            self.status_pub.publish(status)
        if send_reference:
            message = Twist()
            message.linear.x, message.angular.z = reference
            self.reference_pub.publish(message)


class ControllerRoundTripTest(unittest.TestCase):
    def setUp(self):
        self.assertEqual(os.environ.get('ROS_DOMAIN_ID'), '173')
        self.assertEqual(os.environ.get('ROS_LOCALHOST_ONLY'), '1')
        self.work = tempfile.TemporaryDirectory(prefix='mitt-hardware-round-trip-')
        self.work_path = Path(self.work.name)
        self.processes = []
        self.logs = []
        self.generated_controller_file = None
        self.report = {
            'result': 'FAILED',
            'scope': 'official ros2_control controllers with synthetic DBW, no real hardware',
            'ros_domain_id': 173,
            'localhost_only': True,
            'synthetic_calibration': {'meters_per_tick': 0.001, 'steering_reference': 'center'},
            'synthetic_firmware_attestation': {
                'firmware_build_sha256': SYNTHETIC_FIRMWARE_SHA256,
                'scope': 'hash of test marker only; no firmware image flashed or verified',
            },
            'checks': [],
        }
        self.addCleanup(self.cleanup)
        rclpy.init()
        self.peer = FakeDbw()
        self.executor = SingleThreadedExecutor()
        self.executor.add_node(self.peer)
        self.thread = threading.Thread(target=self.executor.spin, daemon=True)
        self.thread.start()

    def cleanup(self):
        if hasattr(self, 'peer'):
            self.peer.set_reference(0.0, 0.0)
            time.sleep(0.05)
        # Kill only the process groups created by this test, never other ROS sessions.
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
        if self.generated_controller_file:
            generated = Path(self.generated_controller_file)
            # The official helper uses a fixed basename: never remove another
            # launch's generated file outside this test's private directory.
            if generated.parent == self.work_path:
                generated.unlink(missing_ok=True)
        for log in self.logs:
            log.close()
        # The report is useful on both PASS and FAIL; test logs explain startup failures.
        output = os.environ.get('MRIDER_HARDWARE_REPORT_DIR')
        if output:
            destination = Path(output)
            destination.mkdir(parents=True, exist_ok=True)
            (destination / 'controller-round-trip.json').write_text(
                json.dumps(self.report, indent=2) + '\n')
            for source in self.work_path.glob('*.log'):
                (destination / source.name).write_bytes(source.read_bytes())
        if self.report.get('result') != 'PASS':
            for source in self.work_path.glob('*.log'):
                print(f'\n--- {source.name} ---\n{source.read_text()[-14000:]}')
        self.work.cleanup()

    def wait_for(self, predicate, timeout=3.0, description='condition'):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            for process in self.processes:
                self.assertIsNone(process.poll(), 'owned ros2_control_node exited unexpectedly')
            if predicate():
                return
            time.sleep(0.01)
        self.fail(f'Timed out waiting for {description}')

    def start_manager(self):
        desc = Path(get_package_share_directory('mitt_description'))
        ctrl = Path(get_package_share_directory('mitt_control'))
        spec = importlib.util.spec_from_file_location(
            'mitt_hardware_test_vehicle_config', desc / 'config/vehicle_config.py')
        helper = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(helper)
        # Redirect this module's tempfile dependency, not the global tempfile
        # module: retain the official helper while isolating its fixed basename.
        helper.tempfile = types.SimpleNamespace(gettempdir=lambda: str(self.work_path))
        stock = ctrl / 'config/mitt_controllers.yaml'
        generated = helper.controllers_for('1', str(desc), str(stock))
        self.assertNotEqual(Path(generated), stock)
        self.assertEqual(Path(generated).parent, self.work_path)
        self.generated_controller_file = generated
        xacro = subprocess.run(
            ['xacro', str(desc / 'urdf/mitt.urdf.xacro'), 'sim:=false', 'vehicle:=1'],
            check=True, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=10)
        robot = ET.fromstring(xacro.stdout)
        self.hardware_name = robot.find('ros2_control').get('name')
        hardware = robot.find('ros2_control/hardware')
        self.assertIsNotNone(hardware)
        self.assertEqual(hardware.findtext('plugin'), 'mitt_hardware/MittSystem')
        # The installed official xacro must carry the unapproved defaults.
        # Only this generated fixture receives synthetic approval below.
        self.assertEqual(
            hardware.findtext("param[@name='firmware_drive_verified']").lower(), 'false')
        self.assertEqual(
            hardware.findtext("param[@name='firmware_build_sha256']"), 'unconfirmed')
        overrides = {
            'firmware_drive_verified': 'true',
            'firmware_build_sha256': SYNTHETIC_FIRMWARE_SHA256,
            'calibration_verified': 'true', 'meters_per_tick': '0.001',
            'steering_reference': 'center',
            'command_topic': '/mitt_hardware_test/command',
            'status_topic': '/mitt_hardware_test/status',
            'activation_timeout': '3.0', 'status_timeout': '0.2',
        }
        for name, value in overrides.items():
            param = hardware.find(f"param[@name='{name}']")
            if param is None:
                param = ET.SubElement(hardware, 'param', {'name': name})
            param.text = value
        # Geometry remains the official vehicle:=1 result, never a second controller YAML.
        geometry = {}
        for name in ('wheelbase', 'track_width', 'wheel_radius', 'min_turning_radius'):
            param = hardware.find(f"param[@name='{name}']")
            self.assertIsNotNone(param, f'official generated URDF must pass {name}')
            geometry[name] = float(param.text)
        self.report['geometry_from_official_xacro'] = geometry
        robot_xml = ET.tostring(robot, encoding='unicode')
        (self.work_path / 'fixture.urdf').write_text(robot_xml)
        manager = Path(get_package_prefix('controller_manager')) / 'lib/controller_manager/ros2_control_node'
        log = (self.work_path / 'controller-manager.log').open('w')
        self.logs.append(log)
        environment = dict(os.environ)
        environment['RCUTILS_COLORIZED_OUTPUT'] = '0'
        process = subprocess.Popen(
            [str(manager), '--ros-args', '-p', 'robot_description:=' + robot_xml,
             '--params-file', generated],
            stdout=log, stderr=subprocess.STDOUT, env=environment, start_new_session=True)
        self.processes.append(process)
        self.wait_for(
            lambda: self.peer.controller_client.service_is_ready(),
            timeout=7, description='controller manager service')
        spawner = Path(get_package_prefix('controller_manager')) / 'lib/controller_manager/spawner'
        for controller in ('joint_state_broadcaster', 'ackermann_steering_controller'):
            result = subprocess.run(
                [str(spawner), controller, '--controller-manager', '/controller_manager',
                 '--controller-manager-timeout', '6'],
                capture_output=True, text=True, timeout=10, env=environment)
            (self.work_path / (controller + '-spawner.log')).write_text(result.stdout + result.stderr)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(self.controller_states().get('ackermann_steering_controller'), 'active')
        self.wait_for(lambda: self.peer.reference_pub.get_subscription_count() > 0,
                      description='official unstamped Twist subscriber')

    def controller_states(self):
        future = self.peer.controller_client.call_async(ListControllers.Request())
        self.wait_for(future.done, timeout=3, description='list_controllers response')
        return {item.name: item.state for item in future.result().controller}

    def hardware_states(self):
        future = self.peer.hardware_client.call_async(ListHardwareComponents.Request())
        self.wait_for(future.done, timeout=3, description='list_hardware_components response')
        return {
            item.name: {
                'state_id': item.state.id,
                'state_label': item.state.label,
                'command_interfaces': [
                    {'name': interface.name, 'available': interface.is_available,
                     'claimed': interface.is_claimed}
                    for interface in item.command_interfaces],
                'state_interfaces': [
                    {'name': interface.name, 'available': interface.is_available,
                     'claimed': interface.is_claimed}
                    for interface in item.state_interfaces],
            } for item in future.result().component
        }

    def hardware_is_unconfigured(self):
        hardware = self.hardware_states().get(self.hardware_name)
        return hardware is not None and hardware['state_id'] == 1

    def drive_and_check(self, name, speed, yaw_rate):
        start = time.monotonic()
        expected_angle = math.atan(self.report['geometry_from_official_xacro']['wheelbase'] * yaw_rate / speed)
        self.peer.set_reference(speed, yaw_rate)

        def matches():
            samples = self.peer.samples(start)
            return any(abs(sample['speed_mps'] - speed) < 0.02 and
                       abs(sample['steering_rad'] - expected_angle) < 0.02
                       for sample in samples)

        self.wait_for(matches, timeout=3, description=f'{name} speed and steering conversion')
        # Hold each reference briefly to exercise repeated read/update/write, not a lone packet.
        time.sleep(0.35)
        samples = self.peer.samples(start)
        self.assertTrue(all(math.isfinite(s['speed_mps']) and math.isfinite(s['steering_rad'])
                            and s['stamp_ns'] > 0 for s in samples))
        self.report['checks'].append({
            'name': name, 'result': 'PASS', 'reference_speed_mps': speed,
            'reference_yaw_rate_rad_s': yaw_rate, 'expected_dbw_angle_rad': expected_angle,
            'last_dbw_command': samples[-1], 'command_count': len(samples),
        })

    def test_official_controller_plugin_round_trip_and_fail_closed(self):
        self.start_manager()
        measurement_start = time.monotonic()
        self.drive_and_check('straight', 0.15, 0.0)
        self.drive_and_check('left', 0.15, 0.03)
        self.drive_and_check('right', 0.15, -0.03)
        samples = self.peer.samples(measurement_start)
        rate = (len(samples) - 1) / (samples[-1]['monotonic_s'] - samples[0]['monotonic_s'])
        self.assertGreaterEqual(rate, 50.0, 'observed DBW stream below the >=50 Hz contract')
        self.report['observed_command_rate_hz'] = rate

        self.peer.set_reference(None)
        expired_after = time.monotonic() + 0.55  # Shared official reference_timeout is 0.5 s.
        self.wait_for(lambda: any(abs(item['speed_mps']) < 1e-6
                                 for item in self.peer.samples(expired_after)),
                      timeout=2, description='reference timeout produces zero drive speed')
        self.report['checks'].append({'name': 'reference_timeout', 'result': 'PASS'})

        self.drive_and_check('motion_before_dropout', 0.15, 0.0)
        dropout = time.monotonic()
        self.peer.stop_feedback()
        self.wait_for(lambda: any(item['speed_mps'] == 0.0 and item['steering_rad'] == 0.0
                                 for item in self.peer.samples(dropout + 0.18)),
                      timeout=2, description='feedback dropout emits neutral')
        neutral_at = next(item['monotonic_s'] for item in self.peer.samples(dropout + 0.18)
                          if item['speed_mps'] == 0.0 and item['steering_rad'] == 0.0)
        # Humble ros2_control 2.54.2 calls hardware on_error and removes its
        # interfaces, but controller_manager does not consume failed_hardware_names
        # to deactivate controllers. Assert actual hardware authority, not an
        # unsupported claim that controller lifecycle automatically becomes inactive.
        self.wait_for(
            self.hardware_is_unconfigured, timeout=3,
            description='hardware becomes unconfigured after read error')
        hardware = self.hardware_states()[self.hardware_name]
        self.assertEqual(len(hardware['command_interfaces']), 4)
        self.assertEqual(len(hardware['state_interfaces']), 10)
        self.assertTrue(all(not item['available'] for item in
                            hardware['command_interfaces'] + hardware['state_interfaces']))
        self.report['checks'].append({
            'name': 'feedback_dropout', 'result': 'PASS',
            'controller_states_after_dropout': self.controller_states(),
            'hardware_after_dropout': hardware,
        })

        self.peer.restore_feedback()
        self.peer.set_reference(0.15, 0.0)
        time.sleep(0.35)
        self.assertTrue(self.hardware_is_unconfigured())
        self.assertFalse(any(item['speed_mps'] != 0.0 or item['steering_rad'] != 0.0
                             for item in self.peer.samples(neutral_at)))
        self.report['checks'].append({
            'name': 'fresh_feedback_and_reference_do_not_auto_resume', 'result': 'PASS',
            'hardware_after_feedback_restored': self.hardware_states()[self.hardware_name],
            'requires_manual_lifecycle_reconfiguration': True,
        })
        self.report['result'] = 'PASS'


if __name__ == '__main__':
    unittest.main()
