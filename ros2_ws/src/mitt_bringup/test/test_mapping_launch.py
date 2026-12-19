# Copyright 2026 MRider team contributors
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Exercise mapping launch contracts without starting a vehicle or simulator.

Requires a sourced Humble installation. Subprocess tests use invalid vehicle
inputs and an isolated domain. The valid composition test inspects real launch
actions without executing their child includes or nodes.
"""

import importlib.util
import os
from pathlib import Path
import re
import subprocess

from ament_index_python.packages import get_package_share_directory
from launch import LaunchContext
from launch.actions import IncludeLaunchDescription, OpaqueFunction
from launch.utilities import normalize_to_list_of_substitutions, perform_substitutions
from launch_ros.actions import Node
import pytest
import yaml


def _launch(launch_file, *arguments, domain='173'):
    environment = dict(os.environ)
    environment.update({
        'ROS_DOMAIN_ID': domain, 'ROS_LOCALHOST_ONLY': '1',
        'RCUTILS_COLORIZED_OUTPUT': '0',
    })
    return subprocess.run(
        ['ros2', 'launch', 'mitt_bringup', launch_file, *arguments],
        capture_output=True, text=True, timeout=20, env=environment)


def _show_arguments(launch_file):
    result = _launch(launch_file, '--show-args')
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    assert 'process started with pid' not in output, output
    declarations = {}
    for match in re.finditer(
            r"(?ms)^\s*'([^']+)':\s*\n(.*?)(?=^\s*'[^']+':\s*\n|\Z)", output):
        default = re.search(r'\(default: (.*?)\)', match.group(2))
        assert default is not None, match.group(0)
        declarations[match.group(1)] = default.group(1)
    assert declarations, output
    return declarations


def test_show_args_preserves_real_launch_interface_and_adds_only_rviz():
    real = _show_arguments('real.launch.py')
    mapping = _show_arguments('mapping.launch.py')
    assert len(real) == 9
    assert set(mapping) == set(real) | {'rviz'}
    assert {name: mapping[name] for name in real} == real
    assert mapping['rviz'] == "'true'"


@pytest.mark.parametrize('vehicle, domain, message', [
    ('', '173', 'vehicle must be a number'),
    ('0', '173', 'real vehicle'),
    ('00', '173', 'real vehicle'),
    ('7', '173', 'vehicle must be 0 or one of'),
    ('two', '173', 'vehicle must be a number'),
    ('1', '173', 'ROS domain 11'),
    ('3', '173', 'ROS domain 13'),
    ('1', '', 'ROS domain 11'),
])
def test_invalid_vehicle_or_domain_exits_before_any_child_process(vehicle, domain, message):
    arguments = [f'vehicle:={vehicle}'] if vehicle else []
    result = _launch('mapping.launch.py', *arguments, domain=domain)
    output = result.stdout + result.stderr
    assert result.returncode != 0, output
    assert '[mapping] will not start:' in output, output
    assert message in output, output
    # Covers SLAM/EKF, controller, sensor, agent and RViz processes, rather than
    # relying on their names or inspecting a possibly unrelated live ROS graph.
    assert 'process started with pid' not in output, output


def _mapping_module(filename='mapping.launch.py'):
    share = Path(get_package_share_directory('mitt_bringup'))
    spec = importlib.util.spec_from_file_location(
        'mitt_mapping_contract', share / 'launch' / filename)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def _text(context, value):
    return perform_substitutions(context, normalize_to_list_of_substitutions(value))


def test_sensor_mapping_uses_existing_scan_and_only_laser_odometry(monkeypatch):
    monkeypatch.setenv('ROS_DOMAIN_ID', '11')
    context = LaunchContext()
    context.launch_configurations.update({'vehicle': '1', 'rviz': 'false'})
    description = _mapping_module('sensor_mapping.launch.py').generate_launch_description()
    opaque, = [action for action in description.entities if isinstance(action, OpaqueFunction)]
    actions = opaque.execute(context)
    nodes = [action for action in actions if isinstance(action, Node)]
    assert {_text(context, node.node_executable) for node in nodes} == {
        'robot_state_publisher', 'laser_odometry', 'rviz2'}
    assert len(actions) == 4
    slam, = [action for action in actions if isinstance(action, IncludeLaunchDescription)]
    slam.launch_description_source.get_launch_description(context)
    assert Path(slam.launch_description_source.location).name == 'slam.launch.py'
    assert {key: _text(context, value) for key, value in slam.launch_arguments} == {
        'use_sim_time': 'false', 'ekf': 'false'}


@pytest.mark.parametrize('vehicle, domain, canonical', [
    ('1', '11', '1'), ('01', '11', '1'), ('3', '13', '3'),
])
def test_composition_keeps_real_arguments_and_one_wall_time_slam_ekf(
        monkeypatch, vehicle, domain, canonical):
    monkeypatch.setenv('ROS_DOMAIN_ID', domain)
    context = LaunchContext()
    # This is a description-only inspection: never visit the returned children.
    # In particular it does not launch an agent or create DDS nodes in domain 11.
    configured = {
        'vehicle': vehicle, 'agent': 'false', 'dbw_port': '/test/teensy',
        'dbw_baud': '115200', 'lidar': 'false', 'lidar_port': '/test/lidar',
        'camera': 'false', 'camera_device': '/test/camera',
        'camera_info_url': 'file:///test/camera.yaml', 'rviz': 'false',
    }
    context.launch_configurations.update(configured)
    description = _mapping_module().generate_launch_description()
    opaque = [action for action in description.entities if isinstance(action, OpaqueFunction)]
    assert len(opaque) == 1
    actions = opaque[0].execute(context)
    includes = [action for action in actions if isinstance(action, IncludeLaunchDescription)]
    nodes = [action for action in actions if isinstance(action, Node)]
    assert len(actions) == 3 and len(includes) == 2 and len(nodes) == 1
    targets = {}
    for action in includes:
        source = action.launch_description_source
        # Humble expands location when it loads the description. No actions run.
        source.get_launch_description(context)
        targets[Path(source.location).name] = {
            key: _text(context, value) for key, value in action.launch_arguments
        }
    assert set(targets) == {'real.launch.py', 'slam.launch.py'}
    expected_real = {key: value for key, value in configured.items() if key != 'rviz'}
    expected_real['vehicle'] = canonical
    assert targets['real.launch.py'] == expected_real
    assert targets['slam.launch.py'] == {'use_sim_time': 'false', 'ekf': 'true'}
    assert not nodes[0].condition.evaluate(context)
    context.launch_configurations['rviz'] = 'true'
    assert not nodes[0].condition.evaluate(context)


@pytest.mark.parametrize('requested, child_value, expected', [
    ('true', 'false', True), ('false', 'true', False),
])
def test_child_include_cannot_overwrite_mapping_rviz_choice(
        monkeypatch, requested, child_value, expected):
    monkeypatch.setenv('ROS_DOMAIN_ID', '11')
    context = LaunchContext()
    context.launch_configurations.update({
        'vehicle': '1', 'agent': 'false', 'dbw_port': '/test/teensy',
        'dbw_baud': '115200', 'lidar': 'false', 'lidar_port': '/test/lidar',
        'camera': 'false', 'camera_device': '/test/camera',
        'camera_info_url': '', 'rviz': requested,
    })
    description = _mapping_module().generate_launch_description()
    opaque = [action for action in description.entities if isinstance(action, OpaqueFunction)]
    assert len(opaque) == 1
    actions = opaque[0].execute(context)
    rviz = [action for action in actions if isinstance(action, Node)]
    assert len(rviz) == 1
    assert rviz[0].condition.evaluate(context) is expected
    # IncludeLaunchDescription is not scoped: real -> sensors sets rviz=false
    # in this context. Do not execute sensors or any other real child process.
    context.launch_configurations['rviz'] = child_value
    assert rviz[0].condition.evaluate(context) is expected


def test_installed_rviz_displays_the_mapping_inputs_without_goal_tools():
    share = Path(get_package_share_directory('mitt_bringup'))
    config = yaml.safe_load((share / 'rviz/mapping.rviz').read_text())
    manager = config['Visualization Manager']
    assert manager['Global Options']['Fixed Frame'] == 'map'
    displays = {display['Class']: display for display in manager['Displays']}
    assert displays['rviz_default_plugins/Map']['Topic']['Value'] == '/map'
    scan = displays['rviz_default_plugins/LaserScan']['Topic']
    assert scan['Value'] == '/scan' and scan['Reliability Policy'] == 'Best Effort'
    model = displays['rviz_default_plugins/RobotModel']['Description Topic']
    assert model['Value'] == '/robot_description'
    assert model['Durability Policy'] == 'Transient Local'
    assert displays['rviz_default_plugins/TF']['Enabled'] is True
    assert not any('Goal' in tool['Class'] for tool in manager['Tools'])
