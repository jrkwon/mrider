# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""Record a run on the loop course: a side-by-side video and the SLAM pose against ground truth.

SIM ONLY. Left panel: a top-down camera spawned into the twin (invisible, static), with the path the
vehicle really drove. Right panel: /map as SLAM builds it, with the path SLAM thinks it drove. Both
panels use the same world window, so a wall in one sits where it sits in the other.

usage: ros2 run mitt_bench record_course --ros-args -p out_dir:=<dir> [-p speedup:=2.0]
           [-p title:='...'] [-p course:=<course.yaml>] [-p estimate:=SLAM|AMCL]
           [-p goals:='x,y,yaw_deg;...']
Runs until it is stopped (Ctrl-C / SIGINT). Writes <out_dir>/video.mp4 (H.264) and poses.csv
(t, truth x y yaw, slam x y yaw; slam is map -> base_link, whichever node publishes map -> odom).

For Nav2 runs (nav2_rehearsal): `estimate` names what publishes map -> odom in the labels, `goals`
are drawn as numbered markers on both panels, Nav2's global plan (/plan) is drawn on the map, and
a line of text published on /mitt_bench/caption is shown at the top of the video.
"""

import math
import os
import subprocess
import tempfile
import threading

from ament_index_python.packages import get_package_share_directory
import cv2
from nav_msgs.msg import OccupancyGrid, Path
import numpy as np
from rcl_interfaces.msg import ParameterDescriptor
import rclpy
from rclpy.executors import ExternalShutdownException
from rclpy.node import Node
from rclpy.qos import DurabilityPolicy, QoSProfile, ReliabilityPolicy
from std_msgs.msg import String
from tf2_ros import Buffer, TransformListener

from mitt_bench import map_world
from mitt_bench.sim_vs_real import _subscribe_truth

W, H = 960, 640                      # one panel; the video is two of them side by side plus bands
BAND = 48
CAM_TOPIC = '/mitt_bench/overhead_cam'


def _camera_sdf(cx, cy, height, hfov):
    # pitch +90 deg points the camera's x axis down; yaw +90 deg puts image-up along world +y
    return f'''<?xml version="1.0"?>
<sdf version="1.9"><model name="mitt_bench_overhead_cam"><static>true</static>
  <pose>{cx} {cy} {height} 0 1.5708 1.5708</pose>
  <link name="link"><sensor name="cam" type="camera">
    <topic>{CAM_TOPIC}</topic><update_rate>10</update_rate><always_on>1</always_on>
    <camera><horizontal_fov>{hfov}</horizontal_fov>
      <image><width>{W}</width><height>{H}</height><format>R8G8B8</format></image>
      <clip><near>0.1</near><far>60</far></clip></camera>
  </sensor></link></model></sdf>'''


class RecordCourse(Node):

    def __init__(self):
        super().__init__('record_course')

        def p(name, default):
            # dynamic typing: laps:=2 or speedup:=2 must not die for not being written 2.0
            return self.declare_parameter(
                name, default, ParameterDescriptor(dynamic_typing=True)).value

        share = get_package_share_directory('mitt_sim')
        self.course = map_world.load_world(
            p('course', os.path.join(share, 'config', 'courses', 'loop_course.yaml')))
        self.out_dir = p('out_dir', 'course_run')
        self.speedup = float(p('speedup', 2.0))
        self.title = p('title', f'MRider twin - vehicle 2 - slam_toolbox mapping {self.course.name}')
        self.estimate = p('estimate', 'SLAM')
        self.goals = [tuple(float(v) for v in g.split(','))
                      for g in str(p('goals', '')).split(';') if g.strip()]
        os.makedirs(self.out_dir, exist_ok=True)

        # world window: the course's walls plus a margin, at the panel's aspect ratio
        walls = self.course.walls()
        x0 = min(b[0] - b[2] / 2 for b in walls) - 0.4
        x1 = max(b[0] + b[2] / 2 for b in walls) + 0.4
        y0 = min(b[1] - b[3] / 2 for b in walls) - 0.4
        y1 = max(b[1] + b[3] / 2 for b in walls) + 0.4
        span_x = max(x1 - x0, (y1 - y0) * W / H)
        self.cx, self.cy = (x0 + x1) / 2, (y0 + y1) / 2
        self.cam_h = 12.0
        self.hfov = 2 * math.atan(span_x / 2 / self.cam_h)
        self.f = (W / 2) / math.tan(self.hfov / 2)                # px per (m / height)
        self.scale = self.f / self.cam_h                          # px per m on the floor

        self.lock = threading.Lock()
        self.frame = None
        self.truth = []
        world = self.course.name
        self.gz = _subscribe_truth(f'/world/{world}/dynamic_pose/info', 'mitt', self.truth,
                                   self.get_logger(), with_yaw=True)
        self._spawn_camera(world)
        self._subscribe_camera()

        qos = QoSProfile(depth=1, reliability=ReliabilityPolicy.RELIABLE,
                         durability=DurabilityPolicy.TRANSIENT_LOCAL)
        self.map_msg = None
        self.create_subscription(OccupancyGrid, '/map', self._on_map, qos)
        self.plan, self.caption = [], ''
        self.create_subscription(Path, '/plan', self._on_plan, 10)
        self.create_subscription(String, '/mitt_bench/caption', self._on_caption, 10)
        self.tf = Buffer()
        self.tf_listener = TransformListener(self.tf, self)

        self.rows, self.truth_path, self.slam_path = [], [], []
        self.writer = None
        self.t_last_frame = None
        self.create_timer(0.05, self.step)
        self.get_logger().info(f'recording into {self.out_dir} at {self.speedup}x')

    # -- sources ----------------------------------------------------------------------------------
    def _spawn_camera(self, world):
        with tempfile.NamedTemporaryFile('w', suffix='.sdf', delete=False) as fh:
            fh.write(_camera_sdf(self.cx, self.cy, self.cam_h, self.hfov))
            path = fh.name
        r = subprocess.run(['gz', 'service', '-s', f'/world/{world}/create',
                            '--reqtype', 'gz.msgs.EntityFactory', '--reptype', 'gz.msgs.Boolean',
                            '--timeout', '10000', '--req', f'sdf_filename: "{path}"'],
                           capture_output=True, text=True, env=os.environ)
        if 'data: true' not in r.stdout:
            self.get_logger().warning(f'overhead camera not spawned: {r.stdout} {r.stderr}')

    def _subscribe_camera(self):
        from gz.msgs10.image_pb2 import Image

        def on_image(msg):
            img = np.frombuffer(msg.data, np.uint8).reshape(msg.height, msg.width, 3)
            with self.lock:
                self.frame = cv2.cvtColor(img, cv2.COLOR_RGB2BGR)

        self.gz.subscribe(Image, CAM_TOPIC, on_image)

    def _on_map(self, msg):
        with self.lock:
            self.map_msg = msg

    def _on_plan(self, msg):
        with self.lock:
            self.plan = [(q.pose.position.x, q.pose.position.y) for q in msg.poses]

    def _on_caption(self, msg):
        with self.lock:
            self.caption = msg.data

    # -- drawing ----------------------------------------------------------------------------------
    def px(self, x, y):
        return (int(round(W / 2 + (x - self.cx) * self.scale)),
                int(round(H / 2 - (y - self.cy) * self.scale)))

    def _map_panel(self, msg):
        panel = np.full((H, W, 3), 128, np.uint8)
        if msg is None:
            return panel
        g = np.array(msg.data, np.int8).reshape(msg.info.height, msg.info.width)
        img = np.full(g.shape, 128, np.uint8)
        img[g == 0] = 245
        img[g > 50] = 20
        r, o = msg.info.resolution, msg.info.origin.position
        # cell (i, j) of the grid -> panel pixel, by resampling the panel through the inverse map
        u = np.arange(W)
        v = np.arange(H)
        xs = self.cx + (u - W / 2) / self.scale
        ys = self.cy - (v - H / 2) / self.scale
        i = np.floor((xs - o.x) / r).astype(int)
        j = np.floor((ys - o.y) / r).astype(int)
        ok_i = (i >= 0) & (i < g.shape[1])
        ok_j = (j >= 0) & (j < g.shape[0])
        sub = img[np.clip(j, 0, g.shape[0] - 1)][:, np.clip(i, 0, g.shape[1] - 1)]
        mask = ok_j[:, None] & ok_i[None, :]
        panel[mask] = sub[mask][:, None]
        return panel

    def _arrow(self, img, x, y, yaw, colour):
        tip = self.px(x + 0.6 * math.cos(yaw), y + 0.6 * math.sin(yaw))
        l = self.px(x + 0.25 * math.cos(yaw + 2.5), y + 0.25 * math.sin(yaw + 2.5))
        rgt = self.px(x + 0.25 * math.cos(yaw - 2.5), y + 0.25 * math.sin(yaw - 2.5))
        cv2.fillPoly(img, [np.array([tip, l, rgt], np.int32)], colour, cv2.LINE_AA)

    def _goals(self, img):
        for n, (gx, gy, gyaw) in enumerate(self.goals, 1):
            c = self.px(gx, gy)
            cv2.circle(img, c, 15, (0, 200, 0), -1, cv2.LINE_AA)
            cv2.circle(img, c, 15, (255, 255, 255), 2, cv2.LINE_AA)
            h = math.radians(gyaw)
            cv2.line(img, c, self.px(gx + 0.7 * math.cos(h), gy + 0.7 * math.sin(h)),
                     (0, 200, 0), 3, cv2.LINE_AA)
            cv2.putText(img, str(n), (c[0] - 7, c[1] + 7), cv2.FONT_HERSHEY_SIMPLEX, 0.6,
                        (255, 255, 255), 2, cv2.LINE_AA)

    @staticmethod
    def _text(img, s, org, scale=0.7, thick=2):
        cv2.putText(img, s, org, cv2.FONT_HERSHEY_SIMPLEX, scale, (255, 255, 255), thick, cv2.LINE_AA)

    def step(self):
        if not self.truth:
            return
        t, x, y, yaw = self.truth[-1]
        try:
            tr = self.tf.lookup_transform('map', 'base_link', rclpy.time.Time())
            q = tr.transform.rotation
            sx, sy = tr.transform.translation.x, tr.transform.translation.y
            syaw = math.atan2(2 * (q.w * q.z + q.x * q.y), 1 - 2 * (q.y * q.y + q.z * q.z))
        except Exception:                                       # no map frame yet
            sx = sy = syaw = None
        self.rows.append((t, x, y, yaw, sx, sy, syaw))
        if not self.truth_path or math.dist(self.truth_path[-1], (x, y)) > 0.05:
            self.truth_path.append((x, y))
        if sx is not None and (not self.slam_path or math.dist(self.slam_path[-1], (sx, sy)) > 0.05):
            self.slam_path.append((sx, sy))
        # one video frame per 0.1 s of sim time / speedup -> plays speedup x faster at 10 fps
        if self.t_last_frame is not None and t - self.t_last_frame < 0.1 * self.speedup:
            return
        self.t_last_frame = t
        with self.lock:
            cam = None if self.frame is None else self.frame.copy()
            msg = self.map_msg
            plan, caption = list(self.plan), self.caption
        left = cam if cam is not None else np.full((H, W, 3), 60, np.uint8)
        right = self._map_panel(msg)
        if len(self.truth_path) > 1:
            cv2.polylines(left, [np.array([self.px(*q) for q in self.truth_path], np.int32)], False,
                          (0, 170, 255), 3, cv2.LINE_AA)
        if len(plan) > 1:
            cv2.polylines(right, [np.array([self.px(*q) for q in plan], np.int32)], False,
                          (0, 200, 0), 2, cv2.LINE_AA)
        self._goals(left)
        self._goals(right)
        if len(self.slam_path) > 1:
            cv2.polylines(right, [np.array([self.px(*q) for q in self.slam_path], np.int32)], False,
                          (255, 140, 0), 3, cv2.LINE_AA)
        if sx is not None:
            self._arrow(right, sx, sy, syaw, (0, 0, 220))
        frame = np.zeros((H + 2 * BAND, 2 * W, 3), np.uint8)
        frame[BAND:BAND + H, :W] = left
        frame[BAND:BAND + H, W:] = right
        cv2.line(frame, (W, BAND), (W, BAND + H), (255, 255, 255), 2)
        self._text(frame, self.title, (16, 32), 0.8)
        if caption:
            (tw, th), _ = cv2.getTextSize(caption, cv2.FONT_HERSHEY_SIMPLEX, 0.8, 2)
            cv2.rectangle(frame, (8, BAND + 8), (24 + tw, BAND + 24 + th), (0, 0, 0), -1)
            self._text(frame, caption, (16, BAND + 16 + th), 0.8)
        self._text(frame, f'{self.speedup:g}x   sim t = {t - self.rows[0][0]:5.1f} s', (2 * W - 330, 32))
        self._text(frame, 'Gazebo, top view: the path the car really drove', (16, H + BAND + 32))
        err = '' if sx is None else \
            f'   {self.estimate} pose error {math.hypot(sx - x, sy - y) * 100:4.1f} cm'
        if self.estimate == 'SLAM':
            label = 'slam_toolbox map, live: the path SLAM thinks it drove'
        else:
            label = f'saved map, Nav2 plan (green), {self.estimate} path'
        self._text(frame, label + err, (W + 16, H + BAND + 32))
        if self.writer is None:
            path = os.path.join(self.out_dir, 'video.mp4')
            for code in ('avc1', 'mp4v'):
                self.writer = cv2.VideoWriter(path, cv2.VideoWriter_fourcc(*code), 10,
                                              (frame.shape[1], frame.shape[0]))
                if self.writer.isOpened():
                    break
        self.writer.write(frame)

    def close(self):
        if self.writer is not None:
            self.writer.release()
        with open(os.path.join(self.out_dir, 'poses.csv'), 'w') as fh:
            fh.write('t,x,y,yaw,slam_x,slam_y,slam_yaw\n')
            for row in self.rows:
                fh.write(','.join('' if v is None else f'{v:.5f}' for v in row) + '\n')


def main():
    rclpy.init()
    node = RecordCourse()
    try:
        rclpy.spin(node)
    except (KeyboardInterrupt, ExternalShutdownException):
        pass
    finally:
        node.close()
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == '__main__':
    main()
