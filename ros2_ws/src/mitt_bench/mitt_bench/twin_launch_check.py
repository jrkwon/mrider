# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""The twin's teleop launch comes up headless, checked by a script (software.md section 8, gate 1).

Starts sim.launch.py (and teleop.launch.py) without a GUI in a gz partition of its own, waits until
both controllers are active and the topics exist, writes the inventory, and shuts everything down.
Exit 0 when the stack came up, 1 when it did not within the timeout.

usage: ros2 run mitt_bench twin_launch_check [--vehicle 2] [--world loop_course.sdf]
                                             [--no-teleop] [--timeout 180] [--out inventory.yaml]

The inventory it writes is the twin's half of Merge 3's "same launch, two targets": record the
vehicle's with `launch_inventory record` and run `launch_inventory compare` on the two.
"""

import argparse
import os
import signal
import subprocess
import sys
import time

import yaml

from mitt_bench import launch_inventory as inv


def _start(cmd, log, env):
    return subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                            env=env, start_new_session=True)


def _stop(procs):
    for p in procs:
        if p.poll() is None:
            os.killpg(p.pid, signal.SIGINT)
    deadline = time.monotonic() + 20
    for p in procs:
        try:
            p.wait(timeout=max(0.1, deadline - time.monotonic()))
        except subprocess.TimeoutExpired:
            os.killpg(p.pid, signal.SIGKILL)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--vehicle', default='2')
    ap.add_argument('--world', default='loop_course.sdf',
                    help='default loop_course.sdf: needs no download, unlike depot.sdf')
    ap.add_argument('--no-teleop', action='store_true')
    ap.add_argument('--timeout', type=float, default=180.0)
    ap.add_argument('--out', default='twin_inventory.yaml')
    ap.add_argument('--log', default='twin_launch_check.log')
    args = ap.parse_args(argv)

    env = dict(os.environ, GZ_PARTITION=f'twin_launch_check_{os.getpid()}')
    procs = []
    t0 = time.monotonic()
    with open(args.log, 'w') as log:
        try:
            procs.append(_start(['ros2', 'launch', 'mitt_bringup', 'sim.launch.py',
                                 f'vehicle:={args.vehicle}', f'world:={args.world}',
                                 'gz_args:=-r -s'], log, env))
            if not args.no_teleop:
                procs.append(_start(['ros2', 'launch', 'mitt_control', 'teleop.launch.py'], log, env))
            found, snapshot, up = ['not checked yet'], None, None
            while time.monotonic() - t0 < args.timeout:
                if procs[0].poll() is not None:
                    found = [f'sim.launch.py exited with {procs[0].returncode}; see {args.log}']
                    break
                snapshot = inv.record(timeout=5.0)
                found = inv.problems(snapshot)
                if not found:
                    up = time.monotonic() - t0
                    break
                time.sleep(3.0)
        finally:
            _stop(procs)
    elapsed = up if up is not None else time.monotonic() - t0
    if snapshot is not None:
        snapshot['check'] = {'vehicle': args.vehicle, 'world': args.world,
                             'teleop': not args.no_teleop, 'seconds_to_up': round(elapsed, 1),
                             'problems': found}
        with open(args.out, 'w') as fh:
            yaml.safe_dump(snapshot, fh, sort_keys=False)
    if found:
        print(f'twin teleop stack NOT up after {elapsed:.0f} s:\n  ' + '\n  '.join(found))
        return 1
    print(f'twin teleop stack up in {elapsed:.0f} s (vehicle {args.vehicle}, {args.world}); '
          f'inventory in {args.out}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
