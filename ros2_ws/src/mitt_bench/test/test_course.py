# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""The loop course: its geometry, the checks that call it drivable, and that the world is current.

The installed course (mitt_sim/config/courses/loop_course.yaml) must close a loop of at least 30 m
(the SLAM gate, software.md section 8) on a path vehicle 2 can drive: corners at its Nav2 planner
radius with its footprint clear of every wall. The committed world and map must be what the
generator makes from the YAML today, so a course changed without regenerating fails here.
"""

import math
import os
import xml.etree.ElementTree as ET

from ament_index_python.packages import get_package_share_directory, PackageNotFoundError
import pytest

from mitt_bench import course as C

SPEC = {
    'name': 'unit', 'outer': {'x_min': -5.0, 'x_max': 5.0, 'y_min': -1.0, 'y_max': 5.0},
    'corridor_width': 2.0, 'wall_height': 2.0, 'wall_thickness': 0.1,
    'start': {'x': 0.0, 'y': 0.0, 'yaw': 0.0},
}


def _course(**extra):
    return C.Course({**SPEC, **extra})


def _share():
    try:
        return get_package_share_directory('mitt_sim')
    except PackageNotFoundError:
        pytest.skip('mitt_sim is not installed')


def _installed(*parts):
    return os.path.join(_share(), *parts)


# -- geometry, on inputs whose answer is known ----------------------------------------------------
def test_distance_between_separated_and_overlapping_shapes():
    square = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
    assert C.poly_box_distance(square, (3.0, 0.5, 1.0, 1.0)) == pytest.approx(1.5)
    assert C.poly_box_distance(square, (1.5, 1.5, 1.0, 1.0)) == 0.0
    diamond = [(0.0, -1.0), (1.0, 0.0), (0.0, 1.0), (-1.0, 0.0)]       # corner nearest the box
    assert C.poly_box_distance(diamond, (2.5, 0.0, 1.0, 4.0)) == pytest.approx(1.0)


def test_loop_path_length_is_the_rectangle_with_rounded_corners():
    course, r = _course(), 1.5
    xl, xr, yb, yt = course.centrelines()
    expected = 2 * (xr - xl) + 2 * (yt - yb) - 8 * r + 2 * math.pi * r
    path = course.loop_path(r, step=0.01)
    assert C.path_length(path) == pytest.approx(expected, rel=1e-4)
    assert path[0][:2] == pytest.approx((0.0, 0.0), abs=0.01)          # it starts at the spawn


def test_a_corner_radius_that_does_not_fit_is_refused():
    with pytest.raises(ValueError, match='does not fit'):
        _course().loop_path(5.0)


def test_an_alcove_opens_the_wall_and_a_pillar_narrows_the_corridor():
    plain = _course()
    holed = _course(alcoves=[{'wall': 'outer_bottom', 'at': 0.0, 'width': 1.0, 'depth': 0.5}])

    def blocked(course, x, y):
        return any(abs(x - bx) <= sx / 2 and abs(y - by) <= sy / 2
                   for bx, by, sx, sy in course.walls())

    assert blocked(plain, 0.0, -1.05) and not blocked(holed, 0.0, -1.05)
    assert blocked(holed, 0.0, -1.55)                                 # the recess has a back wall
    pillar = _course(pillars=[{'wall': 'outer_bottom', 'at': 2.0, 'size': 0.4}])
    assert blocked(pillar, 2.0, -0.7) and not blocked(plain, 2.0, -0.7)


def test_a_misplaced_feature_is_refused():
    with pytest.raises(ValueError, match='unknown wall'):
        _course(pillars=[{'wall': 'roof', 'at': 0.0, 'size': 0.3}])
    with pytest.raises(ValueError, match='does not fit'):
        _course(alcoves=[{'wall': 'inner_bottom', 'at': 2.8, 'width': 1.0, 'depth': 0.3}]).walls()


def test_clearance_finds_the_tight_spot():
    course = _course(pillars=[{'wall': 'outer_bottom', 'at': 0.0, 'size': 0.4}])
    footprint = [(0.5, 0.25), (0.5, -0.25), (-0.2, -0.25), (-0.2, 0.25)]
    path = [(x / 10, 0.0, 0.0) for x in range(-10, 11)]
    gap, where = C.clearance(path, footprint, course.walls())
    assert gap == pytest.approx(1.0 - 0.4 - 0.25)                     # pillar face to the body side
    assert where[1] == 0.0


def test_map_marks_walls_occupied_the_corridor_free_and_the_block_unknown():
    course = _course()
    pgm, meta = course.to_map('m.pgm')
    _, size, _, data = pgm.split(b'\n', 3)                             # P5, size, maxval, pixels
    nx, ny = (int(v) for v in size.split())
    origin = [float(v) for v in meta.split('origin: [')[1].split(']')[0].split(',')[:2]]

    def cell(x, y):
        i = int((x - origin[0]) / C.MAP_RESOLUTION)
        j = int((y - origin[1]) / C.MAP_RESOLUTION)
        return data[(ny - 1 - j) * nx + i]

    assert cell(0.0, -1.05) == C.OCCUPIED                              # inside the bottom wall
    assert cell(0.0, 0.0) == C.FREE                                    # corridor centreline
    assert cell(0.0, 2.0) == C.UNKNOWN                                 # inside the block


# -- the installed course -----------------------------------------------------------------------
def test_installed_course_closes_a_30_m_loop_vehicle_2_can_drive():
    course = C.Course.load(_installed('config', 'courses', 'loop_course.yaml'))
    r = C.check(course, 2)
    assert r['loop_length'] >= C.MIN_LOOP, f"loop {r['loop_length']:.1f} m is under the 30 m gate"
    assert r['clearance'] >= C.CLEARANCE_MARGIN, \
        f"footprint comes within {r['clearance']:.2f} m of a wall at {r['tightest_pose']}"


@pytest.mark.parametrize('name', ['loop_course', 'test_track'])
def test_installed_world_and_map_are_generated_from_the_course_as_it_is(name):
    yaml_path = _installed('config', 'courses', f'{name}.yaml')
    course = C.Course.load(yaml_path)
    with open(_installed('worlds', f'{name}.sdf')) as fh:
        assert fh.read() == course.to_sdf(yaml_path), \
            f'{name}.sdf is stale: regenerate it with `ros2 run mitt_bench make_course`'
    pgm, meta = course.to_map(f'{name}_map.pgm')
    with open(_installed('config', 'courses', f'{name}_map.pgm'), 'rb') as fh:
        assert fh.read() == pgm, f'{name}_map.pgm is stale: regenerate it'
    with open(_installed('config', 'courses', f'{name}_map.yaml')) as fh:
        assert fh.read() == meta, f'{name}_map.yaml is stale: regenerate it'


def test_test_track_has_the_20_m_straight_and_a_figure8_vehicle_2_can_drive():
    course = C.Course.load(_installed('config', 'courses', 'test_track.yaml'))
    footprint, radius = C.vehicle_numbers(2)
    walls = course.walls()
    straight = C.straight_path(-13.0, -0.75, 0.0, 23.0)            # 20 m and the run-out
    figure8 = C.figure8_path(0.0, -0.75, math.pi / 2, radius)        # odometry_rehearsal's spawns
    for path in (straight, figure8):
        gap, where = C.clearance(path, footprint, walls)
        assert gap >= C.CLEARANCE_MARGIN, f'footprint {gap:.2f} m from a wall at {where}'


def test_installed_world_has_what_the_twin_needs():
    root = ET.parse(_installed('worlds', 'loop_course.sdf')).getroot()
    world = root.find('world')
    assert world.get('name') == 'loop_course'                          # names the ground truth topic
    plugins = {p.get('name') for p in world.findall('plugin')}
    assert 'gz::sim::systems::Sensors' in plugins                      # renders the LiDAR
    assert 'gz::sim::systems::Imu' in plugins
    assert world.find("model[@name='ground_plane']") is not None
