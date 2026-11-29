# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""The arithmetic behind sim_vs_real, checked on signals whose answer is known."""

import math

import pytest

from mitt_bench import analysis


def test_circle_fit_recovers_radius_and_centre_from_an_arc():
    # 4 rad of arc, not a whole circle: the twin's full-lock runs are cut short too.
    pts = [(1.0 + 2.15 * math.cos(0.05 * i), -0.5 + 2.15 * math.sin(0.05 * i))
           for i in range(80)]
    xc, yc, r = analysis.fit_circle(pts)
    assert r == pytest.approx(2.15, abs=1e-9)
    assert (xc, yc) == pytest.approx((1.0, -0.5), abs=1e-9)


def test_circle_fit_is_robust_to_centimetre_noise():
    noise = [0.01 * math.sin(7.3 * i) for i in range(200)]
    pts = [((1.3 + n) * math.cos(0.04 * i), (1.3 + n) * math.sin(0.04 * i))
           for i, n in enumerate(noise)]
    assert analysis.fit_circle(pts)[2] == pytest.approx(1.3, abs=0.01)


def test_circle_fit_of_a_straight_line_is_infinite():
    assert math.isinf(analysis.fit_circle([(i, 2.0 * i) for i in range(10)])[2])


def test_circle_fit_needs_three_points():
    with pytest.raises(ValueError):
        analysis.fit_circle([(0.0, 0.0), (1.0, 1.0)])


def _ramp(t, t_move, rate, start, final):
    """Flat at start until t_move, then slews at `rate` (rad/s) to final."""
    if t < t_move:
        return start
    step = rate * (t - t_move)
    return min(final, start + step) if final > start else max(final, start - step)


def test_step_response_latency_and_rate_on_a_known_ramp():
    times = [0.01 * i for i in range(300)]                       # 100 Hz, like joint_states
    values = [_ramp(t, 1.05, 1.0, 0.0, 0.4) for t in times]
    latency, rate = analysis.step_response(times, values, t_cmd=1.0, start=0.0, final=0.4,
                                           move_threshold=math.radians(0.5))
    # moves at 1.05 s, passes 0.5 deg (8.7 mrad) after 8.7 ms: first sample past it is 1.06 s
    assert latency == pytest.approx(0.06, abs=1e-6)
    assert rate == pytest.approx(1.0, rel=1e-6)


def test_step_response_handles_a_falling_step():
    times = [0.01 * i for i in range(300)]
    values = [_ramp(t, 0.52, 0.5, 0.39, -0.39) for t in times]
    latency, rate = analysis.step_response(times, values, t_cmd=0.5, start=0.39, final=-0.39,
                                           move_threshold=math.radians(0.5))
    assert latency == pytest.approx(0.04, abs=0.011)
    assert rate == pytest.approx(0.5, rel=1e-6)


def test_step_response_reports_nothing_when_nothing_moves():
    times = [0.01 * i for i in range(100)]
    assert analysis.step_response(times, [0.2] * 100, 0.3, 0.2, 0.2, 0.01) == (None, None)


def test_equivalent_steer_of_a_parallel_pair_is_that_angle():
    assert analysis.equivalent_steer(0.3, 0.3) == pytest.approx(0.3)
    assert analysis.equivalent_steer(-0.3, -0.3) == pytest.approx(-0.3)


def test_equivalent_steer_of_an_ackermann_pair_lies_between_them():
    # wheelbase 0.535, track 0.37, base_link radius 2.15: inner and outer wheel angles
    inner = math.atan(0.535 / (2.15 - 0.185))
    outer = math.atan(0.535 / (2.15 + 0.185))
    bicycle = analysis.equivalent_steer(inner, outer)
    assert bicycle == pytest.approx(math.atan(0.535 / 2.15), abs=1e-9)


def test_percentile_interpolates():
    assert analysis.percentile([4.0, 1.0, 3.0, 2.0], 50) == pytest.approx(2.5)
    assert analysis.percentile(list(range(1, 21)), 95) == pytest.approx(19.05)
    assert analysis.percentile([7.0], 95) == 7.0


def test_pct_diff_is_against_the_vehicle_and_none_when_unmeasured():
    assert analysis.pct_diff(1.29, 2.15) == pytest.approx(-40.0, abs=0.01)
    assert analysis.pct_diff(1.0, float('nan')) is None
    assert analysis.pct_diff(None, 2.0) is None


URDF = """<robot name="mitt">
  <joint name="front_left_steer_joint" type="revolute">
    <parent link="base_link"/><child link="front_left_steer_link"/>
    <origin rpy="0 0 0" xyz="0.535 0.185 0.102"/>
    <limit effort="50.0" lower="-0.3927" upper="0.3927" velocity="1.0"/>
  </joint>
  <ros2_control name="mitt" type="system">
    <joint name="front_left_steer_joint"><command_interface name="position"/></joint>
  </ros2_control>
</robot>"""


def test_vehicle_geometry_reads_the_steer_joint_not_the_ros2_control_block():
    g = analysis.vehicle_geometry(URDF)
    assert g['wheelbase'] == pytest.approx(0.535)
    assert g['track_width'] == pytest.approx(0.37)
    assert g['wheel_radius'] == pytest.approx(0.102)
    assert g['steer_limit_deg'] == pytest.approx(22.5, abs=0.01)
    assert g['steer_rate_limit'] == pytest.approx(1.0)


def test_vehicle_geometry_names_a_missing_joint():
    with pytest.raises(ValueError, match='front_right_steer_joint'):
        analysis.vehicle_geometry(URDF, 'front_right_steer_joint')
