# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""The SLAM map checks, on maps whose answer is known: the course's own map, and one shifted."""

import numpy as np
import pytest

from mitt_bench import course as C
from mitt_bench import map_quality as Q

SPEC = {
    'name': 'unit', 'outer': {'x_min': -5.0, 'x_max': 5.0, 'y_min': -1.0, 'y_max': 5.0},
    'corridor_width': 2.0, 'wall_height': 2.0, 'wall_thickness': 0.1,
}


def test_surface_distance_outside_and_inside_a_wall():
    box = [(0.0, 0.0, 2.0, 0.2)]                                  # x -1..1, y -0.1..0.1
    pts = np.array([[0.0, 0.3], [0.0, 0.05], [1.3, 0.1], [0.0, 0.0]])
    d = Q.surface_distance(pts, box)
    assert d == pytest.approx([0.2, 0.05, 0.3, 0.1])


def _write(tmp_path, course, shift=0.0):
    """The course's own map, its pixels moved `shift` metres along +y, as a map_server pair."""
    pgm, meta = course.to_map('m.pgm')
    if shift:
        head, size, maxval, data = pgm.split(b'\n', 3)
        nx, ny = (int(v) for v in size.split())
        img = np.frombuffer(data, np.uint8).reshape(ny, nx)
        k = round(shift / C.MAP_RESOLUTION)
        img = np.roll(img, -k, axis=0)                              # row 0 is the top: up is -rows
        pgm = b'\n'.join([head, size, maxval, img.tobytes()])
    (tmp_path / 'm.pgm').write_bytes(pgm)
    (tmp_path / 'm.yaml').write_text(meta)
    return str(tmp_path / 'm.yaml')


def test_load_map_reads_what_to_map_wrote(tmp_path):
    course = C.Course(SPEC)
    img, res, ox, oy = Q.load_map(_write(tmp_path, course))
    pgm, _ = course.to_map('m.pgm')
    nx, ny = (int(v) for v in pgm.split(b'\n')[1].split())
    assert img.shape == (ny, nx) and res == C.MAP_RESOLUTION
    assert set(np.unique(img)) <= {C.FREE, C.OCCUPIED, C.UNKNOWN}


def test_the_courses_own_map_agrees_within_a_cell(tmp_path, monkeypatch):
    course = C.Course(SPEC)
    monkeypatch.setattr(C.Course, 'load', classmethod(lambda cls, path: course))
    d = Q.wall_agreement(_write(tmp_path, course), 'unused.yaml')
    # cell centres of a wall painted with a half-cell margin sit within a cell of its surface
    assert d.max() <= C.MAP_RESOLUTION + 1e-9


def test_a_map_drawn_10_cm_off_is_caught(tmp_path, monkeypatch):
    course = C.Course(SPEC)
    monkeypatch.setattr(C.Course, 'load', classmethod(lambda cls, path: course))
    d = Q.wall_agreement(_write(tmp_path, course, shift=0.10), 'unused.yaml')
    assert np.percentile(d, 95) > Q.WALL_LIMIT - 0.05 and d.max() > 0.08
