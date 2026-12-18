#!/usr/bin/env python3
"""Reduce a steer_step_test.py CSV to range, rate limit and command latency."""
import csv
import math
import statistics
import sys



def bicycle(left, right):
    """Centre-wheel angle equivalent to the two Ackermann angles."""
    if abs(left) < 1e-4 or abs(right) < 1e-4:
        return (left + right) / 2.0
    return math.atan(2.0 / (1.0 / math.tan(left) + 1.0 / math.tan(right)))


def pct(values, p):
    s = sorted(values)
    k = (len(s) - 1) * p / 100.0
    lo, hi = int(math.floor(k)), int(math.ceil(k))
    return s[lo] + (s[hi] - s[lo]) * (k - lo)


def main(path, threshold_deg=0.5):
    joints, switches = [], []
    with open(path) as fh:
        for row in csv.DictReader(fh):
            t, a, b = float(row['t']), float(row['a']), float(row['b'])
            if row['kind'] == 'joint':
                joints.append((t, a, b, bicycle(a, b)))
            elif row['kind'] == 'switch':
                switches.append((t, a))
    latencies, rates, locks_l, locks_r, locks_c = [], [], [], [], []
    thr = math.radians(threshold_deg)
    # the first switch starts from centre; use the lock-to-lock ones only
    for (t0, sign), (t1, _) in zip(switches[1:], switches[2:] + [(joints[-1][0], 0)]):
        seg = [j for j in joints if t0 <= j[0] < t1]
        before = [j for j in joints if t0 - 0.2 <= j[0] < t0]
        if len(seg) < 20 or not before:
            continue
        start = before[-1][3]
        moved = [j for j in seg if (j[3] - start) * sign > thr]
        if not moved:
            continue
        latencies.append((moved[0][0] - t0) * 1000.0)
        end = statistics.mean(j[3] for j in seg[-10:])
        lo, hi = start + 0.2 * (end - start), start + 0.8 * (end - start)
        ramp = [j for j in seg if min(lo, hi) <= j[3] <= max(lo, hi)]
        if len(ramp) >= 3 and ramp[-1][0] > ramp[0][0]:
            rates.append(abs(ramp[-1][3] - ramp[0][3]) / (ramp[-1][0] - ramp[0][0]))
        tail = seg[-10:]
        locks_l.append(math.degrees(statistics.mean(abs(j[1]) for j in tail)))
        locks_r.append(math.degrees(statistics.mean(abs(j[2]) for j in tail)))
        locks_c.append(math.degrees(abs(end)))
    dts = [b[0] - a[0] for a, b in zip(joints, joints[1:]) if b[0] > a[0]]
    print(f'file                 {path}')
    print(f'lock-to-lock steps   {len(latencies)}')
    print(f'joint_states period  {statistics.median(dts) * 1000:.1f} ms (resolution of every time below)')

    def line(name, v, unit):
        print(f'{name:<21}median {statistics.median(v):.2f}  min {min(v):.2f}  max {max(v):.2f}'
              f'  p95 {pct(v, 95):.2f}  {unit}  (n={len(v)})')
    line('command latency', latencies, 'ms')
    line('steer rate', rates, 'rad/s')
    line('lock, left wheel', locks_l, 'deg')
    line('lock, right wheel', locks_r, 'deg')
    line('lock, bicycle', locks_c, 'deg')


if __name__ == '__main__':
    main(sys.argv[1])
