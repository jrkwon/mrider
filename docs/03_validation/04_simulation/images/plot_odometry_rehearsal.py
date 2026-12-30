"""오도메트리 리허설 그림: 20 m 직선과 8자에서 정답, 바퀴 오도메트리, EKF 경로와 8자 도중 heading 오차.

사용법 (저장소 루트에서, ROS 환경 없이 실행 가능):

    python3 docs/03_validation/04_simulation/images/plot_odometry_rehearsal.py \
        docs/03_validation/04_simulation/data/<날짜>_odometry_rehearsal \
        docs/03_validation/04_simulation/images/odometry_rehearsal.png

인자는 `ros2 run mitt_bench odometry_rehearsal`의 --out 폴더 (straight/, figure8/, summary.yaml).
각 추정 경로는 자기 출발 자세를 정답의 출발 자세에 맞춰 그린다 (odometry.py와 같은 비교).
"""

import csv
import math
import os
import sys

import matplotlib

matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402
import yaml  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'ros2_ws', 'src', 'mitt_bench'))
from mitt_bench import odometry as O  # noqa: E402

plt.rcParams.update({'font.family': 'Noto Sans CJK JP', 'font.weight': 'bold',
                     'axes.labelweight': 'bold', 'axes.titleweight': 'bold', 'text.color': 'black',
                     'axes.labelcolor': 'black', 'xtick.color': 'black', 'ytick.color': 'black',
                     'axes.unicode_minus': False, 'savefig.dpi': 200})
run, out = sys.argv[1:3]
with open(os.path.join(run, 'summary.yaml')) as fh:
    s = yaml.safe_load(fh)


def load(name):
    with open(os.path.join(run, name, 'trajectory.csv')) as fh:
        rows = [r for r in csv.DictReader(fh) if r['odom_x'] and r['ekf_x']]
    f = [(float(r['x']), float(r['y']), float(r['yaw'])) for r in rows]
    w = [(float(r['odom_x']), float(r['odom_y']), float(r['odom_yaw'])) for r in rows]
    e = [(float(r['ekf_x']), float(r['ekf_y']), float(r['ekf_yaw'])) for r in rows]
    return [float(r['t']) for r in rows], f, w, e


def in_truth_frame(truth, est):
    """est, moved so its first pose sits on truth's first pose."""
    x0, y0, a0 = truth[0]
    out_ = []
    for p in est:
        dx, dy, da = O.motion(est[0], p)
        out_.append((x0 + math.cos(a0) * dx - math.sin(a0) * dy,
                     y0 + math.sin(a0) * dx + math.cos(a0) * dy))
    return out_


fig, axes = plt.subplots(1, 3, figsize=(16, 5), gridspec_kw={'width_ratios': [1.3, 1, 1.1]})
for ax, name in zip(axes[:2], ('straight', 'figure8')):
    t, f, w, e = load(name)
    ax.plot([p[0] for p in f], [p[1] for p in f], color='#F08C00', lw=3, label='정답 (Gazebo)')
    ws = in_truth_frame(f, w)
    es = in_truth_frame(f, e)
    ax.plot([p[0] for p in ws], [p[1] for p in ws], color='#C00000', lw=1.6, ls=(0, (5, 3)),
            label='바퀴 오도메트리')
    ax.plot([p[0] for p in es], [p[1] for p in es], color='#0A84C8', lw=1.6, ls=(0, (2, 2)),
            label='EKF (바퀴 + IMU)')
    r = s['runs'][name]
    ax.set_aspect('equal', adjustable='datalim')
    ax.grid(color='#E5E7EB', lw=0.8)
    ax.set_xlabel('x [m]')
    ax.set_ylabel('y [m]')
    if name == 'straight':
        ax.set_title(f"20 m 직선: drift 바퀴 {r['wheel_odometry']['drift_pct']:.2f}% · "
                     f"EKF {r['ekf_odometry']['drift_pct']:.2f}% (기준 2%)", fontsize=11.5)
        ax.set_ylim(-3, 1.5)
    else:
        ax.set_title(f"8자 {r['driven_m']:.1f} m: 끝 위치 오차 바퀴 "
                     f"{r['wheel_odometry']['position_error_m'] * 100:.0f} cm · EKF "
                     f"{r['ekf_odometry']['position_error_m'] * 100:.1f} cm", fontsize=11.5)
    ax.legend(loc='upper center', bbox_to_anchor=(0.5, -0.16), ncol=3, frameon=False,
              prop={'weight': 'bold', 'size': 9.5})

t, f, w, e = load('figure8')
ax = axes[2]
for est, colour, label in ((w, '#C00000', '바퀴 오도메트리'), (e, '#0A84C8', 'EKF')):
    gap, series = 0.0, [0.0]
    for i in range(1, len(f)):
        gap += O._wrap(est[i][2] - est[i - 1][2]) - O._wrap(f[i][2] - f[i - 1][2])
        series.append(math.degrees(gap))
    ax.plot([x - t[0] for x in t], series, color=colour, lw=2, label=label)
ax.axhline(5, color='black', lw=1.1, ls=(0, (5, 3)))
ax.axhline(-5, color='black', lw=1.1, ls=(0, (5, 3)))
ax.text(1, 5.3, '±5° (끝에서 재는 기준)', fontsize=10)
ax.set_xlabel('시간 [s] (sim)')
ax.set_ylabel('heading 오차 [°]')
g = s['runs']['figure8']['wheel_odometry']
ax.set_title(f"8자 도중 heading 오차: 바퀴 최대 {g['max_heading_error_deg']:.1f}°, "
             f"끝 {g['heading_error_deg']:.2f}°", fontsize=11.5)
ax.grid(color='#E5E7EB', lw=0.8)
ax.legend(loc='lower left', prop={'weight': 'bold', 'size': 9.5})
fig.suptitle(f"오도메트리 리허설 · vehicle {s['vehicle']} · {str(s['date'])[:10]} · {s['commit']}"
             f" · 8자는 차량이 돌 수 있는 최소 크기 ({s['figure8_m']:.1f} m)", fontsize=12.5)
fig.tight_layout()
fig.savefig(out, bbox_inches='tight', facecolor='white')
print(out)
