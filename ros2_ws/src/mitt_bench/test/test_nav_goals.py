# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""The Nav2 goal arithmetic (mitt_bench/nav_goals.py), and the goals themselves against the course."""

import math
import os

import pytest

from mitt_bench import course as courselib
from mitt_bench import nav_goals

HERE = os.path.dirname(os.path.abspath(__file__))
COURSE = os.path.join(HERE, '..', '..', 'mitt_sim', 'config', 'courses', 'loop_course.yaml')
FOOTPRINT = [(0.76, 0.28), (0.76, -0.28), (-0.23, -0.28), (-0.23, 0.28)]   # vehicle 2
WALLS = [(0.0, 5.0, 20.0, 0.15)]                                         # one wall along y = 5


def _line(x0, x1, yaw, n=101):
    return [(i * 0.1, x0 + (x1 - x0) * i / (n - 1), 0.0, yaw) for i in range(n)]


def test_driven_forward_and_reverse():
    total, back = nav_goals.driven(_line(0.0, 2.0, 0.0))
    assert total == pytest.approx(2.0) and back == pytest.approx(0.0)
    # moving towards -x while facing +x is reversing
    total, back = nav_goals.driven(_line(2.0, 0.0, 0.0))
    assert total == pytest.approx(2.0) and back == pytest.approx(2.0)


def test_leg_measures_the_stop_against_the_goal():
    goal = {'name': 'g', 'x': 2.0, 'y': 0.1, 'yaw_deg': 10.0}
    pairs = [((0.0, 0.0), (0.0, 0.03)), ((2.0, 0.0), (2.04, 0.0))]
    rec = nav_goals.leg(goal, 'SUCCEEDED', _line(0.0, 2.0, 0.0), pairs, FOOTPRINT, WALLS, 1)
    assert rec['goal_error_m'] == pytest.approx(0.1)
    assert rec['goal_yaw_error_deg'] == pytest.approx(10.0)
    assert rec['driven_m'] == pytest.approx(2.0) and rec['reversed_m'] == 0.0
    assert rec['time_s'] == pytest.approx(10.0)
    assert rec['localization_error_m'] == {'end': 0.04, 'max': 0.04}
    # the wall face is at y = 4.925, the footprint's side at y = 0.28
    assert rec['min_wall_gap_m'] == pytest.approx(4.645, abs=1e-3)
    assert rec['recoveries'] == 1
    assert rec['closest_m'] == pytest.approx(0.1)


def test_leg_separates_the_result_from_where_it_stopped():
    """A stateful goal checker latches on xy, then waits for yaw while a car keeps driving."""
    goal = {'name': 'g', 'x': 1.0, 'y': 0.0, 'yaw_deg': 0.0}
    rec = nav_goals.leg(goal, 'SUCCEEDED', _line(0.0, 2.0, 0.0), [], FOOTPRINT, WALLS,
                        result_at=51)                       # pose 51 of 101 is at x = 1.0
    assert rec['at_result']['goal_error_m'] == pytest.approx(0.0)
    assert rec['goal_error_m'] == pytest.approx(1.0)
    assert rec['closest_m'] == pytest.approx(0.0)


def test_leg_without_motion_keeps_the_status():
    rec = nav_goals.leg({'name': 'g', 'x': 0, 'y': 0, 'yaw_deg': 0}, 'REJECTED', [], [],
                        FOOTPRINT, WALLS)
    assert rec['status'] == 'REJECTED' and 'goal_error_m' not in rec


def test_verdict():
    ok = {'goal': 'a', 'status': 'SUCCEEDED', 'min_wall_gap_m': 0.3}
    assert nav_goals.verdict([ok]) == (True, [])
    passed, why = nav_goals.verdict([ok, {'goal': 'b', 'status': 'ABORTED'}])
    assert not passed and why == ['b: ABORTED']
    passed, why = nav_goals.verdict([dict(ok, min_wall_gap_m=0.0)])
    assert not passed and 'touched' in why[0]


@pytest.mark.parametrize('goal', nav_goals.LOOP_GOALS, ids=lambda g: g['name'])
def test_loop_goals_are_drivable_poses(goal):
    """Each goal pose leaves the vehicle's footprint clear of every wall by the course margin."""
    course = courselib.Course.load(COURSE)
    pose = (goal['x'], goal['y'], math.radians(goal['yaw_deg']))
    gap, _ = courselib.clearance([pose], FOOTPRINT, course.walls())
    assert gap >= courselib.CLEARANCE_MARGIN
