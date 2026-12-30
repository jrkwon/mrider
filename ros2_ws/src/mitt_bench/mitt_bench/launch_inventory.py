# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""What a running stack is made of, and what differs between the twin's and the vehicle's.

ADR-SW4 (docs/design/software.md, Merge 3 in docs/course/weeks/w13.md): the identical launch runs
in sim and on hardware, and four things may differ - the hardware plugin, the clock, the ROS domain
and where sensor data comes from. Everything else (controllers, twist_mux, topic names) must match.

  record   ros2 run mitt_bench launch_inventory record <out.yaml>
           controllers and their state, hardware components and their plugin, nodes, topics,
           use_sim_time, ROS domain - from whatever is running in this shell's domain
  check    ros2 run mitt_bench launch_inventory check <inventory.yaml>
           the teleop stack is up: both controllers active, hardware active, its topics exist
  compare  ros2 run mitt_bench launch_inventory compare <twin.yaml> <vehicle.yaml>
           every difference, sorted into the four allowed rows or UNEXPECTED
"""

import os
import re
import sys
import time

import yaml

CONTROLLERS = ('joint_state_broadcaster', 'ackermann_steering_controller')
TOPICS = ('/joint_states', '/ackermann_steering_controller/odometry',
          '/ackermann_steering_controller/reference_unstamped', '/cmd_vel', '/robot_description',
          '/tf', '/scan', '/imu/data')
PARAM_NODES = ('/controller_manager', '/ackermann_steering_controller', '/twist_mux')

# Where sensor data comes from: the Gazebo bridge in the twin; drivers and the Teensy's
# micro-ROS link on the vehicle (w13.md, "What is allowed to differ"). Matched on node/topic names.
# The Teensy shows up as its own node, /mitt_dbw (firmware kNodeName), next to the agent.
SENSOR_SOURCE = re.compile(r'(ros_gz|gz_bridge|parameter_bridge|rplidar|sllidar|camera|v4l2|usb_cam|'
                           r'micro_ros|/mitt/dbw|^/mitt_dbw$|realsense)', re.I)
CLOCK = re.compile(r'^/clock$')
# The plugin's own node: gz_ros2_control runs one inside Gazebo, the vehicle's ros2_control_node does not.
PLUGIN = re.compile(r'(gz_ros2_control|mitt_hardware)', re.I)
# Teleop is started separately and may be up on one side only; its absence is not a stack difference.
TELEOP = re.compile(r'(joy|teleop)', re.I)


# -- record -------------------------------------------------------------------------------------
def record(timeout=30.0):
    """Inventory of the stack running in this shell's ROS domain, as a dict."""
    import rclpy
    from controller_manager_msgs.srv import ListControllers, ListHardwareComponents
    from rcl_interfaces.srv import GetParameters

    rclpy.init()
    node = rclpy.create_node('launch_inventory')

    def call(srv_type, name, request):
        client = node.create_client(srv_type, name)
        if not client.wait_for_service(timeout_sec=timeout):
            return None
        future = client.call_async(request)
        rclpy.spin_until_future_complete(node, future, timeout_sec=timeout)
        return future.result()

    try:
        time.sleep(1.0)                                   # let discovery settle
        ctrl = call(ListControllers, '/controller_manager/list_controllers',
                    ListControllers.Request())
        hw = call(ListHardwareComponents, '/controller_manager/list_hardware_components',
                  ListHardwareComponents.Request())
        r = call(GetParameters, '/robot_state_publisher/get_parameters',
                 GetParameters.Request(names=['robot_description']))
        urdf = r.values[0].string_value if r and r.values else ''
        # Humble's gz_ros2_control leaves class_type empty; the URDF names the plugin either way.
        urdf_plugins = re.findall(r'<hardware>\s*<plugin>\s*([^<\s]+)\s*</plugin>', urdf)
        sim_time = {}
        for n in PARAM_NODES:
            r = call(GetParameters, f'{n}/get_parameters', GetParameters.Request(names=['use_sim_time']))
            sim_time[n] = bool(r.values[0].bool_value) if r and r.values else None
        nodes = sorted(f"{ns.rstrip('/')}/{name}" for name, ns in node.get_node_names_and_namespaces()
                       if name != 'launch_inventory')
        topics = {t: sorted(ty) for t, ty in node.get_topic_names_and_types()}
    finally:
        node.destroy_node()
        rclpy.shutdown()

    return {
        'ros_domain_id': os.environ.get('ROS_DOMAIN_ID', '0'),
        'ros_localhost_only': os.environ.get('ROS_LOCALHOST_ONLY', '0'),
        'controllers': {c.name: {'type': c.type, 'state': c.state}
                        for c in (ctrl.controller if ctrl else [])},
        'hardware': {h.name: {'plugin': h.class_type or ' '.join(urdf_plugins), 'state': h.state.label}
                     for h in (hw.component if hw else [])},
        'use_sim_time': sim_time,
        'nodes': nodes,
        'topics': topics,
    }


# -- check --------------------------------------------------------------------------------------
def problems(inv):
    """What keeps this inventory from being a working teleop stack; [] when it is one."""
    out = []
    for c in CONTROLLERS:
        state = inv['controllers'].get(c, {}).get('state')
        if state != 'active':
            out.append(f'controller {c} is {state or "missing"}')
    if not inv['hardware']:
        out.append('no hardware component (controller_manager not answering?)')
    for name, h in inv['hardware'].items():
        if h['state'] != 'active':
            out.append(f"hardware {name} ({h['plugin']}) is {h['state']}")
    for t in TOPICS:
        if t not in inv['topics']:
            out.append(f'topic {t} is missing')
    return out


# -- compare ------------------------------------------------------------------------------------
def _row(name):
    if PLUGIN.search(name):
        return 'hardware plugin'
    if CLOCK.search(name):
        return 'clock'
    if SENSOR_SOURCE.search(name):
        return 'sensor data'
    if TELEOP.search(name):
        return 'teleop (started separately)'
    return 'UNEXPECTED'


def compare(a, b):
    """[(row, what)] for every difference between two inventories (a = twin, b = vehicle)."""
    diffs = []
    for name in sorted(set(a['hardware']) | set(b['hardware'])):
        pa = a['hardware'].get(name, {}).get('plugin')
        pb = b['hardware'].get(name, {}).get('plugin')
        if pa != pb:
            diffs.append(('hardware plugin', f'{name}: {pa} -> {pb}'))
    for n in sorted(set(a['use_sim_time']) | set(b['use_sim_time'])):
        if a['use_sim_time'].get(n) != b['use_sim_time'].get(n):
            diffs.append(('clock', f"{n} use_sim_time: {a['use_sim_time'].get(n)} -> "
                                   f"{b['use_sim_time'].get(n)}"))
    if (a['ros_domain_id'], a['ros_localhost_only']) != (b['ros_domain_id'], b['ros_localhost_only']):
        diffs.append(('ROS domain', f"domain {a['ros_domain_id']} (localhost {a['ros_localhost_only']})"
                                    f" -> {b['ros_domain_id']} (localhost {b['ros_localhost_only']})"))
    for name in sorted(set(a['controllers']) | set(b['controllers'])):
        ca, cb = a['controllers'].get(name), b['controllers'].get(name)
        if ca != cb:
            diffs.append(('UNEXPECTED', f'controller {name}: {ca} -> {cb}'))
    for label, sa, sb in (('node', set(a['nodes']), set(b['nodes'])),
                          ('topic', set(a['topics']), set(b['topics']))):
        for n in sorted(sa - sb):
            diffs.append((_row(n), f'{label} {n}: twin only'))
        for n in sorted(sb - sa):
            diffs.append((_row(n), f'{label} {n}: vehicle only'))
    for t in sorted(set(a['topics']) & set(b['topics'])):
        if a['topics'][t] != b['topics'][t]:
            diffs.append(('UNEXPECTED', f"topic {t} type: {a['topics'][t]} -> {b['topics'][t]}"))
    return diffs


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) >= 2 and argv[0] == 'record':
        inv = record()
        with open(argv[1], 'w') as fh:
            yaml.safe_dump(inv, fh, sort_keys=False)
        print(f"{argv[1]}: {len(inv['controllers'])} controllers, {len(inv['hardware'])} hardware, "
              f"{len(inv['nodes'])} nodes, {len(inv['topics'])} topics")
        return 0
    if len(argv) == 2 and argv[0] == 'check':
        with open(argv[1]) as fh:
            found = problems(yaml.safe_load(fh))
        print('\n'.join(found) if found else 'teleop stack is up: controllers and hardware active, topics present')
        return 1 if found else 0
    if len(argv) == 3 and argv[0] == 'compare':
        with open(argv[1]) as fh:
            a = yaml.safe_load(fh)
        with open(argv[2]) as fh:
            b = yaml.safe_load(fh)
        diffs = compare(a, b)
        for row, what in diffs:
            print(f'{row:28s} {what}')
        bad = sum(row == 'UNEXPECTED' for row, _ in diffs)
        print(f'{len(diffs)} differences, {bad} unexpected')
        return 1 if bad else 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main())
