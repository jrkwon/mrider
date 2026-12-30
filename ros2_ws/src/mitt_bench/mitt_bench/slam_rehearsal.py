# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""The SLAM gate, rehearsed in the twin on the loop course, end to end and headless.

software.md section 8: slam_toolbox closes a >= 30 m hallway loop; repeated observations of the
same wall agree within 10 cm; the map loads in Nav2 without manual editing.

  1. the twin of the vehicle on the course, and slam.launch.py (slam_toolbox + EKF)
  2. record_course: the side-by-side video and SLAM pose against ground truth
  3. drive_course: `laps` laps by ground truth, past the start so the loop is closed
  4. map_saver_cli: the map, as a person would save it
  5. map_server loads that file untouched and publishes it: the "loads in Nav2" part
  6. map_quality: wall surfaces and SLAM pose error -> summary.yaml

usage: ros2 run mitt_bench slam_rehearsal --out <dir> [--video <file.mp4>] [--vehicle 2]
           [--laps 1.2] [--speedup 2]
SIM ONLY: steering and the comparison both use Gazebo's ground truth.
"""

import argparse
import os
import shutil
import signal
import subprocess
import sys
import time

from ament_index_python.packages import get_package_share_directory
import yaml

from mitt_bench import launch_inventory as inv
from mitt_bench import map_quality


def _start(cmd, log, env):
    return subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                            env=env, start_new_session=True)


def _stop(p, wait=20):
    if p.poll() is None:
        os.killpg(p.pid, signal.SIGINT)
        try:
            p.wait(timeout=wait)
        except subprocess.TimeoutExpired:
            os.killpg(p.pid, signal.SIGKILL)


def _map_loads(map_yaml, env, log):
    """True when nav2's map_server loads the saved file as it is and publishes it on /map."""
    server = _start(['ros2', 'run', 'nav2_map_server', 'map_server', '--ros-args',
                     '-p', f'yaml_filename:={map_yaml}'], log, env)
    try:
        time.sleep(3)
        for state in ('configure', 'activate'):
            r = subprocess.run(['ros2', 'lifecycle', 'set', '/map_server', state], env=env,
                               capture_output=True, text=True, timeout=30)
            log.write(r.stdout + r.stderr)
            if 'successful' not in r.stdout.lower():
                return False
        # Humble's echo needs the reliability and the type spelt out to match a latched map
        r = subprocess.run(['ros2', 'topic', 'echo', '--once', '--qos-durability', 'transient_local',
                            '--qos-reliability', 'reliable', '/map', 'nav_msgs/msg/OccupancyGrid',
                            '--field', 'info'], env=env, capture_output=True, text=True,
                           timeout=30)
        log.write(r.stdout + r.stderr)
        return 'resolution' in r.stdout
    except subprocess.TimeoutExpired:
        return False
    finally:
        _stop(server)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--out', required=True)
    ap.add_argument('--video', help='where the video goes (default <out>/video.mp4)')
    ap.add_argument('--vehicle', default='2')
    ap.add_argument('--laps', default='1.2')
    ap.add_argument('--slam-params', help='extra slam_toolbox parameter file, passed to slam.launch.py')
    ap.add_argument('--ekf-params', help='extra EKF parameter file, passed to slam.launch.py')
    ap.add_argument('--speed', default='0.5', help='drive speed, m/s (the car maps at 0.25)')
    ap.add_argument('--speedup', default='2')
    ap.add_argument('--timeout', type=float, default=180.0)
    args = ap.parse_args(argv)

    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    rec_dir = os.path.join(out, 'record')
    course_yaml = os.path.join(get_package_share_directory('mitt_sim'), 'config', 'courses',
                               'loop_course.yaml')
    env = dict(os.environ, GZ_PARTITION=f'slam_rehearsal_{os.getpid()}')
    log = open(os.path.join(out, 'run.log'), 'w')
    sim = slam = rec = None
    try:
        sim = _start(['ros2', 'launch', 'mitt_bringup', 'sim.launch.py', f'vehicle:={args.vehicle}',
                      'world:=loop_course.sdf', 'gz_args:=-r -s'], log, env)
        t0 = time.monotonic()
        while inv.problems(inv.record(timeout=5.0)):
            if sim.poll() is not None or time.monotonic() - t0 > args.timeout:
                print(f'the twin did not come up; see {out}/run.log')
                return 1
            time.sleep(3)
        slam_cmd = ['ros2', 'launch', 'mitt_navigation', 'slam.launch.py']
        if args.slam_params:
            slam_cmd.append(f'slam_params:={os.path.abspath(args.slam_params)}')
        if args.ekf_params:
            slam_cmd.append(f'ekf_params:={os.path.abspath(args.ekf_params)}')
        slam = _start(slam_cmd, log, env)
        time.sleep(15)                                  # EKF and slam_toolbox, first map
        rec = _start(['ros2', 'run', 'mitt_bench', 'record_course', '--ros-args',
                      '-p', f'out_dir:={rec_dir}', '-p', f'speedup:={float(args.speedup)}'], log, env)
        time.sleep(5)
        drive = subprocess.run(['ros2', 'run', 'mitt_bench', 'drive_course', '--ros-args',
                                '-p', f'vehicle:={args.vehicle}', '-p', f'laps:={args.laps}',
                                '-p', f'speed:={float(args.speed)}',
                                '-p', f'out_dir:={os.path.join(out, "lap")}'],
                               stdout=log, stderr=subprocess.STDOUT, env=env, timeout=900)
        time.sleep(3)
        subprocess.run(['ros2', 'run', 'nav2_map_server', 'map_saver_cli', '-f',
                        os.path.join(out, 'map'), '--ros-args', '-p', 'use_sim_time:=true'],
                       stdout=log, stderr=subprocess.STDOUT, env=env, timeout=60)
    finally:
        for p in (rec, slam, sim):
            if p is not None:
                _stop(p)
    loads = _map_loads(os.path.join(out, 'map.yaml'), env, log)
    log.close()

    if args.video and os.path.exists(os.path.join(rec_dir, 'video.mp4')):
        os.makedirs(os.path.dirname(os.path.abspath(args.video)), exist_ok=True)
        shutil.move(os.path.join(rec_dir, 'video.mp4'), args.video)
    summary = map_quality.summarise(os.path.join(out, 'map.yaml'), course_yaml,
                                    os.path.join(rec_dir, 'poses.csv'))
    with open(os.path.join(out, 'lap', 'summary.yaml')) as fh:
        lap = yaml.safe_load(fh)
    summary = {'date': lap.get('date'), 'commit': lap.get('commit'), 'vehicle': args.vehicle,
               'slam_params': os.path.basename(args.slam_params) if args.slam_params else None,
               'ekf_params': os.path.basename(args.ekf_params) if args.ekf_params else None,
               'speed_m_s': float(args.speed),
               'course': 'loop_course.yaml', 'loop_length_m': lap['path_length_m'],
               'driven_m': lap['driven_m'], 'drive_completed': lap['completed'] and drive.returncode == 0,
               'map_loads_in_map_server': loads, **summary}
    with open(os.path.join(out, 'summary.yaml'), 'w') as fh:
        yaml.safe_dump(summary, fh, sort_keys=False)
    print(yaml.safe_dump(summary, sort_keys=False), end='')
    ok = (summary['drive_completed'] and loads
          and summary['wall_to_surface_m']['p95'] <= map_quality.WALL_LIMIT)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
