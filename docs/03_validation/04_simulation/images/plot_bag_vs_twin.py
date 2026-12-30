"""Real car vs twin on the same map, same start, same goals (vehicle 2, basement, 2026-12-20).

Usage: python3 plot_bag_vs_twin.py <map.yaml> <out.png> <label> <real dir> <twin dir> [<label> <real dir> <twin dir> ...]
  real dir: from bag_real_path.py (path.csv, goals.csv, summary.yaml)
  twin dir: from nav2_rehearsal (record/poses.csv, summary.yaml)
"""
import csv
import math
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

plt.rcParams['font.family'] = 'Noto Sans CJK JP'
REAL, TWIN = '#D9822B', '#1F5FA8'

map_yaml, out = sys.argv[1], sys.argv[2]
cases = [sys.argv[i:i + 3] for i in range(3, len(sys.argv), 3)]
img, res, ox, oy = Q.load_map(map_yaml)
h, w = img.shape
shade = np.where(Q.occupied(img), 0.0, np.where(img > 250, 1.0, 0.85))

fig, axes = plt.subplots(len(cases), 1, figsize=(13, 5.2 * len(cases)), squeeze=False)
for ax, (label, real_dir, twin_dir) in zip(axes[:, 0], cases):
    ax.imshow(shade, cmap='gray', vmin=0, vmax=1, extent=[ox, ox + w * res, oy, oy + h * res])
    real = list(csv.DictReader(open(os.path.join(real_dir, 'path.csv'))))
    rs = yaml.safe_load(open(os.path.join(real_dir, 'summary.yaml')))
    ts = yaml.safe_load(open(os.path.join(twin_dir, 'summary.yaml')))
    twin = [r for r in csv.DictReader(open(os.path.join(twin_dir, 'record', 'poses.csv')))]
    t_first = float(rs['legs'][0]['sent_s'])
    rx = [float(r['x']) for r in real if float(r['t']) >= t_first - 1 and int(r['mode']) == 2]
    ry = [float(r['y']) for r in real if float(r['t']) >= t_first - 1 and int(r['mode']) == 2]
    ax.plot(rx, ry, color=REAL, lw=2.4, label='실차 (AMCL + EKF, bag)')
    ax.plot([float(r['x']) for r in twin], [float(r['y']) for r in twin], color=TWIN, lw=1.8, ls=(0, (5, 2)),
            label='트윈 (Gazebo 정답)')
    lines = []
    for i, (rl, tl) in enumerate(zip(rs['legs'], ts['legs']), 1):
        gx, gy, gyaw = rl['goal']
        ax.add_patch(plt.Circle((gx, gy), 0.6, color='#2E9E4F', alpha=0.18))
        ax.plot(gx, gy, 'o', color='#2E9E4F', ms=11)
        ax.text(gx, gy, str(i), color='white', ha='center', va='center', fontsize=9, fontweight='bold')
        ax.arrow(gx, gy, 0.8 * math.cos(math.radians(gyaw)), 0.8 * math.sin(math.radians(gyaw)),
                 color='#2E9E4F', width=0.04, head_width=0.25, length_includes_head=True)
        ax.plot(*rl['stop'][:2], 'X', color=REAL, ms=10, mec='white')
        ax.plot(*tl['stop'][:2], 'X', color=TWIN, ms=10, mec='white')
        rdrv = rl['forward_m'] + rl['reverse_m']
        rend = '도달' if rl['stop_to_goal_m'] <= 0.7 else f"미도달 ({rl['mode_at_end']})"
        lines.append(f"목표 {i}  실차: {rl['moving_s']:.0f} s · {rdrv:.1f} m (후진 {rl['reverse_m']:.1f}) · "
                     f"목표까지 {rl['stop_to_goal_m']:.2f} m · {rend}     "
                     f"트윈: {tl['time_s']:.0f} s · {tl['driven_m']:.1f} m (후진 {tl['reversed_m']:.1f}) · "
                     f"{tl['goal_error_m']:.2f} m · {'도달' if tl['status'] == 'SUCCEEDED' else tl['status']}")
    allx = rx + [float(r['x']) for r in twin] + [l['goal'][0] for l in rs['legs']]
    ally = ry + [float(r['y']) for r in twin] + [l['goal'][1] for l in rs['legs']]
    ax.set_xlim(min(allx) - 2, max(allx) + 2)
    ax.set_ylim(min(ally) - 2.5, max(ally) + 2)
    ax.set_aspect('equal')
    ax.set_title(f"{label}   (트윈 커밋 {ts['commit']}, 속도 제한 {ts['goal_checker'].get('speed_cap_m_s')} m/s, EKF {ts.get('ekf_params')})",
                 fontsize=12, loc='left')
    ax.text(0.01, 0.02, '\n'.join(lines), transform=ax.transAxes, fontsize=9.5, va='bottom',
            bbox=dict(facecolor='white', alpha=0.9, edgecolor='#999999'))
    ax.legend(loc='upper left', fontsize=9.5)
    ax.set_xlabel('x [m]')
    ax.set_ylabel('y [m]')
fig.suptitle('실차 대 트윈: 같은 지도, 같은 출발점, 같은 Nav2 목표 (차량 2, 지하, 2026-12-20)', fontsize=14, fontweight='bold')
fig.tight_layout()
fig.savefig(out, dpi=130, facecolor='white')
print(out)
