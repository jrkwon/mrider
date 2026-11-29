# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""Numbers from samples: the analysis half of the sim-vs-real measurement.

No ROS imports, so test/test_analysis.py checks every function here without a
running twin. sim_vs_real.py only collects samples and calls these.
"""

import math
import statistics
import xml.etree.ElementTree as ET


def fit_circle(points):
    """Least-squares circle through (x, y) points, as (xc, yc, r).

    The algebraic fit of docs/course/labs/lab4.md Part 3, returning the centre
    as well. r is inf when the points lie on a straight line.
    """
    n = len(points)
    if n < 3:
        raise ValueError(f'a circle needs at least 3 points, got {n}')
    mx = sum(p[0] for p in points) / n
    my = sum(p[1] for p in points) / n
    u = [(p[0] - mx, p[1] - my) for p in points]

    suu = sum(a * a for a, _ in u)
    svv = sum(b * b for _, b in u)
    suv = sum(a * b for a, b in u)
    suuu = sum(a ** 3 for a, _ in u)
    svvv = sum(b ** 3 for _, b in u)
    suvv = sum(a * b * b for a, b in u)
    svuu = sum(b * a * a for a, b in u)

    d = 2.0 * (suu * svv - suv * suv)
    scale = suu * svv
    if scale == 0.0 or abs(d) < 1e-12 * scale:
        return mx, my, math.inf
    uc = (svv * (suuu + suvv) - suv * (svvv + svuu)) / d
    vc = (suu * (svvv + svuu) - suv * (suuu + suvv)) / d
    return mx + uc, my + vc, math.sqrt(uc * uc + vc * vc + (suu + svv) / n)


def settled(values, tail=0.5):
    """Median of the last `tail` fraction of values: the level after a transient."""
    if not values:
        raise ValueError('no samples')
    k = max(1, int(round(len(values) * tail)))
    return statistics.median(values[-k:])


def _cross(t0, p0, t1, p1, level):
    """Time at which progress crosses `level` between two samples (linear)."""
    if p1 == p0:
        return t1
    return t0 + (level - p0) * (t1 - t0) / (p1 - p0)


def step_response(times, values, t_cmd, start, final, move_threshold, lo=0.1, hi=0.9):
    """Latency and slew rate of one step of a signal, as (latency, rate).

    times, values: the response, times ascending; samples before t_cmd may be
    included. start, final: the level before the step and the settled level
    after it.

    latency  the first sample at or after t_cmd that is more than
             move_threshold from start, minus t_cmd (sample resolution).
    rate     (hi - lo) * |final - start| / (t_hi - t_lo), with the lo and hi
             crossings interpolated between samples.

    Either is None when the response never gets that far.
    """
    span = abs(final - start)
    if span <= move_threshold:
        return None, None
    sign = 1.0 if final > start else -1.0
    latency = t_lo = t_hi = None
    prev = None
    for t, v in zip(times, values):
        p = (v - start) * sign
        if t >= t_cmd:
            if latency is None and p > move_threshold:
                latency = t - t_cmd
            if prev is not None:
                if t_lo is None and prev[1] < lo * span <= p:
                    t_lo = _cross(prev[0], prev[1], t, p, lo * span)
                if t_hi is None and prev[1] < hi * span <= p:
                    t_hi = _cross(prev[0], prev[1], t, p, hi * span)
        if latency is not None and t_hi is not None:
            break
        prev = (t, p)
    rate = None
    if t_lo is not None and t_hi is not None and t_hi > t_lo:
        rate = (hi - lo) * span / (t_hi - t_lo)
    return latency, rate


def equivalent_steer(left, right):
    """Bicycle-model angle of an Ackermann pair, in rad: cot d = (cot dl + cot dr) / 2."""
    if abs(left) < 1e-9 or abs(right) < 1e-9:
        return 0.5 * (left + right)
    c = 0.5 * (1.0 / math.tan(left) + 1.0 / math.tan(right))
    if abs(c) < 1e-12:
        return math.copysign(math.pi / 2.0, left)
    return math.atan(1.0 / c)


def percentile(values, p):
    """Linear-interpolated percentile of values, p in [0, 100]."""
    if not values:
        raise ValueError('no samples')
    s = sorted(values)
    k = (len(s) - 1) * p / 100.0
    f = math.floor(k)
    c = math.ceil(k)
    return s[f] + (s[c] - s[f]) * (k - f)


def pct_diff(sim, real):
    """(sim - real) / real in percent, or None when either value is missing."""
    if sim is None or real is None:
        return None
    if not (math.isfinite(sim) and math.isfinite(real)) or real == 0:
        return None
    return 100.0 * (sim - real) / real


def vehicle_geometry(urdf_xml, steer_joint='front_left_steer_joint'):
    """The twin's geometry, read back from the URDF it is running.

    base_link sits at the rear-axle centre on the ground (REP-105,
    docs/design/software.md 3.3), so a front steer joint's origin gives the
    wheelbase (x), half the track (y) and the wheel radius (z), and its limit
    gives the steering range and rate limit. Only top-level <joint> elements
    are read: the <ros2_control> block reuses the joint names without origins.
    """
    root = ET.fromstring(urdf_xml)
    for joint in root.findall('joint'):
        if joint.get('name') != steer_joint:
            continue
        x, y, z = (float(v) for v in joint.find('origin').get('xyz').split())
        limit = joint.find('limit')
        return {
            'wheelbase': x,
            'track_width': 2.0 * abs(y),
            'wheel_radius': z,
            'steer_limit_deg': math.degrees(float(limit.get('upper'))),
            'steer_rate_limit': float(limit.get('velocity')),
        }
    raise ValueError(f'no top-level joint named {steer_joint!r} in the URDF')
