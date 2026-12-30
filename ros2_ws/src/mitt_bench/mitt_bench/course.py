# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""A parametric loop course for the twin: one YAML, and everything else derived from it.

The course is a corridor ring - a hallway around a block - because a car that cannot turn on the
spot (vehicle 2 needs 2.15 m of radius) can only close a loop by driving round one. The software
acceptance gate asks for a closed hallway loop of at least 30 m (docs/design/software.md section 8).

    Course.walls()        axis-aligned boxes (cx, cy, sx, sy) in metres: the ONE geometry that the
                          world, the map and every check below are made from
    Course.loop_path(r)   the centreline loop, quarter-circle corners of radius r, as poses
    clearance(...)        the smallest gap between a footprint driven along a path and any wall
    Course.to_sdf()       the Gazebo world: walls, floor, light, the systems the sensors need
    Course.to_map()       an occupancy grid of the same walls, PGM + map_server YAML

usage: ros2 run mitt_bench make_course <course.yaml> [--sdf out.sdf] [--map out_prefix]
                                       [--vehicle N]
"""

import argparse
import math
import os
import sys

import yaml

# Which coordinate a wall's face sits on, the axis it runs along, and the side its material is on
# (+1: towards +x/+y). Inner walls face the corridor from the block, so their material is inward.
SIDES = {
    'outer_bottom': ('x', 'y_min', -1),
    'outer_top': ('x', 'y_max', +1),
    'outer_left': ('y', 'x_min', -1),
    'outer_right': ('y', 'x_max', +1),
    'inner_bottom': ('x', 'iy_min', +1),
    'inner_top': ('x', 'iy_max', -1),
    'inner_left': ('y', 'ix_min', +1),
    'inner_right': ('y', 'ix_max', -1),
}
MAP_RESOLUTION = 0.05          # m per cell, fixed by docs/build/08-autonomous.md section 8.2
FREE, OCCUPIED, UNKNOWN = 254, 0, 205
CLEARANCE_MARGIN = 0.10        # m between the footprint and a wall that a drivable course keeps
MIN_LOOP = 30.0                # m, the SLAM gate's loop (software.md section 8)


def _box(axis, along, across):
    """(cx, cy, sx, sy) of the box spanning `along` on `axis` and `across` on the other one."""
    (u0, u1), (v0, v1) = sorted(along), sorted(across)
    if axis == 'x':
        return ((u0 + u1) / 2, (v0 + v1) / 2, u1 - u0, v1 - v0)
    return ((v0 + v1) / 2, (u0 + u1) / 2, v1 - v0, u1 - u0)


class Course:
    """A corridor ring read from a course YAML (see mitt_sim/config/courses/loop_course.yaml)."""

    def __init__(self, spec):
        self.spec = spec
        self.name = str(spec['name'])
        o = spec['outer']
        self.x_min, self.x_max = float(o['x_min']), float(o['x_max'])
        self.y_min, self.y_max = float(o['y_min']), float(o['y_max'])
        self.width = float(spec['corridor_width'])
        self.height = float(spec.get('wall_height', 2.0))
        self.thick = float(spec.get('wall_thickness', 0.15))
        start = spec.get('start', {})
        self.start = (float(start.get('x', 0.0)), float(start.get('y', 0.0)),
                      float(start.get('yaw', 0.0)))
        self.alcoves = list(spec.get('alcoves') or [])
        self.pillars = list(spec.get('pillars') or [])
        w = self.width
        self.ix_min, self.ix_max = self.x_min + w, self.x_max - w
        self.iy_min, self.iy_max = self.y_min + w, self.y_max - w
        if not (w > 0 and self.ix_max - self.ix_min > 0 and self.iy_max - self.iy_min > 0):
            raise ValueError('corridor_width leaves no block inside the outer walls')
        for item in self.alcoves + self.pillars:
            if item.get('wall') not in SIDES:
                raise ValueError(f"unknown wall {item.get('wall')!r}; one of {', '.join(SIDES)}")

    @classmethod
    def load(cls, path):
        with open(path) as fh:
            return cls(yaml.safe_load(fh))

    # -- geometry ---------------------------------------------------------------------------------
    def _face(self, side):
        """(axis, fixed coordinate, material direction, face interval along the axis)."""
        axis, key, n = SIDES[side]
        c = getattr(self, key)
        t = self.thick
        if side in ('outer_bottom', 'outer_top'):
            span = (self.x_min - t, self.x_max + t)     # these two close the outer corners
        elif side in ('outer_left', 'outer_right'):
            span = (self.y_min, self.y_max)
        elif axis == 'x':
            span = (self.ix_min, self.ix_max)
        else:
            span = (self.iy_min, self.iy_max)
        return axis, c, n, span

    def walls(self):
        """Every wall, recess and pillar as an axis-aligned box (cx, cy, sx, sy)."""
        t = self.thick
        boxes = []
        for side in SIDES:
            axis, c, n, (a0, a1) = self._face(side)
            gaps = []
            for al in (a for a in self.alcoves if a['wall'] == side):
                s, half, d = float(al['at']), float(al['width']) / 2, float(al['depth'])
                if not (a0 + t <= s - half and s + half <= a1 - t and d > 0):
                    raise ValueError(f'alcove at {s} does not fit on {side} ({a0:.2f}..{a1:.2f})')
                gaps.append((s - half, s + half))
                boxes.append(_box(axis, (s - half - t, s + half + t), (c + n * d, c + n * (d + t))))
                boxes.append(_box(axis, (s - half - t, s - half), (c, c + n * (d + t))))
                boxes.append(_box(axis, (s + half, s + half + t), (c, c + n * (d + t))))
            u = a0
            for g0, g1 in sorted(gaps):
                if g0 - u > 1e-9:
                    boxes.append(_box(axis, (u, g0), (c, c + n * t)))
                u = g1
            if a1 - u > 1e-9:
                boxes.append(_box(axis, (u, a1), (c, c + n * t)))
            for p in (p for p in self.pillars if p['wall'] == side):
                s, size = float(p['at']), float(p['size'])
                if not (a0 <= s - size / 2 and s + size / 2 <= a1):
                    raise ValueError(f'pillar at {s} does not fit on {side}')
                boxes.append(_box(axis, (s - size / 2, s + size / 2), (c - n * size, c)))
        return boxes

    def free_boxes(self):
        """Floor a vehicle may be on: the corridor ring as four boxes, plus each recess."""
        w = self.width
        x0, x1, y0, y1 = self.x_min, self.x_max, self.y_min, self.y_max
        free = [((x0 + x1) / 2, y0 + w / 2, x1 - x0, w), ((x0 + x1) / 2, y1 - w / 2, x1 - x0, w),
                (x0 + w / 2, (y0 + y1) / 2, w, y1 - y0), (x1 - w / 2, (y0 + y1) / 2, w, y1 - y0)]
        for al in self.alcoves:
            axis, c, n, _ = self._face(al['wall'])
            s, half, d = float(al['at']), float(al['width']) / 2, float(al['depth'])
            free.append(_box(axis, (s - half, s + half), (c, c + n * d)))
        return free

    def centrelines(self):
        """(x_left, x_right, y_bottom, y_top) of the corridor centrelines."""
        w = self.width
        return (self.x_min + w / 2, self.x_max - w / 2, self.y_min + w / 2, self.y_max - w / 2)

    def loop_path(self, radius, step=0.05):
        """The counter-clockwise centreline loop with corners of `radius`, as [(x, y, yaw)].

        Starts at the pose nearest to the course's start pose, so index 0 is where the twin spawns.
        """
        xl, xr, yb, yt = self.centrelines()
        r = float(radius)
        if not (0 < r <= min(xr - xl, yt - yb) / 2):
            raise ValueError(f'corner radius {r} does not fit the centreline loop')
        segs = [('line', (xl + r, yb), (xr - r, yb)),
                ('arc', (xr - r, yb + r), -math.pi / 2),
                ('line', (xr, yb + r), (xr, yt - r)),
                ('arc', (xr - r, yt - r), 0.0),
                ('line', (xr - r, yt), (xl + r, yt)),
                ('arc', (xl + r, yt - r), math.pi / 2),
                ('line', (xl, yt - r), (xl, yb + r)),
                ('arc', (xl + r, yb + r), math.pi)]
        poses = []
        for kind, a, b in segs:
            if kind == 'line':
                length = math.dist(a, b)
                yaw = math.atan2(b[1] - a[1], b[0] - a[0])
                k = max(1, round(length / step))
                poses += [(a[0] + (b[0] - a[0]) * i / k, a[1] + (b[1] - a[1]) * i / k, yaw)
                          for i in range(k)]
            else:
                k = max(1, round(r * math.pi / 2 / step))
                for i in range(k):
                    th = b + math.pi / 2 * i / k
                    poses.append((a[0] + r * math.cos(th), a[1] + r * math.sin(th),
                                  th + math.pi / 2))
        sx, sy, _ = self.start
        i0 = min(range(len(poses)), key=lambda i: (poses[i][0] - sx) ** 2 + (poses[i][1] - sy) ** 2)
        return poses[i0:] + poses[:i0]

    # -- outputs ----------------------------------------------------------------------------------
    def to_sdf(self, source=''):
        walls = self.walls()
        h = self.height
        f = '{:.3f}'.format
        lights = []
        xl, xr, yb, yt = self.centrelines()
        for i, (lx, ly) in enumerate(((xl, yb), (xr, yb), (xr, yt), (xl, yt))):
            lights.append(f'''
    <light type="point" name="corridor_light_{i}">
      <pose>{f(lx)} {f(ly)} {f(h + 0.5)} 0 0 0</pose>
      <diffuse>0.7 0.7 0.7 1</diffuse>
      <specular>0.1 0.1 0.1 1</specular>
      <attenuation><range>25</range><constant>0.4</constant><linear>0.02</linear><quadratic>0.002</quadratic></attenuation>
      <cast_shadows>false</cast_shadows>
    </light>''')
        parts = []
        for i, (bx, by, sx, sy) in enumerate(walls):
            geom = f'<geometry><box><size>{f(sx)} {f(sy)} {f(h)}</size></box></geometry>'
            pose = f'<pose>{f(bx)} {f(by)} {f(h / 2)} 0 0 0</pose>'
            parts.append(f'''
        <collision name="wall_{i}">{pose}{geom}</collision>
        <visual name="wall_{i}">{pose}{geom}
          <material><ambient>0.75 0.75 0.72 1</ambient><diffuse>0.82 0.82 0.78 1</diffuse></material>
        </visual>''')
        o = self.spec['outer']
        return f'''<?xml version="1.0" ?>
<!--
  GENERATED by `ros2 run mitt_bench make_course {os.path.basename(source)}` - do not edit by hand:
  change the course YAML and regenerate. mitt_bench's tests fail while this file is out of date.

  "{self.name}": a corridor ring {f(self.x_max - self.x_min)} m x {f(self.y_max - self.y_min)} m,
  corridor {f(self.width)} m wide, walls {f(h)} m high, {len(walls)} wall boxes.
  The layout is ARBITRARY until the real test hallway is chosen; then its measured numbers go
  into the YAML. Outer walls' inner faces: x {f(o['x_min'])}..{f(o['x_max'])},
  y {f(o['y_min'])}..{f(o['y_max'])}. The start pose is sim.launch.py's default x/y/yaw.
  Ground truth: gz topic /world/{self.name}/dynamic_pose/info (model "mitt").
-->
<sdf version="1.9">
  <world name="{self.name}">

    <physics name="1ms" type="ignored">
      <max_step_size>0.001</max_step_size>
      <real_time_factor>1.0</real_time_factor>
    </physics>

    <plugin filename="gz-sim-physics-system" name="gz::sim::systems::Physics"/>
    <plugin filename="gz-sim-user-commands-system" name="gz::sim::systems::UserCommands"/>
    <plugin filename="gz-sim-scene-broadcaster-system" name="gz::sim::systems::SceneBroadcaster"/>
    <plugin filename="gz-sim-contact-system" name="gz::sim::systems::Contact"/>
    <!-- Sensors system renders the gpu_lidar and camera declared in the URDF. -->
    <plugin filename="gz-sim-sensors-system" name="gz::sim::systems::Sensors">
      <render_engine>ogre2</render_engine>
    </plugin>
    <plugin filename="gz-sim-imu-system" name="gz::sim::systems::Imu"/>

    <gravity>0 0 -9.8</gravity>

    <scene>
      <ambient>0.6 0.6 0.6 1</ambient>
      <background>0.8 0.85 0.9 1</background>
      <grid>false</grid>
      <shadows>false</shadows>
    </scene>

    <light type="directional" name="sun">
      <cast_shadows>false</cast_shadows>
      <pose>0 0 10 0 0 0</pose>
      <diffuse>0.8 0.8 0.8 1</diffuse>
      <specular>0.2 0.2 0.2 1</specular>
      <direction>-0.5 0.2 -0.9</direction>
    </light>
{''.join(lights)}

    <model name="ground_plane">
      <static>true</static>
      <link name="floor">
        <collision name="floor">
          <geometry><plane><normal>0 0 1</normal><size>100 100</size></plane></geometry>
        </collision>
        <visual name="floor">
          <geometry><plane><normal>0 0 1</normal><size>100 100</size></plane></geometry>
          <material><ambient>0.35 0.35 0.38 1</ambient><diffuse>0.45 0.45 0.48 1</diffuse></material>
        </visual>
      </link>
    </model>

    <model name="course">
      <static>true</static>
      <pose>0 0 0 0 0 0</pose>
      <link name="walls">{''.join(parts)}
      </link>
    </model>

  </world>
</sdf>
'''

    def to_map(self, image_name, resolution=MAP_RESOLUTION, pad=0.5):
        """(pgm bytes, map_server YAML text) of the walls: occupied, corridor free, rest unknown."""
        walls, free = self.walls(), self.free_boxes()
        xs = [b[0] - b[2] / 2 for b in walls] + [b[0] + b[2] / 2 for b in walls]
        ys = [b[1] - b[3] / 2 for b in walls] + [b[1] + b[3] / 2 for b in walls]
        x0 = math.floor((min(xs) - pad) / resolution) * resolution
        y0 = math.floor((min(ys) - pad) / resolution) * resolution
        nx = int(math.ceil((max(xs) + pad - x0) / resolution))
        ny = int(math.ceil((max(ys) + pad - y0) / resolution))
        grid = [bytearray([UNKNOWN]) * nx for _ in range(ny)]   # grid[j][i], j = 0 at the bottom

        def paint(boxes, value, grow):
            """Every cell whose centre lies in a box grown by `grow`."""
            for bx, by, sx, sy in boxes:
                i0 = math.ceil((bx - sx / 2 - grow - x0) / resolution - 0.5 - 1e-9)
                i1 = math.floor((bx + sx / 2 + grow - x0) / resolution - 0.5 + 1e-9)
                j0 = math.ceil((by - sy / 2 - grow - y0) / resolution - 0.5 - 1e-9)
                j1 = math.floor((by + sy / 2 + grow - y0) / resolution - 0.5 + 1e-9)
                for j in range(max(j0, 0), min(j1, ny - 1) + 1):
                    for i in range(max(i0, 0), min(i1, nx - 1) + 1):
                        grid[j][i] = value

        paint(free, FREE, 0.0)
        paint(walls, OCCUPIED, resolution / 2)       # any cell a wall reaches into is occupied
        pgm = f'P5\n{nx} {ny}\n255\n'.encode() + b''.join(bytes(r) for r in reversed(grid))
        meta = (f'image: {image_name}\nmode: trinary\nresolution: {resolution}\n'
                f'origin: [{x0:.3f}, {y0:.3f}, 0.0]\nnegate: 0\noccupied_thresh: 0.65\n'
                f'free_thresh: 0.25\n')
        return pgm, meta


# -- footprint clearance ------------------------------------------------------------------------
def _poly(footprint, pose):
    x, y, yaw = pose
    c, s = math.cos(yaw), math.sin(yaw)
    return [(x + c * px - s * py, y + s * px + c * py) for px, py in footprint]


def _seg_dist(p, a, b):
    ax, ay = a
    dx, dy = b[0] - ax, b[1] - ay
    t = 0.0 if dx == dy == 0 else max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy)
                                             / (dx * dx + dy * dy)))
    return math.hypot(p[0] - ax - t * dx, p[1] - ay - t * dy)


def poly_box_distance(poly, box):
    """Distance between a convex polygon and an axis-aligned box; 0 when they touch or overlap."""
    bx, by, sx, sy = box
    x0, x1, y0, y1 = bx - sx / 2, bx + sx / 2, by - sy / 2, by + sy / 2
    corners = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    axes = [(1.0, 0.0), (0.0, 1.0)]
    for i in range(len(poly)):
        (ax, ay), (cx, cy) = poly[i], poly[(i + 1) % len(poly)]
        axes.append((ay - cy, cx - ax))
    separated = False
    for nx, ny in axes:
        p = [nx * u + ny * v for u, v in poly]
        q = [nx * u + ny * v for u, v in corners]
        if max(p) < min(q) or max(q) < min(p):
            separated = True
            break
    if not separated:
        return 0.0
    best = min(math.hypot(max(x0 - u, 0.0, u - x1), max(y0 - v, 0.0, v - y1)) for u, v in poly)
    for c in corners:
        for i in range(len(poly)):
            best = min(best, _seg_dist(c, poly[i], poly[(i + 1) % len(poly)]))
    return best


def clearance(path, footprint, boxes):
    """(smallest footprint-to-wall gap along the path, the pose where it occurs)."""
    best, where = math.inf, None
    for pose in path:
        poly = _poly(footprint, pose)
        px = [u for u, _ in poly]
        py = [v for _, v in poly]
        for box in boxes:
            bx, by, sx, sy = box
            gap = max(bx - sx / 2 - max(px), min(px) - bx - sx / 2,
                      by - sy / 2 - max(py), min(py) - by - sy / 2, 0.0)
            if gap >= best:
                continue                              # the boxes' extents already rule it out
            d = poly_box_distance(poly, box)
            if d < best:
                best, where = d, pose
    return best, where


def path_length(path):
    return sum(math.dist(path[i][:2], path[(i + 1) % len(path)][:2]) for i in range(len(path)))


def straight_path(x0, y0, yaw0, length, step=0.05):
    """A straight line of `length` from a pose, along its heading, as [(x, y, yaw)]."""
    k = max(1, round(length / step))
    c, sn = math.cos(yaw0), math.sin(yaw0)
    return [(x0 + c * length * i / k, y0 + sn * length * i / k, yaw0) for i in range(k + 1)]


def figure8_path(x0, y0, yaw0, radius, step=0.05):
    """A closed figure-8 through a pose: a full left circle, then a full right circle.

    Both circles touch at the pose, tangent to its heading, so the run ends where and how it began.
    """
    out = []
    for side in (+1, -1):                          # +1 left (counter-clockwise), -1 right
        cx = x0 - side * radius * math.sin(yaw0)
        cy = y0 + side * radius * math.cos(yaw0)
        a0 = math.atan2(y0 - cy, x0 - cx)
        k = max(1, round(2 * math.pi * radius / step))
        for i in range(k):
            a = a0 + side * 2 * math.pi * i / k
            out.append((cx + radius * math.cos(a), cy + radius * math.sin(a),
                        _wrap(a + side * math.pi / 2)))
    return out


def _wrap(a):
    return math.atan2(math.sin(a), math.cos(a))


def vehicle_numbers(vehicle):
    """(footprint corners, Nav2 planner radius) of vehicle N, from mitt_description's own code."""
    from ament_index_python.packages import get_package_share_directory

    share = get_package_share_directory('mitt_description')
    sys.path.insert(0, os.path.join(share, 'config'))
    import vehicle_config as vc

    dims = {**vc._estimates(share), **vc.load_overlay(share, vehicle)}
    front, rear, half = vc._outline(dims)
    corners = [(front, half), (front, -half), (rear, -half), (rear, half)]
    return corners, vc.planner_radius(float(dims['min_turning_radius']))


def check(course, vehicle):
    """Loop length and footprint clearance of `vehicle` on the course, at its Nav2 planner radius."""
    footprint, radius = vehicle_numbers(vehicle)
    path = course.loop_path(radius)
    gap, where = clearance(path, footprint, course.walls())
    return {'vehicle': vehicle, 'planner_radius': radius, 'loop_length': path_length(path),
            'clearance': gap, 'tightest_pose': where}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('course', help='course YAML')
    ap.add_argument('--sdf', help='write the Gazebo world here')
    ap.add_argument('--map', help='write <prefix>.pgm and <prefix>.yaml, the ground-truth map')
    ap.add_argument('--vehicle', type=int, default=2, help='check the course for this vehicle')
    args = ap.parse_args(argv)

    course = Course.load(args.course)
    if args.sdf:
        with open(args.sdf, 'w') as fh:
            fh.write(course.to_sdf(args.course))
        print(f'wrote {args.sdf}: {len(course.walls())} wall boxes')
    if args.map:
        pgm, meta = course.to_map(os.path.basename(args.map) + '.pgm')
        with open(args.map + '.pgm', 'wb') as fh:
            fh.write(pgm)
        with open(args.map + '.yaml', 'w') as fh:
            fh.write(meta)
        print(f'wrote {args.map}.pgm/.yaml')
    r = check(course, args.vehicle)
    ok = r['loop_length'] >= MIN_LOOP and r['clearance'] >= CLEARANCE_MARGIN
    x, y, yaw = r['tightest_pose']
    print(f"vehicle {r['vehicle']}: planner radius {r['planner_radius']:.2f} m, "
          f"loop {r['loop_length']:.1f} m (gate >= {MIN_LOOP:.0f}), "
          f"tightest wall gap {r['clearance']:.2f} m at ({x:.2f}, {y:.2f}, "
          f"{math.degrees(yaw):.0f} deg) (keep >= {CLEARANCE_MARGIN:.2f}) - "
          f"{'drivable' if ok else 'NOT drivable as laid out'}")
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
