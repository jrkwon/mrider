# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""How far an odometry estimate drifted from the truth over a run.

The odometry gate (docs/design/software.md section 8): translational drift <= 2 % of distance over
a 20 m straight; heading error <= 5 deg after a closed 20 m figure-8.

Each source is compared in its own starting frame: what it says the vehicle did, against what the
vehicle did. Where each one started, and which way it was facing, does not count against it.
"""

import math

DRIFT_LIMIT_PCT = 2.0
HEADING_LIMIT_DEG = 5.0


def _wrap(a):
    return math.atan2(math.sin(a), math.cos(a))


def motion(start, end):
    """(dx, dy, dyaw) of `end` seen from `start`, both (x, y, yaw)."""
    c, s = math.cos(start[2]), math.sin(start[2])
    dx, dy = end[0] - start[0], end[1] - start[1]
    return (c * dx + s * dy, -s * dx + c * dy, _wrap(end[2] - start[2]))


def distance(poses):
    return sum(math.dist(a[:2], b[:2]) for a, b in zip(poses, poses[1:]))


def compare(truth, estimate):
    """Drift of `estimate` against `truth`, two sequences of (x, y, yaw) sampled together.

    position_error_m  end-point error, after the motions are put in their own start frames
    drift_pct         that error as a percentage of the distance truly driven
    heading_error_deg the difference in total heading change at the end, unwrapped
    max_heading_error_deg the largest that difference got along the way
    """
    mt, me = motion(truth[0], truth[-1]), motion(estimate[0], estimate[-1])
    err = math.hypot(me[0] - mt[0], me[1] - mt[1])
    dist = distance(truth)

    # heading change so far, unwrapped, for each; their difference along the way
    gap, worst, end = 0.0, 0.0, 0.0
    for i in range(1, len(truth)):
        gap += _wrap(estimate[i][2] - estimate[i - 1][2]) - _wrap(truth[i][2] - truth[i - 1][2])
        worst = max(worst, abs(gap))
    end = abs(gap)
    return {'distance_m': round(dist, 3), 'position_error_m': round(err, 4),
            'drift_pct': round(100.0 * err / dist, 3) if dist > 0 else None,
            'heading_error_deg': round(math.degrees(end), 3),
            # a figure-8 cancels an error that is the same in both turns; this one does not
            'max_heading_error_deg': round(math.degrees(worst), 3)}
