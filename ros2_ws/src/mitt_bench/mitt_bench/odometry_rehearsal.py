# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""The odometry gate, rehearsed in the twin on the test track, headless.

software.md section 8: translational drift <= 2 % of distance over 20 m straight; heading error
<= 5 deg after a closed 20 m figure-8. Two runs, each in a fresh twin so odometry starts at zero:

  straight  20 m along the test track's bottom corridor
  figure8   a closed figure-8 at the vehicle's planner radius. A 20 m figure-8 needs circles of
            about 1.6 m radius; vehicle 2 cannot turn that tight (2.15 m measured, 2.26 m planned),
            so this one is the smallest it can drive, and longer than 20 m - said in the summary.

Both the wheel odometry (ackermann_steering_controller) and the EKF (/odometry/filtered, wheels +
IMU) are compared with Gazebo's ground truth.

usage: ros2 run mitt_bench odometry_rehearsal --out <dir> [--vehicle 2]
SIM ONLY: steering and the comparison both use ground truth.
"""

import argparse
import math
import os
import subprocess
import sys
import time

import yaml

from mitt_bench import launch_inventory as inv
from mitt_bench import odometry
from mitt_bench.slam_rehearsal import _start, _stop

RUNS = {
    # name: (spawn x, y, yaw, drive_course path)
    'straight': (-13.0, -0.75, 0.0, 'straight'),
    'figure8': (0.0, -0.75, math.pi / 2, 'figure8'),
}


def _run(name, args, out, log):
    x, y, yaw, path = RUNS[name]
    env = dict(os.environ, GZ_PARTITION=f'odometry_rehearsal_{os.getpid()}_{name}')
    sim = ekf = None
    try:
        sim = _start(['ros2', 'launch', 'mitt_bringup', 'sim.launch.py', f'vehicle:={args.vehicle}',
                      'world:=test_track.sdf', 'gz_args:=-r -s', f'x:={x}', f'y:={y}', f'yaw:={yaw}'],
                     log, env)
        t0 = time.monotonic()
        while inv.problems(inv.record(timeout=5.0)):
            if sim.poll() is not None or time.monotonic() - t0 > args.timeout:
                return {'error': 'the twin did not come up'}
            time.sleep(3)
        ekf = _start(['ros2', 'launch', 'mitt_localization', 'ekf.launch.py'], log, env)
        time.sleep(8)
        run_dir = os.path.join(out, name)
        subprocess.run(['ros2', 'run', 'mitt_bench', 'drive_course', '--ros-args',
                        '-p', f'vehicle:={args.vehicle}', '-p', 'course:=' + args.course,
                        '-p', f'path:={path}', '-p', 'length:=20.0', '-p', f'out_dir:={run_dir}'],
                       stdout=log, stderr=subprocess.STDOUT, env=env, timeout=600)
        with open(os.path.join(run_dir, 'summary.yaml')) as fh:
            return yaml.safe_load(fh)
    finally:
        for p in (ekf, sim):
            if p is not None:
                _stop(p)


def main(argv=None):
    from ament_index_python.packages import get_package_share_directory

    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--out', required=True)
    ap.add_argument('--vehicle', default='2')
    ap.add_argument('--timeout', type=float, default=180.0)
    args = ap.parse_args(argv)
    args.course = os.path.join(get_package_share_directory('mitt_sim'), 'config', 'courses',
                               'test_track.yaml')
    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)

    results = {}
    with open(os.path.join(out, 'run.log'), 'w') as log:
        for name in RUNS:
            results[name] = _run(name, args, out, log)

    s, f8 = results['straight'], results['figure8']
    gate = {}
    for key in ('wheel_odometry', 'ekf_odometry'):
        a, b = s.get(key), f8.get(key)
        gate[key] = {
            'straight_drift_pct': a['drift_pct'] if isinstance(a, dict) else None,
            'straight_pass': isinstance(a, dict) and a['drift_pct'] <= odometry.DRIFT_LIMIT_PCT,
            'figure8_heading_error_deg': b['heading_error_deg'] if isinstance(b, dict) else None,
            'figure8_pass': isinstance(b, dict) and b['heading_error_deg'] <= odometry.HEADING_LIMIT_DEG,
        }
    summary = {
        'date': s.get('date'), 'commit': s.get('commit'), 'vehicle': args.vehicle,
        'course': 'test_track.yaml',
        'straight_m': s.get('driven_m'), 'figure8_m': f8.get('path_length_m'),
        'figure8_note': (f"a 20 m figure-8 needs ~1.6 m radius; vehicle {args.vehicle} plans at "
                         f"{f8.get('planner_radius_m')} m, so the smallest it can drive is "
                         f"{f8.get('path_length_m')} m"),
        'gate': gate,
        'runs': {k: {kk: v.get(kk) for kk in ('completed', 'driven_m', 'sim_time_s', 'max_cross_track_m',
                                              'wheel_odometry', 'ekf_odometry')}
                 for k, v in results.items()},
    }
    with open(os.path.join(out, 'summary.yaml'), 'w') as fh:
        yaml.safe_dump(summary, fh, sort_keys=False)
    print(yaml.safe_dump(summary, sort_keys=False), end='')
    return 0 if all(v['straight_pass'] and v['figure8_pass'] for v in gate.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
