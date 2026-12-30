# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""How well a SLAM map matches the course, and how well SLAM knew where the vehicle was.

The SLAM gate (docs/design/software.md section 8): slam_toolbox closes a >= 30 m loop, repeated
observations of the same wall agree within 10 cm, and the map loads in Nav2 unedited.

  walls   every occupied cell of the SLAM map, the distance from its centre to the nearest wall
          surface of the course (its YAML: exact, not a rasterised map)
  poses   SLAM's map -> base_link against Gazebo ground truth along the run (poses.csv from
          record_course), and at the end of the run, which is back past the start: the loop

usage: ros2 run mitt_bench map_quality <slam_map.yaml> <course.yaml> [--poses poses.csv]
           [--out summary.yaml]
In the twin the map frame starts at the spawn pose; on the loop course that is the world origin,
so the map and the course share a frame. A course whose start is elsewhere is not handled.
"""

import argparse
import csv
import math
import os
import sys

import numpy as np
import yaml

WALL_LIMIT = 0.10          # m, software.md section 8


def load_map(path):
    """(image as uint8 array with row 0 at the TOP, resolution, origin x, origin y)."""
    with open(path) as fh:
        meta = yaml.safe_load(fh)
    img_path = os.path.join(os.path.dirname(path), meta['image'])
    with open(img_path, 'rb') as fh:
        data = fh.read()
    # PGM P5: magic, width height, maxval, then pixels; header lines may carry comments
    parts, pos = [], 0
    while len(parts) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b'#':
            pos = data.index(b'\n', pos) + 1
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        parts.append(data[pos:end])
        pos = end
    w, h = int(parts[1]), int(parts[2])
    img = np.frombuffer(data[pos + 1:pos + 1 + w * h], np.uint8).reshape(h, w)
    if meta.get('negate', 0):
        img = 255 - img
    return img, float(meta['resolution']), float(meta['origin'][0]), float(meta['origin'][1])


def occupied(img, thresh=0.65):
    return (255 - img.astype(float)) / 255.0 > thresh


def cells_xy(mask, res, ox, oy):
    j, i = np.nonzero(mask)
    h = mask.shape[0]
    return np.c_[ox + (i + 0.5) * res, oy + (h - 1 - j + 0.5) * res]


def surface_distance(points, boxes):
    """Distance from each point to the nearest wall surface: outside a box, to the box; inside,
    to its nearest face. A cell drawn a little inside a wall is as wrong as one drawn outside it."""
    best = np.full(len(points), np.inf)
    px, py = points[:, 0], points[:, 1]
    for bx, by, sx, sy in boxes:
        dx = np.abs(px - bx) - sx / 2
        dy = np.abs(py - by) - sy / 2
        outside = np.hypot(np.maximum(dx, 0), np.maximum(dy, 0))
        inside = -np.maximum(dx, dy)                   # > 0 only when the point is inside
        best = np.minimum(best, np.where((dx < 0) & (dy < 0), inside, outside))
    return best


def wall_agreement(slam_yaml, course_yaml):
    """Distances (m) from each SLAM wall cell centre to the nearest wall surface of the course."""
    from mitt_bench.course import Course

    s_img, s_res, s_ox, s_oy = load_map(slam_yaml)
    walls = cells_xy(occupied(s_img), s_res, s_ox, s_oy)
    return surface_distance(walls, Course.load(course_yaml).walls())


def pose_errors(poses_csv):
    """[(t, distance m, heading deg)] of SLAM against ground truth, where SLAM had a pose."""
    out = []
    with open(poses_csv) as fh:
        for r in csv.DictReader(fh):
            if r['slam_x']:
                dyaw = math.atan2(math.sin(float(r['slam_yaw']) - float(r['yaw'])),
                                  math.cos(float(r['slam_yaw']) - float(r['yaw'])))
                out.append((float(r['t']), math.hypot(float(r['slam_x']) - float(r['x']),
                                                      float(r['slam_y']) - float(r['y'])),
                            math.degrees(abs(dyaw))))
    return out


def summarise(slam_yaml, course_yaml, poses_csv=None):
    d = wall_agreement(slam_yaml, course_yaml)
    s = {
        'slam_wall_cells': int(len(d)),
        'wall_to_surface_m': {'median': round(float(np.median(d)), 3),
                           'p95': round(float(np.percentile(d, 95)), 3),
                           'max': round(float(d.max()), 3)},
        'within_10cm_pct': round(100.0 * float(np.mean(d <= WALL_LIMIT)), 1),
    }
    if poses_csv and os.path.exists(poses_csv):
        e = pose_errors(poses_csv)
        if e:
            s['slam_pose_error'] = {
                'samples': len(e),
                'position_m': {'median': round(float(np.median([x[1] for x in e])), 3),
                               'max': round(max(x[1] for x in e), 3), 'end': round(e[-1][1], 3)},
                'heading_deg': {'median': round(float(np.median([x[2] for x in e])), 2),
                                'max': round(max(x[2] for x in e), 2), 'end': round(e[-1][2], 2)},
            }
    return s


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('slam_map')
    ap.add_argument('course', help='the course YAML the twin ran on: its walls are the truth')
    ap.add_argument('--poses')
    ap.add_argument('--out')
    args = ap.parse_args(argv)
    s = summarise(args.slam_map, args.course, args.poses)
    text = yaml.safe_dump(s, sort_keys=False)
    print(text, end='')
    if args.out:
        with open(args.out, 'w') as fh:
            fh.write(text)
    return 0 if s['wall_to_surface_m']['p95'] <= WALL_LIMIT else 1


if __name__ == '__main__':
    sys.exit(main())
