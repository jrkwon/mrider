"""Nav2 목표 리허설 그림: 저장한 지도 위의 실제 경로·AMCL 경로·목표·멈춘 자리, 그리고 목표까지 남은 거리.

사용법 (저장소 루트에서, ROS 환경 없이 실행 가능):

    python3 docs/03_validation/04_simulation/images/plot_nav2_rehearsal.py \
        docs/03_validation/04_simulation/data/2026-12-07_slam_rehearsal/map.yaml \
        docs/03_validation/04_simulation/data/<날짜>_nav2_rehearsal \
        docs/03_validation/04_simulation/images/nav2_rehearsal.png

첫 인자는 리허설에 쓴 지도, 두 번째는 `ros2 run mitt_bench nav2_rehearsal`의 --out 폴더
(summary.yaml, record/poses.csv). 폴더 안에 하위 폴더(예: tol_0.6, tol_0.25)가 여럿이면 그 각각을
한 줄씩 그린다.
"""

import csv
import os
import sys

import matplotlib

matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
import yaml  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'ros2_ws', 'src', 'mitt_bench'))
from mitt_bench import map_quality as Q  # noqa: E402

plt.rcParams.update({'font.family': 'Noto Sans CJK JP', 'font.weight': 'bold',
                     'axes.labelweight': 'bold', 'axes.titleweight': 'bold', 'text.color': 'black',
                     'axes.labelcolor': 'black', 'xtick.color': 'black', 'ytick.color': 'black',
                     'axes.unicode_minus': False, 'savefig.dpi': 200})

map_yaml, top, out = sys.argv[1:4]
runs = ([top] if os.path.exists(os.path.join(top, 'summary.yaml')) else
        [os.path.join(top, d) for d in sorted(os.listdir(top))
         if os.path.exists(os.path.join(top, d, 'summary.yaml'))])


def _tolerance(run):
    with open(os.path.join(run, 'summary.yaml')) as fh:
        return yaml.safe_load(fh)['goal_checker'].get('xy_goal_tolerance') or 0.0


runs.sort(key=_tolerance, reverse=True)          # the committed setting (largest) first
img, res, ox, oy = Q.load_map(map_yaml)
h, w = img.shape
shade = np.where(Q.occupied(img), 0.0, np.where(img > 250, 1.0, 0.85))

fig, axes = plt.subplots(len(runs), 2, figsize=(14, 5.4 * len(runs)), squeeze=False,
                         gridspec_kw={'width_ratios': [1.55, 1]})
for (ax, bx), run in zip(axes, runs):
    with open(os.path.join(run, 'summary.yaml')) as fh:
        s = yaml.safe_load(fh)
    with open(os.path.join(run, 'record', 'poses.csv')) as fh:
        rows = list(csv.DictReader(fh))
    tol = s['goal_checker'].get('xy_goal_tolerance')
    legs = s['legs']

    ax.imshow(shade, cmap='gray', vmin=0, vmax=1, extent=[ox, ox + w * res, oy, oy + h * res])
    ax.plot([float(r['x']) for r in rows], [float(r['y']) for r in rows], color='#F08C00', lw=2.2,
            label='실제 경로 (Gazebo)')
    est = [r for r in rows if r['slam_x']]
    ax.plot([float(r['slam_x']) for r in est], [float(r['slam_y']) for r in est], color='#0A84C8',
            lw=1.1, ls=(0, (4, 3)), label='AMCL이 추정한 경로')
    for i, g in enumerate(legs, 1):
        gx, gy, _ = g['target']
        ax.add_patch(plt.Circle((gx, gy), tol, fc='#16A34A', alpha=0.15, ec='#16A34A', lw=1.0))
        ax.plot(gx, gy, 'o', color='#16A34A', ms=13, mec='white', mew=1.5, zorder=5)
        ax.text(gx, gy, str(i), color='white', ha='center', va='center', fontsize=9, zorder=6)
        if 'stop' in g:
            ax.plot(g['stop'][0], g['stop'][1], 'X', color='#C00000', ms=9, zorder=6)
    ax.plot([], [], 'o', color='#16A34A', ms=9, label=f'목표 (원 = 허용 오차 {tol:g} m)')
    ax.plot([], [], 'X', color='#C00000', ms=8, label='멈춘 자리')
    ax.set_aspect('equal')
    ax.set_xlabel('x [m]')
    ax.set_ylabel('y [m]')
    ax.set_title(f"허용 오차 {tol:g} m: 목표 {s['goals_succeeded']}/{s['goals_sent']} 도착, "
                 f"벽과 최소 {min(g.get('min_wall_gap_m', 0) for g in legs) * 100:.0f} cm",
                 fontsize=11.5)
    ax.legend(loc='upper center', bbox_to_anchor=(0.5, -0.12), ncol=4, frameon=False,
              prop={'weight': 'bold', 'size': 9.5})

    x = np.arange(len(legs))
    at = [100 * g.get('at_result', {}).get('goal_error_m', np.nan) for g in legs]
    stop = [100 * g.get('goal_error_m', np.nan) for g in legs]
    bx.bar(x - 0.2, at, 0.4, color='#0A84C8', label='도착 판정 순간')
    bx.bar(x + 0.2, stop, 0.4, color='#C00000', label='멈춘 자리')
    bx.axhline(100 * tol, color='black', lw=1.2, ls=(0, (5, 3)), label=f'허용 오차 {tol * 100:.0f} cm')
    bx.set_ylim(0, 100 * tol * 1.3)
    bx.set_xticks(x, [f"{i}\n{'성공' if g['status'] == 'SUCCEEDED' else g['status']}"
                      for i, g in enumerate(legs, 1)])
    bx.set_ylabel('목표까지 거리 [cm]')
    bx.set_xlabel('목표')
    bx.set_title('목표까지 남은 거리 (Gazebo 정답 기준)', fontsize=11.5)
    bx.grid(axis='y', color='#E5E7EB', lw=0.8)
    bx.legend(loc='upper center', bbox_to_anchor=(0.5, -0.2), ncol=3, frameon=False,
              prop={'weight': 'bold', 'size': 9.5})

with open(os.path.join(runs[0], 'summary.yaml')) as fh:
    s0 = yaml.safe_load(fh)
_place = {'loop_course.yaml': '루프 코스, SLAM 리허설 지도',
          'basement_demo.yaml': '지하 데모 장소 트윈, 실차 SLAM 지도'}.get(
    s0.get('course', 'loop_course.yaml'), s0.get('course', ''))
fig.suptitle(f"Nav2 목표 리허설 · {_place} · vehicle {s0['vehicle']} · "
             f"{str(s0['date'])[:10]} · {s0['commit']}", fontsize=12.5)
fig.tight_layout()
fig.savefig(out, bbox_inches='tight', facecolor='white')
print(out)
