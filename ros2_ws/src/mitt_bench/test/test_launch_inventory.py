# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""Sorting twin-vs-vehicle differences into the four rows w13.md allows, and checking a stack is up."""

import copy

from mitt_bench import launch_inventory as L

TWIN = {
    'ros_domain_id': '0', 'ros_localhost_only': '1',
    'controllers': {
        'joint_state_broadcaster': {'type': 'joint_state_broadcaster/JointStateBroadcaster',
                                    'state': 'active'},
        'ackermann_steering_controller': {
            'type': 'ackermann_steering_controller/AckermannSteeringController', 'state': 'active'}},
    'hardware': {'mitt': {'plugin': 'gz_ros2_control/GazeboSimSystem', 'state': 'active'}},
    'use_sim_time': {'/controller_manager': True, '/ackermann_steering_controller': True,
                     '/twist_mux': True},
    'nodes': ['/controller_manager', '/robot_state_publisher', '/twist_mux', '/ros_gz_bridge',
              '/gz_ros2_control'],
    'topics': {t: ['x/msg/X'] for t in L.TOPICS + ('/clock',)},
}


def _vehicle():
    v = copy.deepcopy(TWIN)
    v['ros_domain_id'], v['ros_localhost_only'] = '12', '1'
    v['hardware']['mitt']['plugin'] = 'mitt_hardware/MittSystem'
    v['use_sim_time'] = {k: False for k in v['use_sim_time']}
    v['nodes'] = ['/controller_manager', '/robot_state_publisher', '/twist_mux', '/rplidar_node',
                  '/micro_ros_agent']
    del v['topics']['/clock']
    v['topics']['/mitt/dbw/status'] = ['mitt_msgs/msg/DbwStatus']
    return v


def test_only_the_four_allowed_differences_pass():
    diffs = L.compare(TWIN, _vehicle())
    rows = {row for row, _ in diffs}
    assert rows == {'hardware plugin', 'clock', 'ROS domain', 'sensor data'}
    assert ('hardware plugin',
            'mitt: gz_ros2_control/GazeboSimSystem -> mitt_hardware/MittSystem') in diffs


def test_a_different_controller_or_an_unknown_node_is_unexpected():
    v = _vehicle()
    v['controllers']['ackermann_steering_controller']['state'] = 'inactive'
    v['nodes'].append('/my_hack_node')
    unexpected = [what for row, what in L.compare(TWIN, v) if row == 'UNEXPECTED']
    assert any('ackermann_steering_controller' in w for w in unexpected)
    assert any('/my_hack_node' in w for w in unexpected)


def test_a_topic_whose_type_changed_is_unexpected():
    v = _vehicle()
    v['topics']['/cmd_vel'] = ['geometry_msgs/msg/TwistStamped']
    assert any(row == 'UNEXPECTED' and '/cmd_vel' in what for row, what in L.compare(TWIN, v))


def test_teleop_running_on_one_side_only_is_not_a_stack_difference():
    v = _vehicle()
    v['nodes'] += ['/joy_node', '/teleop_twist_joy_node']
    assert not [w for row, w in L.compare(TWIN, v) if row == 'UNEXPECTED']


def test_the_teensy_node_is_a_sensor_source_but_a_lookalike_is_not():
    v = _vehicle()
    v['nodes'] += ['/mitt_dbw', '/mitt_dbw_extra']
    rows = {what: row for row, what in L.compare(TWIN, v)}
    assert rows['node /mitt_dbw: vehicle only'] == 'sensor data'
    assert rows['node /mitt_dbw_extra: vehicle only'] == 'UNEXPECTED'


def test_problems_names_what_is_not_up():
    assert L.problems(TWIN) == []
    broken = copy.deepcopy(TWIN)
    broken['controllers']['ackermann_steering_controller']['state'] = 'inactive'
    del broken['topics']['/scan']
    found = L.problems(broken)
    assert 'controller ackermann_steering_controller is inactive' in found
    assert 'topic /scan is missing' in found
