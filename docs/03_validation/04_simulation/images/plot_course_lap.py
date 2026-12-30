"""트윈 루프 코스 한 바퀴 그림: 벽, 계획 경로(Nav2 회전반경), 실제로 달린 경로, 벽과 가장 가까웠던 자세.

사용법 (저장소 루트에서, ROS 환경 없이 실행 가능):

    python3 docs/03_validation/04_simulation/images/plot_course_lap.py \
        ros2_ws/src/mitt_sim/config/courses/loop_course.yaml \
        docs/03_validation/04_simulation/data/<날짜>_course_lap \
        docs/03_validation/04_simulation/images/course_lap.png

두 번째 인자는 `ros2 run mitt_bench drive_course`의 out_dir (trajectory.csv, summary.yaml).
"""

import csv
import math
import os
import sys

import matplotlib

matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.patches import Polygon, Rectangle  # noqa: E402
import yaml  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'ros2_ws', 'src', 'mitt_bench'))
from mitt_bench import course as C  # noqa: E402

FONT = 'Noto Sans CJK JP'    # matplotlib이 CJK 폰트를 첫 얼굴 이름으로 등록한다. 한글 글리프는 같다
plt.rcParams.update({'font.family': FONT, 'font.weight': 'bold', 'axes.labelweight': 'bold',
                     'text.color': 'black', 'axes.labelcolor': 'black', 'xtick.color': 'black',
                     'ytick.color': 'black', 'axes.unicode_minus': False, 'savefig.dpi': 200})

course_yaml, lap_dir, out = sys.argv[1:4]
course = C.Course.load(course_yaml)
with open(os.path.join(lap_dir, 'summary.yaml')) as fh:
    s = yaml.safe_load(fh)
with open(os.path.join(lap_dir, 'trajectory.csv')) as fh:
    rows = [(float(r['x']), float(r['y'])) for r in csv.DictReader(fh)]

fig, ax = plt.subplots(figsize=(9.5, 6.4))
for bx, by, sx, sy in course.free_boxes():
    ax.add_patch(Rectangle((bx - sx / 2, by - sy / 2), sx, sy, fc='#F3F4F6', ec='none', zorder=0))
for bx, by, sx, sy in course.walls():
    ax.add_patch(Rectangle((bx - sx / 2, by - sy / 2), sx, sy, fc='#6B7280', ec='none', zorder=1))
plan = course.loop_path(s['planner_radius_m'])
ax.plot([p[0] for p in plan] + [plan[0][0]], [p[1] for p in plan] + [plan[0][1]],
        color='#002060', lw=1.6, ls=(0, (5, 3)), zorder=2,
        label=f"계획 경로: 모서리 반경 {s['planner_radius_m']:.2f} m (Nav2 planner)")
ax.plot([r[0] for r in rows], [r[1] for r in rows], color='#F08C00', lw=2.4, zorder=3,
        label='트윈이 실제로 달린 경로 (Gazebo 정답 위치)')
x0, y0, _ = course.start
ax.plot([x0], [y0], 'o', color='black', ms=7, zorder=4)
ax.annotate('출발', (x0, y0), xytext=(6, 8), textcoords='offset points', fontsize=11)
if s.get('tightest_pose') and s.get('footprint'):
    x, y, yaw = s['tightest_pose']
    c, sn = math.cos(yaw), math.sin(yaw)
    poly = [(x + c * u - sn * v, y + sn * u + c * v) for u, v in s['footprint']]
    ax.add_patch(Polygon(poly, closed=True, fc='none', ec='#C00000', lw=2.0, zorder=5,
                         label=f"벽과 가장 가까운 자세: {s['min_wall_gap_m']:.2f} m"))
ax.set_aspect('equal')
ax.set_xlabel('x [m]')
ax.set_ylabel('y [m]')
ax.grid(color='#E5E7EB', lw=0.8)
ax.set_axisbelow(True)
state = '완주' if s['completed'] else '미완주'
ax.set_title(f"루프 코스 {s['path_length_m']:.1f} m · vehicle {s['vehicle']} · {state} "
             f"{s['sim_time_s']:.0f} s (sim) · 최대 경로 이탈 {s['max_cross_track_m']:.2f} m · "
             f"{s.get('date', '')[:10]} · {s.get('commit') or '커밋 없음'}", fontsize=11)
ax.legend(loc='upper center', bbox_to_anchor=(0.5, -0.12), ncol=1, frameon=False,
          prop={'weight': 'bold', 'size': 10.5})
fig.tight_layout()
fig.savefig(out, bbox_inches='tight', facecolor='white')
print(out)
