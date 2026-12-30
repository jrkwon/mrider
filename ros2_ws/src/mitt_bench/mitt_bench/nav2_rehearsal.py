# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""Demo step 3 rehearsed in the twin: localize on a saved map, then Nav2 goals, end to end.

docs/course/weeks/w14.md, the claim: teleop, then a hallway map, then a Nav2 goal - "localized on
the saved map, the vehicle drives to a goal on its own" (docs/build/08-autonomous.md phases B-C).

  1. the twin of the vehicle on the loop course
  2. localization.launch.py on the map: AMCL + the EKF, as on the vehicle
  3. record_course: the side-by-side video, with Nav2's plan and the goals drawn on the map
  4. nav2.launch.py vehicle:=N: the vehicle's own footprint and planner radius
  5. the initial pose (what a person gives with RViz's 2D Pose Estimate), then the goals one by
     one through the navigate_to_pose action, each measured against Gazebo's ground truth
     (mitt_bench/nav_goals.py) -> summary.yaml

Nav2's /cmd_vel goes through twist_mux to the steering controller, the path it takes on the
vehicle. Only the measuring uses the truth; nothing here steers by it.

usage: ros2 run mitt_bench nav2_rehearsal --map <map.yaml> --out <dir> [--video <file.mp4>]
           [--vehicle 2] [--speedup 2] [--goals <goals.yaml>]
           [--xy-tolerance <m>] [--yaw-tolerance <rad>]

--xy-tolerance / --yaw-tolerance set the goal checker on the running controller_server, so how
close the vehicle can park can be measured without editing nav2_params.yaml.
"""

import argparse
from datetime import datetime
import math
import os
import shutil
import subprocess
import sys
import time

from ament_index_python.packages import get_package_share_directory
import yaml

from mitt_bench import course as courselib
from mitt_bench import launch_inventory as inv
from mitt_bench import map_world
from mitt_bench import nav_goals
from mitt_bench.sim_vs_real import _existing_dir, _git_state
from mitt_bench.slam_rehearsal import _start, _stop

STATUS = {4: 'SUCCEEDED', 5: 'CANCELED', 6: 'ABORTED'}


def _lifecycle_active(node, env, timeout):
    """True once `ros2 lifecycle get <node>` says active, polled for up to `timeout` seconds."""
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        try:
            r = subprocess.run(['ros2', 'lifecycle', 'get', node], env=env, capture_output=True,
                               text=True, timeout=15)
            if r.stdout.startswith('active'):
                return True
        except subprocess.TimeoutExpired:
            pass
        time.sleep(2)
    return False


def _set_goal_checker(xy, yaw, env, log):
    """Set the goal checker's tolerances on the running controller_server; return what it holds."""
    held = {}
    for name, value in (('xy_goal_tolerance', xy), ('yaw_goal_tolerance', yaw)):
        param = f'goal_checker.{name}'
        if value is not None:
            r = subprocess.run(['ros2', 'param', 'set', '/controller_server', param, str(value)],
                               env=env, capture_output=True, text=True, timeout=30)
            log.write(f'[nav2_rehearsal] set {param} {value}: {r.stdout.strip()} {r.stderr.strip()}\n')
        r = subprocess.run(['ros2', 'param', 'get', '/controller_server', param], env=env,
                           capture_output=True, text=True, timeout=30)
        try:
            held[name] = float(r.stdout.split()[-1])
        except (IndexError, ValueError):
            held[name] = None
    return held


def _set_speed(v, env, log):
    """The car's Nav2 speed cap, as ros2_ws/tools/real_car/mitt_real.sh (role limits) sets it."""
    sets = [('/controller_server', 'FollowPath.desired_linear_vel', str(v)),
            ('/controller_server', 'FollowPath.regulated_linear_scaling_min_speed', '0.15'),
            ('/velocity_smoother', 'max_velocity', f'[{v}, 0.0, 1.0]'),
            ('/velocity_smoother', 'min_velocity', f'[-{v}, 0.0, -1.0]')]
    # One call can hang while Nav2 is busy (seen on the car, and in the twin on 2026-12-20), so each
    # set gets 15 s and 3 tries, as mitt_real.sh does, and a failure is logged, not raised.
    ok = True
    for node, param, value in sets:
        done = False
        for attempt in range(1, 4):
            try:
                r = subprocess.run(['ros2', 'param', 'set', node, param, value], env=env,
                                   capture_output=True, text=True, timeout=15)
                done = 'Set parameter successful' in r.stdout
                log.write(f'[nav2_rehearsal] set {node} {param} {value} (try {attempt}): '
                          f'{r.stdout.strip()} {r.stderr.strip()}\n')
            except subprocess.TimeoutExpired:
                log.write(f'[nav2_rehearsal] set {node} {param} {value} (try {attempt}): timed out\n')
            if done:
                break
        ok = ok and done
    return ok


def _run_goals(goals, vehicle, course, goal_timeout, log, tolerances=(None, None), speed=None):
    """Initial pose, then each goal through navigate_to_pose. Returns the legs (nav_goals.leg)."""
    from geometry_msgs.msg import PoseWithCovarianceStamped
    from nav2_msgs.action import NavigateToPose
    import rclpy
    from rclpy.action import ActionClient
    from rclpy.node import Node
    from std_msgs.msg import String
    from tf2_ros import Buffer, TransformListener

    from mitt_bench.sim_vs_real import _subscribe_truth

    rclpy.init()
    node = Node('nav2_rehearsal')
    logger = node.get_logger()
    truth = []
    gz = _subscribe_truth(f'/world/{course.name}/dynamic_pose/info', 'mitt', truth, logger,
                          with_yaw=True)
    tf = Buffer()
    TransformListener(tf, node)
    caption = node.create_publisher(String, '/mitt_bench/caption', 10)
    init_pub = node.create_publisher(PoseWithCovarianceStamped, '/initialpose', 10)
    amcl_seen = []
    node.create_subscription(PoseWithCovarianceStamped, '/amcl_pose',
                             lambda m: amcl_seen.append(m), 10)
    client = ActionClient(node, NavigateToPose, 'navigate_to_pose')
    footprint, _ = courselib.vehicle_numbers(vehicle)
    walls = course.walls()

    def spin_for(seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            rclpy.spin_once(node, timeout_sec=0.05)

    def say(text):
        caption.publish(String(data=text))
        log.write(f'[nav2_rehearsal] {text}\n')
        log.flush()

    def estimate():
        try:
            tr = tf.lookup_transform('map', 'base_link', rclpy.time.Time())
            return tr.transform.translation.x, tr.transform.translation.y
        except Exception:
            return None

    legs, checker = [], {}
    try:
        if not client.wait_for_server(timeout_sec=90.0):
            say('navigate_to_pose never came up')
            return legs, checker
        checker = _set_goal_checker(*tolerances, dict(os.environ), log)
        log.write(f'[nav2_rehearsal] goal checker {checker}\n')
        if speed is not None:
            checker['speed_cap_m_s'] = speed if _set_speed(speed, dict(os.environ), log) else None
        spin_for(2.0)
        if not truth:
            say('no ground truth from Gazebo')
            return legs, checker
        # the initial pose: where the vehicle stands, as a person would click it in RViz. Stamp 0
        # means "the latest transform", which a click also gets.
        _, x, y, yaw = truth[-1]
        msg = PoseWithCovarianceStamped()
        msg.header.frame_id = 'map'
        msg.pose.pose.position.x, msg.pose.pose.position.y = x, y
        msg.pose.pose.orientation.z, msg.pose.pose.orientation.w = math.sin(yaw / 2), math.cos(yaw / 2)
        cov = [0.0] * 36
        cov[0] = cov[7] = 0.25 ** 2
        cov[35] = math.radians(15) ** 2
        msg.pose.covariance = cov
        for _ in range(10):
            init_pub.publish(msg)
            spin_for(1.0)
            if amcl_seen:
                break
        say(f'initial pose {x:.2f} {y:.2f} {math.degrees(yaw):.0f} deg'
            f' ({"AMCL answered" if amcl_seen else "no /amcl_pose yet"})')
        # Nav2 finishes activating only once map -> odom exists, i.e. after the initial pose
        if not _lifecycle_active('/bt_navigator', dict(os.environ), 60.0):
            say('bt_navigator is not active: goals will be rejected')
        spin_for(3.0)

        for i, g in enumerate(goals, 1):
            label = f"goal {i}/{len(goals)}: {g['name']} ({g['x']:.2f}, {g['y']:.2f}, {g['yaw_deg']:.0f} deg)"
            say(label)
            goal = NavigateToPose.Goal()
            goal.pose.header.frame_id = 'map'
            goal.pose.pose.position.x, goal.pose.pose.position.y = g['x'], g['y']
            h = math.radians(g['yaw_deg'])
            goal.pose.pose.orientation.z, goal.pose.pose.orientation.w = math.sin(h / 2), math.cos(h / 2)
            feedback = {'recoveries': 0}

            def on_feedback(fb, feedback=feedback):
                feedback['recoveries'] = fb.feedback.number_of_recoveries

            start = len(truth)
            pairs = []
            send = client.send_goal_async(goal, feedback_callback=on_feedback)
            while not send.done():
                rclpy.spin_once(node, timeout_sec=0.05)
            handle = send.result()
            status = 'REJECTED'
            if handle.accepted:
                result = handle.get_result_async()
                end = time.monotonic() + goal_timeout
                next_sample = 0.0
                while not result.done():
                    rclpy.spin_once(node, timeout_sec=0.05)
                    now = time.monotonic()
                    if now >= next_sample and truth:
                        est = estimate()
                        if est is not None:
                            pairs.append((truth[-1][1:3], est))
                        next_sample = now + 0.2
                    if now > end:
                        cancel = handle.cancel_goal_async()
                        while not cancel.done():
                            rclpy.spin_once(node, timeout_sec=0.05)
                        status = 'TIMEOUT'
                        break
                if status != 'TIMEOUT':
                    status = STATUS.get(result.result().status, str(result.result().status))
            result_at = len(truth) - start
            spin_for(1.0)                                     # let the vehicle settle
            est = estimate()
            if est is not None and truth:
                pairs.append((truth[-1][1:3], est))
            rec = nav_goals.leg(g, status, truth[start:], pairs, footprint, walls,
                                feedback['recoveries'], result_at)
            legs.append(rec)
            say(f"goal {i}: {status}"
                + (f", {rec['goal_error_m'] * 100:.0f} cm from the goal" if 'goal_error_m' in rec else ''))
            spin_for(2.0)
        say('done')
        spin_for(1.0)
    finally:
        del gz
        node.destroy_node()
        rclpy.shutdown()
    return legs, checker


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--map', required=True, help='the saved map (.yaml), used as it is')
    ap.add_argument('--out', required=True)
    ap.add_argument('--video', help='where the video goes (default <out>/record/video.mp4)')
    ap.add_argument('--vehicle', default='2')
    ap.add_argument('--world', help='course or map-world YAML (default: the loop course); '
                    'its name.sdf must be in mitt_sim/worlds, the car spawns at its start')
    ap.add_argument('--speedup', default='2')
    ap.add_argument('--goals', help='a YAML list of {name, x, y, yaw_deg} (default: the loop course)')
    ap.add_argument('--xy-tolerance', type=float,
                    help="set the goal checker's xy_goal_tolerance (m) before the goals; "
                         'default: as nav2_params.yaml has it')
    ap.add_argument('--yaw-tolerance', type=float, help='likewise yaw_goal_tolerance (rad)')
    ap.add_argument('--nav-speed', type=float,
                    help="cap Nav2's speed (m/s) as the car's mitt_real.sh does (0.25)")
    ap.add_argument('--ekf-params', help='extra EKF parameter file, passed to localization.launch.py')
    ap.add_argument('--goal-timeout', type=float, default=240.0, help='wall seconds per goal')
    ap.add_argument('--timeout', type=float, default=180.0, help='for the twin to come up')
    args = ap.parse_args(argv)

    out = os.path.abspath(args.out)
    map_yaml = os.path.abspath(args.map)
    os.makedirs(out, exist_ok=True)
    rec_dir = os.path.join(out, 'record')
    goals = nav_goals.LOOP_GOALS
    if args.goals:
        with open(args.goals) as fh:
            goals = yaml.safe_load(fh)
    course_yaml = os.path.abspath(args.world) if args.world else os.path.join(
        get_package_share_directory('mitt_sim'), 'config', 'courses', 'loop_course.yaml')
    course = map_world.load_world(course_yaml)
    sx, sy, syaw = course.start
    commit = _git_state(_existing_dir(out))
    # this process subscribes to Gazebo too, so the partition goes into its own environment
    os.environ['GZ_PARTITION'] = f'nav2_rehearsal_{os.getpid()}'
    env = dict(os.environ)
    log = open(os.path.join(out, 'run.log'), 'w')
    procs = []
    legs, checker = [], {}
    restarts = 0
    try:
        procs.append(_start(['ros2', 'launch', 'mitt_bringup', 'sim.launch.py',
                             f'vehicle:={args.vehicle}', f'world:={course.name}.sdf',
                             f'x:={sx}', f'y:={sy}', f'yaw:={syaw}',
                             'gz_args:=-r -s'], log, env))
        t0 = time.monotonic()
        while inv.problems(inv.record(timeout=5.0)):
            if procs[0].poll() is not None or time.monotonic() - t0 > args.timeout:
                print(f'the twin did not come up; see {out}/run.log')
                return 1
            time.sleep(3)
        # AMCL's lifecycle can hang at "Configuring amcl": the reply to the lifecycle manager's
        # change_state is lost ("failed to send response to /amcl/change_state (timeout)") and
        # the manager waits for it forever. Seen in 2 runs of 7 on 2026-12-12. Start it again, and
        # count how often that was needed.
        restarts = 0
        while True:
            loc_cmd = ['ros2', 'launch', 'mitt_navigation', 'localization.launch.py',
                       f'map:={map_yaml}']
            if args.ekf_params:
                loc_cmd.append(f'ekf_params:={os.path.abspath(args.ekf_params)}')
            loc = _start(loc_cmd, log, env)
            if _lifecycle_active('/amcl', env, 30.0):
                break
            log.write('[nav2_rehearsal] AMCL not active after 30 s: restarting localization\n')
            _stop(loc)
            restarts += 1
            if restarts > 3:
                print(f'AMCL never became active; see {out}/run.log')
                return 1
        procs.append(loc)
        time.sleep(3)
        goal_marks = ';'.join(f"{g['x']},{g['y']},{g['yaw_deg']}" for g in goals)
        procs.append(_start(['ros2', 'run', 'mitt_bench', 'record_course', '--ros-args',
                             '-p', f'out_dir:={rec_dir}', '-p', f'speedup:={float(args.speedup)}',
                             '-p', f'course:={course_yaml}',
                             '-p', f'title:=MRider twin - vehicle {args.vehicle} - '
                                   'Nav2 goals on the saved map',
                             '-p', 'estimate:=AMCL',
                             '-p', f'goals:={goal_marks}'], log, env))
        procs.append(_start(['ros2', 'launch', 'mitt_navigation', 'nav2.launch.py',
                             f'vehicle:={args.vehicle}'], log, env))
        legs, checker = _run_goals(goals, int(args.vehicle), course, args.goal_timeout, log,
                                   (args.xy_tolerance, args.yaw_tolerance), args.nav_speed)
    finally:
        for p in reversed(procs):
            _stop(p)
        log.close()

    video = os.path.join(rec_dir, 'video.mp4')
    if args.video and os.path.exists(video):
        os.makedirs(os.path.dirname(os.path.abspath(args.video)), exist_ok=True)
        shutil.move(video, args.video)
    passed, reasons = nav_goals.verdict(legs) if legs else (False, ['no goal was sent'])
    footprint, radius = courselib.vehicle_numbers(int(args.vehicle))
    summary = {
        'date': datetime.now().strftime('%Y-%m-%d'),
        'commit': commit,
        'vehicle': args.vehicle,
        'course': os.path.basename(course_yaml),
        'map': os.path.basename(map_yaml),
        'planner_radius_m': round(radius, 3),
        'goal_checker': checker,
        'ekf_params': os.path.basename(args.ekf_params) if args.ekf_params else None,
        'localization_restarts': restarts,
        'goals_sent': len(goals),
        'goals_succeeded': sum(g['status'] == 'SUCCEEDED' for g in legs),
        'passed': passed,
        'reasons': reasons,
        'legs': legs,
    }
    with open(os.path.join(out, 'summary.yaml'), 'w') as fh:
        yaml.safe_dump(summary, fh, sort_keys=False)
    print(yaml.safe_dump(summary, sort_keys=False), end='')
    return 0 if passed else 1


if __name__ == '__main__':
    sys.exit(main())
