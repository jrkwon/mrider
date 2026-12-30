# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""Odometry drift and heading error on runs whose answer is known, and the paths the gate drives."""

import math

import pytest

from mitt_bench import course as C
from mitt_bench import odometry as O


def test_a_perfect_estimate_has_no_drift_wherever_it_starts():
    truth = [(10 + i * 0.1, 5.0, 0.0) for i in range(201)]                 # 20 m along +x
    estimate = [(0.0, i * 0.1, math.pi / 2) for i in range(201)]            # same run, other frame
    r = O.compare(truth, estimate)
    assert r['distance_m'] == pytest.approx(20.0)
    assert r['position_error_m'] == pytest.approx(0.0, abs=1e-9)
    assert r['drift_pct'] == pytest.approx(0.0, abs=1e-9)
    assert r['heading_error_deg'] == pytest.approx(0.0, abs=1e-9)


def test_wheels_that_read_2_percent_long_drift_2_percent():
    truth = [(i * 0.1, 0.0, 0.0) for i in range(201)]
    estimate = [(i * 0.102, 0.0, 0.0) for i in range(201)]
    assert O.compare(truth, estimate)['drift_pct'] == pytest.approx(2.0)


def test_heading_error_counts_whole_turns():
    # truth turns two full circles; the estimate thinks it turned 5 deg more in all
    n = 720
    truth = [(0.0, 0.0, O._wrap(math.radians(i))) for i in range(n + 1)]
    estimate = [(0.0, 0.0, O._wrap(math.radians(i * 725 / 720))) for i in range(n + 1)]
    assert O.compare(truth, estimate)['heading_error_deg'] == pytest.approx(5.0, abs=1e-6)


def test_figure8_is_closed_and_as_long_as_two_circles():
    path = C.figure8_path(1.0, 2.0, 0.3, 2.26, step=0.01)
    assert C.path_length(path) == pytest.approx(2 * 2 * math.pi * 2.26, rel=1e-4)
    assert path[0][:2] == pytest.approx((1.0, 2.0))
    assert path[-1][:2] == pytest.approx((1.0, 2.0), abs=0.02)                # ends where it began
    # first half turns left (heading rises), second half right
    assert O._wrap(path[10][2] - path[0][2]) > 0
    assert O._wrap(path[len(path) // 2 + 10][2] - path[len(path) // 2][2]) < 0


def test_straight_path_has_the_length_asked():
    path = C.straight_path(0.0, 0.0, math.pi / 4, 20.0)
    assert math.dist(path[0][:2], path[-1][:2]) == pytest.approx(20.0)


def test_a_figure8_hides_a_turn_rate_error_that_max_heading_error_shows():
    # the estimate turns 2 % too fast both ways: the end cancels, the middle does not
    left = [math.radians(i) for i in range(361)]
    yaw_true = left + [left[-1] - math.radians(i) for i in range(1, 361)]
    yaw_est = [a * 1.02 for a in left] + [left[-1] * 1.02 - math.radians(i) * 1.02 for i in range(1, 361)]
    truth = [(0.0, 0.0, O._wrap(a)) for a in yaw_true]
    est = [(0.0, 0.0, O._wrap(a)) for a in yaw_est]
    r = O.compare(truth, est)
    assert r['heading_error_deg'] == pytest.approx(0.0, abs=1e-6)
    assert r['max_heading_error_deg'] == pytest.approx(7.2, abs=1e-6)
