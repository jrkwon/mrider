# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""Nav2 goal legs, measured against ground truth: the arithmetic, without ROS.

A leg is one NavigateToPose goal. From the truth poses (t, x, y, yaw) the vehicle really drove
during the leg, and the localization estimate (map -> base_link) logged beside them, it gives:
where the vehicle stopped against the goal, how far it drove and how much of that in reverse,
how far the estimate was from the truth, and the smallest footprint-to-wall gap.
"""

import math

from mitt_bench import course as courselib

# Goals on the loop course (loop_course.yaml), in the map frame. The SLAM rehearsal's map is
# started with the vehicle at the world origin, so its map frame is the world frame to within
# the SLAM pose error (2 cm at the end of that run).
# Corridor centrelines: bottom y 0, top y 6.5, left x -6.75, right x 6.75.
LOOP_GOALS = [
    {'name': 'right corridor', 'x': 6.75, 'y': 3.25, 'yaw_deg': 90.0},
    {'name': 'top corridor', 'x': 0.0, 'y': 6.5, 'yaw_deg': 180.0},
    {'name': 'left corridor', 'x': -6.75, 'y': 3.25, 'yaw_deg': -90.0},
    {'name': 'back to start', 'x': 0.0, 'y': 0.0, 'yaw_deg': 0.0},
    # Behind the vehicle, in a 2.5 m corridor: a car with a 2.15 m turning radius cannot turn
    # round in it forwards. Nav2 has to reverse (Reeds-Shepp) or go the long way round.
    {'name': 'turn round', 'x': 3.0, 'y': 0.0, 'yaw_deg': 180.0},
]


def _wrap(a):
    return math.atan2(math.sin(a), math.cos(a))


def driven(poses):
    """(metres driven, metres of it in reverse) along truth poses (t, x, y, yaw)."""
    total = back = 0.0
    for (_, x0, y0, yaw0), (_, x1, y1, _) in zip(poses, poses[1:]):
        dx, dy = x1 - x0, y1 - y0
        step = math.hypot(dx, dy)
        total += step
        if dx * math.cos(yaw0) + dy * math.sin(yaw0) < 0:
            back += step
    return total, back


def estimate_errors(pairs):
    """Position errors (m) of the estimate against the truth, from (truth xy, estimate xy) pairs."""
    return [math.dist(t, e) for t, e in pairs]


def leg(goal, status, poses, pairs, footprint, walls, recoveries=0, result_at=None):
    """One goal's record. poses: truth (t, x, y, yaw) during the leg; pairs: (truth xy, est xy).

    result_at: the index in poses at which Nav2 reported the result. The vehicle is still moving
    then, so `stop` (the last pose, after it settles) and the pose at the result can differ.
    """
    out = {'goal': goal['name'], 'target': [goal['x'], goal['y'], goal['yaw_deg']],
           'status': status, 'recoveries': recoveries}
    if len(poses) < 2:
        return out
    t0, t1 = poses[0][0], poses[-1][0]
    _, x, y, yaw = poses[-1]
    dist, back = driven(poses)
    # every 5 cm is enough for the gap, and a 20 Hz log of a 60 s leg is 1200 polygons otherwise
    thin, last = [], None
    for _, px, py, pyaw in poses:
        if last is None or math.dist(last, (px, py)) >= 0.05:
            thin.append((px, py, pyaw))
            last = (px, py)
    gap, where = courselib.clearance(thin, footprint, walls)
    errs = estimate_errors(pairs)
    out.update({
        'time_s': round(t1 - t0, 1),
        'driven_m': round(dist, 2),
        'reversed_m': round(back, 2),
        'stop': [round(x, 3), round(y, 3), round(math.degrees(yaw), 1)],
        'goal_error_m': round(math.hypot(x - goal['x'], y - goal['y']), 3),
        'closest_m': round(min(math.hypot(px - goal['x'], py - goal['y'])
                               for _, px, py, _ in poses), 3),
        'goal_yaw_error_deg': round(abs(math.degrees(_wrap(yaw - math.radians(goal['yaw_deg'])))), 1),
        'min_wall_gap_m': round(gap, 3),
        'tightest_pose': [round(v, 3) for v in where] if where else None,
    })
    if result_at is not None and 0 < result_at <= len(poses):
        _, rx, ry, ryaw = poses[result_at - 1]
        out['at_result'] = {
            'goal_error_m': round(math.hypot(rx - goal['x'], ry - goal['y']), 3),
            'goal_yaw_error_deg': round(abs(math.degrees(
                _wrap(ryaw - math.radians(goal['yaw_deg'])))), 1)}
    if errs:
        out['localization_error_m'] = {'end': round(errs[-1], 3), 'max': round(max(errs), 3)}
    return out


def verdict(legs):
    """(passed, reasons): every goal SUCCEEDED and the footprint never touched a wall."""
    reasons = []
    for g in legs:
        if g['status'] != 'SUCCEEDED':
            reasons.append(f"{g['goal']}: {g['status']}")
        elif g.get('min_wall_gap_m', 0.0) <= 0.0:
            reasons.append(f"{g['goal']}: footprint touched a wall")
    return not reasons, reasons
