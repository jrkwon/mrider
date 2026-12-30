"""The real car's path in the map frame from an autonomous rosbag2 bag (vehicle 2, 2026-12-20).

Usage: python3 bag_real_path.py <bag dir> <out dir>
  writes <out>/path.csv (t, x, y, yaw, wheel_speed, mode at 10 Hz), <out>/goals.csv, <out>/summary.yaml
Needs a sourced workspace (mitt_msgs). Path = the latest /amcl_pose composed with the EKF odometry
(/odometry/filtered) moved since then, so it is as good as AMCL between its updates.
"""
import csv, glob, math, os, sqlite3, sys
import yaml
from rclpy.serialization import deserialize_message
from rosidl_runtime_py.utilities import get_message

bag, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
c = sqlite3.connect(glob.glob(bag + '/*.db3')[0])
topics = {i: (n, t) for i, n, t in c.execute('select id, name, type from topics')}
yaw_of = lambda q: 2 * math.atan2(q.z, q.w)
odom, amcl, goals, status = [], [], [], []
for tid, ts, data in c.execute('select topic_id, timestamp, data from messages order by timestamp'):
    n, t = topics[tid]
    if n not in ('/odometry/filtered', '/amcl_pose', '/goal_pose', '/mitt/dbw/status'):
        continue
    m = deserialize_message(data, get_message(t)); tb = ts / 1e9
    if n == '/odometry/filtered':
        p = m.pose.pose; odom.append((tb, p.position.x, p.position.y, yaw_of(p.orientation)))
    elif n == '/amcl_pose':
        p = m.pose.pose; amcl.append((tb, p.position.x, p.position.y, yaw_of(p.orientation)))
    elif n == '/goal_pose':
        goals.append((tb, m.pose.position.x, m.pose.position.y, math.degrees(yaw_of(m.pose.orientation))))
    else:
        status.append((tb, m.wheel_speed, m.mode))

def compose(a, b):
    x, y, h = a; bx, by, bh = b
    return x + bx * math.cos(h) - by * math.sin(h), y + bx * math.sin(h) + by * math.cos(h), h + bh

def inv(a):
    x, y, h = a
    return -x * math.cos(h) - y * math.sin(h), x * math.sin(h) - y * math.cos(h), -h

t0 = status[0][0]
rows, ai, oi, si = [], -1, 0, 0
ref = None
for tb, x, y, h in odom:
    while ai + 1 < len(amcl) and amcl[ai + 1][0] <= tb:
        ai += 1
        # the odometry pose at that AMCL time anchors the composition
        while oi + 1 < len(odom) and odom[oi + 1][0] <= amcl[ai][0]:
            oi += 1
        ref = (amcl[ai][1:], odom[oi][1:])
    if ref is None:
        continue
    p = compose(ref[0], compose(inv(ref[1]), (x, y, h)))
    while si + 1 < len(status) and status[si + 1][0] <= tb:
        si += 1
    if not rows or tb - rows[-1][0] >= 0.1:
        rows.append((tb, p[0], p[1], p[2], status[si][1], status[si][2]))
with open(os.path.join(out, 'path.csv'), 'w', newline='') as f:
    w = csv.writer(f); w.writerow(['t', 'x', 'y', 'yaw', 'wheel_speed', 'mode'])
    for r in rows:
        w.writerow([f'{r[0] - t0:.2f}', f'{r[1]:.3f}', f'{r[2]:.3f}', f'{r[3]:.4f}', f'{r[4]:.3f}', int(r[5])])
with open(os.path.join(out, 'goals.csv'), 'w', newline='') as f:
    w = csv.writer(f); w.writerow(['t', 'x', 'y', 'yaw_deg'])
    for g in goals:
        w.writerow([f'{g[0] - t0:.2f}', f'{g[1]:.3f}', f'{g[2]:.3f}', f'{g[3]:.1f}'])
legs = []
for i, g in enumerate(goals):
    end = goals[i + 1][0] if i + 1 < len(goals) else status[-1][0]
    seg = [s for s in status if g[0] <= s[0] < end]
    fwd = rev = 0.0
    moving_end = g[0]
    for (ta, va, ma), (tb2, _, _) in zip(seg, seg[1:]):
        if ma != 2:
            continue
        d = va * (tb2 - ta)
        fwd += max(d, 0.0); rev += max(-d, 0.0)
        if abs(va) > 0.02:
            moving_end = tb2
    stop = [r for r in rows if r[0] <= moving_end][-1]
    legs.append({'goal': [round(g[1], 3), round(g[2], 3), round(g[3], 1)], 'sent_s': round(g[0] - t0, 1),
                 'moving_s': round(moving_end - g[0], 1), 'forward_m': round(fwd, 2), 'reverse_m': round(rev, 2),
                 'stop': [round(stop[1], 3), round(stop[2], 3), round(math.degrees(stop[3]), 1)],
                 'stop_to_goal_m': round(math.hypot(stop[1] - g[1], stop[2] - g[2]), 2),
                 'mode_at_end': {0: 'ESTOP', 1: 'MANUAL_RC', 2: 'AUTONOMOUS'}[int(seg[-1][2])] if seg else None})
with open(os.path.join(out, 'summary.yaml'), 'w') as f:
    yaml.safe_dump({'bag': os.path.basename(os.path.normpath(bag)), 'legs': legs}, f, sort_keys=False)
print(out, len(rows), 'path rows', legs)
