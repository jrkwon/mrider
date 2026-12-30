"""SLAM 리허설 그림: SLAM 지도와 코스의 실제 벽, 그리고 주행 중 SLAM 위치 오차.

사용법 (저장소 루트에서, ROS 환경 없이 실행 가능):

    python3 docs/03_validation/04_simulation/images/plot_slam_rehearsal.py \
        ros2_ws/src/mitt_sim/config/courses/loop_course.yaml \
        docs/03_validation/04_simulation/data/<날짜>_slam_rehearsal \
        docs/03_validation/04_simulation/images/slam_rehearsal.png

두 번째 인자는 `ros2 run mitt_bench slam_rehearsal`의 --out 폴더 (map.yaml, summary.yaml, record/poses.csv).
"""

import csv
import math
import os
import sys

import matplotlib

matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.patches import Rectangle  # noqa: E402
import numpy as np  # noqa: E402
import yaml  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'ros2_ws', 'src', 'mitt_bench'))
from mitt_bench import course as C  # noqa: E402
from mitt_bench import map_quality as Q  # noqa: E402

plt.rcParams.update({'font.family': 'Noto Sans CJK JP', 'font.weight': 'bold',
                     'axes.labelweight': 'bold', 'axes.titleweight': 'bold', 'text.color': 'black',
                     'axes.labelcolor': 'black', 'xtick.color': 'black', 'ytick.color': 'black',
                     'axes.unicode_minus': False, 'savefig.dpi': 200})

course_yaml, run, out = sys.argv[1:4]
course = C.Course.load(course_yaml)
with open(os.path.join(run, 'summary.yaml')) as fh:
    s = yaml.safe_load(fh)
img, res, ox, oy = Q.load_map(os.path.join(run, 'map.yaml'))
h, w = img.shape
with open(os.path.join(run, 'record', 'poses.csv')) as fh:
    rows = [r for r in csv.DictReader(fh) if r['slam_x']]

fig, (ax, bx) = plt.subplots(1, 2, figsize=(14, 5.6), gridspec_kw={'width_ratios': [1.55, 1]})
shade = np.where(Q.occupied(img), 0.0, np.where(img > 250, 1.0, 0.85))
ax.imshow(shade, cmap='gray', vmin=0, vmax=1, extent=[ox, ox + w * res, oy, oy + h * res])
for cx, cy, sx, sy in course.walls():
    ax.add_patch(Rectangle((cx - sx / 2, cy - sy / 2), sx, sy, fc='none', ec='#C00000', lw=0.8))
ax.plot([float(r['x']) for r in rows], [float(r['y']) for r in rows], color='#F08C00', lw=2.2,
        label='실제 경로 (Gazebo)')
ax.plot([float(r['slam_x']) for r in rows], [float(r['slam_y']) for r in rows], color='#0A84C8',
        lw=1.2, ls=(0, (4, 3)), label='SLAM이 추정한 경로')
ax.plot([], [], color='#C00000', lw=1.5, label='코스의 실제 벽 (윤곽)')
ax.set_aspect('equal')
ax.set_xlabel('x [m]')
ax.set_ylabel('y [m]')
ws = s['wall_to_surface_m']
ax.set_title(f"slam_toolbox 지도 (검정 = 벽): 벽 표면까지 중앙값 {ws['median'] * 100:.1f} cm, "
             f"최대 {ws['max'] * 100:.1f} cm", fontsize=11.5)
ax.legend(loc='upper center', bbox_to_anchor=(0.5, -0.12), ncol=3, frameon=False,
          prop={'weight': 'bold', 'size': 10})

t0 = float(rows[0]['t'])
t = [float(r['t']) - t0 for r in rows]
err = [100 * math.hypot(float(r['slam_x']) - float(r['x']), float(r['slam_y']) - float(r['y']))
       for r in rows]
bx.plot(t, err, color='#0A84C8', lw=1.6)
bx.axhline(10, color='black', lw=1.2, ls=(0, (5, 3)))
bx.text(t[-1], 10.3, '10 cm', ha='right', va='bottom', fontsize=10.5)
bx.set_ylim(0, max(12, 1.1 * max(err)))   # 12 cm unless the run goes past it
bx.set_xlabel('시간 [s] (sim)')
bx.set_ylabel('SLAM 위치 오차 [cm]')
pe = s['slam_pose_error']['position_m']
bx.set_title(f"SLAM 위치 오차: 최대 {pe['max'] * 100:.1f} cm, 끝 {pe['end'] * 100:.1f} cm", fontsize=11.5)
bx.grid(color='#E5E7EB', lw=0.8)
fig.suptitle(f"SLAM 리허설 · 루프 {s['loop_length_m']:.1f} m를 {s['driven_m']:.1f} m 주행 · "
             f"vehicle {s['vehicle']} · {str(s['date'])[:10]} · {s['commit']}", fontsize=12.5)
fig.tight_layout()
fig.savefig(out, bbox_inches='tight', facecolor='white')
print(out)
