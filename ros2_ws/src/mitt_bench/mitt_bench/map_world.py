"""A twin world built from a real saved map: the occupied cells become wall boxes.

The loop course (course.py) is drawn from numbers. Once the car has mapped a real place, that map
is the best description of it there is, so this turns the map itself into the twin's world:

    world YAML (mitt_sim/config/courses/<name>.yaml)
        name, map (map_server YAML, relative to the world YAML), start {x, y, yaw},
        wall_height, min_cells
    MapWorld.walls()    occupied cells, merged into axis-aligned boxes (cx, cy, sx, sy) in the
                        map frame - the same interface as course.Course.walls()
    MapWorld.to_sdf()   the Gazebo world, in the map's own coordinates: world frame = map frame,
                        so Gazebo's ground truth can be compared with AMCL directly

load_world(path) returns a MapWorld for a YAML with a `map` key and a course.Course otherwise, so
record_course and nav2_rehearsal take either.

usage: ros2 run mitt_bench make_map_world <world.yaml> --sdf <out.sdf>
"""

import argparse
import os
import sys

import yaml

from mitt_bench import course as courselib


def _read_pgm(path):
    """(width, height, rows) of a binary P5 PGM; rows[0] is the TOP row."""
    with open(path, 'rb') as fh:
        data = fh.read()
    fields, pos = [], 0
    while len(fields) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b'#':
            pos = data.index(b'\n', pos) + 1
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[pos:end])
        pos = end
    if fields[0] != b'P5':
        raise ValueError(f'{path}: only binary PGM (P5) is read')
    w, h, maxval = int(fields[1]), int(fields[2]), int(fields[3])
    if maxval > 255:
        raise ValueError(f'{path}: 16-bit PGM is not read')
    pos += 1
    pix = data[pos:pos + w * h]
    return w, h, [pix[r * w:(r + 1) * w] for r in range(h)]


def occupied_cells(map_yaml):
    """(set of (i, j) occupied cells with j = 0 at the BOTTOM, resolution, origin x, origin y)."""
    with open(map_yaml) as fh:
        meta = yaml.safe_load(fh)
    img = os.path.join(os.path.dirname(os.path.abspath(map_yaml)), meta['image'])
    w, h, rows = _read_pgm(img)
    thresh = float(meta.get('occupied_thresh', 0.65))
    negate = int(meta.get('negate', 0))
    cells = set()
    for r, row in enumerate(rows):
        j = h - 1 - r
        for i, p in enumerate(row):
            occ = p / 255.0 if negate else (255 - p) / 255.0
            if occ > thresh:
                cells.add((i, j))
    ox, oy = float(meta['origin'][0]), float(meta['origin'][1])
    return cells, float(meta['resolution']), ox, oy


def drop_small(cells, min_cells):
    """Remove 8-connected clusters smaller than min_cells (map speckle, stray rays)."""
    if min_cells <= 1:
        return set(cells)
    left, keep = set(cells), set()
    while left:
        seed = left.pop()
        comp, stack = [seed], [seed]
        while stack:
            i, j = stack.pop()
            for di in (-1, 0, 1):
                for dj in (-1, 0, 1):
                    n = (i + di, j + dj)
                    if n in left:
                        left.remove(n)
                        comp.append(n)
                        stack.append(n)
        if len(comp) >= min_cells:
            keep.update(comp)
    return keep


def merge_boxes(cells):
    """Cells -> rectangles (i0, i1, j0, j1), inclusive: row runs, then equal runs stacked up."""
    runs_by_row = {}
    for i, j in sorted(cells, key=lambda c: (c[1], c[0])):
        runs = runs_by_row.setdefault(j, [])
        if runs and runs[-1][1] == i - 1:
            runs[-1][1] = i
        else:
            runs.append([i, i])
    rects, open_ = [], {}
    for j in sorted(runs_by_row):
        now = {}
        for i0, i1 in runs_by_row[j]:
            r = open_.pop((i0, i1), None)
            if r is not None and r[3] == j - 1:
                r[3] = j
            else:
                r = [i0, i1, j, j]
            now[(i0, i1)] = r
        rects.extend(open_.values())
        open_ = now
    rects.extend(open_.values())
    return [tuple(r) for r in rects]


class MapWorld:
    """A twin world whose walls are a saved map's occupied cells."""

    def __init__(self, spec, base_dir='.'):
        self.spec = spec
        self.name = str(spec['name'])
        self.map_yaml = os.path.normpath(os.path.join(base_dir, spec['map']))
        self.height = float(spec.get('wall_height', 2.0))
        self.min_cells = int(spec.get('min_cells', 3))
        start = spec.get('start', {})
        self.start = (float(start.get('x', 0.0)), float(start.get('y', 0.0)),
                      float(start.get('yaw', 0.0)))
        self._walls = None

    @classmethod
    def load(cls, path):
        with open(path) as fh:
            return cls(yaml.safe_load(fh), os.path.dirname(os.path.abspath(path)))

    def walls(self):
        if self._walls is None:
            cells, res, ox, oy = occupied_cells(self.map_yaml)
            cells = drop_small(cells, self.min_cells)
            self._walls = [(ox + (i0 + i1 + 1) * res / 2, oy + (j0 + j1 + 1) * res / 2,
                            (i1 - i0 + 1) * res, (j1 - j0 + 1) * res)
                           for i0, i1, j0, j1 in merge_boxes(cells)]
        return self._walls

    def to_sdf(self, source=''):
        walls = self.walls()
        h = self.height
        f = '{:.3f}'.format
        parts = []
        for k, (bx, by, sx, sy) in enumerate(walls):
            geom = f'<geometry><box><size>{f(sx)} {f(sy)} {f(h)}</size></box></geometry>'
            pose = f'<pose>{f(bx)} {f(by)} {f(h / 2)} 0 0 0</pose>'
            parts.append(f'''
        <collision name="wall_{k}">{pose}{geom}</collision>
        <visual name="wall_{k}">{pose}{geom}
          <material><ambient>0.75 0.75 0.72 1</ambient><diffuse>0.82 0.82 0.78 1</diffuse></material>
        </visual>''')
        xs = [b[0] for b in walls]
        ys = [b[1] for b in walls]
        cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
        return f'''<?xml version="1.0" ?>
<!--
  GENERATED by `ros2 run mitt_bench make_map_world {os.path.basename(source)}` - do not edit by hand.

  "{self.name}": the occupied cells of the saved map {os.path.basename(self.map_yaml)}, merged into
  {len(walls)} wall boxes {f(h)} m high (clusters under {self.min_cells} cells dropped). World frame =
  map frame. Start pose ({f(self.start[0])}, {f(self.start[1])}, yaw {f(self.start[2])}).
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
      <pose>{f(cx)} {f(cy)} 10 0 0 0</pose>
      <diffuse>0.8 0.8 0.8 1</diffuse>
      <specular>0.2 0.2 0.2 1</specular>
      <direction>-0.5 0.2 -0.9</direction>
    </light>

    <model name="ground_plane">
      <static>true</static>
      <link name="floor">
        <collision name="floor">
          <geometry><plane><normal>0 0 1</normal><size>200 200</size></plane></geometry>
        </collision>
        <visual name="floor">
          <geometry><plane><normal>0 0 1</normal><size>200 200</size></plane></geometry>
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


def load_world(path):
    """A MapWorld for a YAML with a `map` key, a course.Course otherwise."""
    with open(path) as fh:
        spec = yaml.safe_load(fh)
    if 'map' in spec:
        return MapWorld(spec, os.path.dirname(os.path.abspath(path)))
    return courselib.Course(spec)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('world', help='world YAML with a `map` key')
    ap.add_argument('--sdf', required=True, help='write the Gazebo world here')
    args = ap.parse_args(argv)
    world = MapWorld.load(args.world)
    with open(args.sdf, 'w') as fh:
        fh.write(world.to_sdf(args.world))
    print(f'{args.sdf}: {len(world.walls())} wall boxes from {world.map_yaml}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
