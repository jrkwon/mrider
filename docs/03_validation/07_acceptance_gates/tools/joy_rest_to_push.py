"""Gate 4 (F710 -> wheel motion) from a bag, counting only real stick pushes.

    python3 joy_rest_to_push.py <bag>        # bag with /joy /mitt/dbw/command /mitt/dbw/status

A step is the moment an axis leaves the centre (|axis| <= 0.05 for >= 0.3 s before) and reaches
>= 0.2 within 0.3 s with LB (button 4) held; the drive wheel (or the steering) must be at rest in
the 0.3 s before. Motion = 2 encoder ticks or |wheel_speed| > 0.05 m/s (drive), 0.5 deg (steer).
Also prints stick -> /mitt/dbw/command, the laptop's share. Axes: drive 1, steer 2 (mitt_real.sh).
Written 2026-12-21 because gate_tools.py joy also counts stick releases, whose wheels are still
spinning when lifted off the floor, and so reports ~2 ms.
"""
import sys, math, statistics, datetime
import rosbag2_py
from rclpy.serialization import deserialize_message
from rosidl_runtime_py.utilities import get_message
bag = sys.argv[1]
r = rosbag2_py.SequentialReader()
r.open(rosbag2_py.StorageOptions(uri=bag, storage_id='sqlite3'), rosbag2_py.ConverterOptions('cdr', 'cdr'))
types = {t.name: t.type for t in r.get_all_topics_and_types()}
d = {k: [] for k in ('/joy', '/mitt/dbw/status', '/mitt/dbw/command')}
while r.has_next():
    t, b, ts = r.read_next()
    if t in d:
        d[t].append((ts / 1e9, deserialize_message(b, get_message(types[t]))))
joy, st, cmd = d['/joy'], d['/mitt/dbw/status'], d['/mitt/dbw/command']
if cmd: print('command fields:', [f for f in cmd[0][1].get_fields_and_field_types()])
def first_after(seq, t, pred, win=1.0):
    for tj, m in seq:
        if tj < t: continue
        if tj - t > win: return None
        if pred(m): return tj - t
    return None
def window(seq, t0, t1): return [m for tj, m in seq if t0 <= tj < t1]
def pct(v, p):
    v = sorted(v); k = (len(v) - 1) * p / 100; f = math.floor(k); c = min(f + 1, len(v) - 1)
    return v[f] + (v[c] - v[f]) * (k - f)
res = {}
for name, ax in (('drive', 1), ('steer', 2)):
    rows = []; last = -1e9; rest_since = None
    for i in range(1, len(joy)):
        t, m = joy[i]
        v0, v1 = joy[i-1][1].axes[ax], m.axes[ax]
        if abs(v1) <= 0.05:
            if rest_since is None: rest_since = t
            continue
        if abs(v0) > 0.05:
            continue
        # onset: the axis leaves the centre now; it was centred since rest_since
        rs = rest_since if rest_since is not None else t; rest_since = None
        if t - rs < 0.3 or t - last < 1.0:
            continue
        # it must become a real push (>= 0.2) within 0.3 s, with LB held by then
        peak = [mm for tt, mm in joy[i:i+50] if tt - t <= 0.3]
        if max(abs(mm.axes[ax]) for mm in peak) < 0.2: continue
        if not any(len(mm.buttons) > 4 and mm.buttons[4] for mm in peak): continue
        v1 = max((mm.axes[ax] for mm in peak), key=abs)
        sb = window(st, t - 0.3, t)
        if not sb: continue
        if name == 'drive' and (max(abs(s.wheel_speed) for s in sb) > 0.02 or sb[-1].drive_ticks != sb[0].drive_ticks): continue
        if name == 'steer' and max(s.steering_angle for s in sb) - min(s.steering_angle for s in sb) > math.radians(0.3): continue
        s0 = sb[-1]
        if name == 'drive':
            hit = first_after(st, t, lambda s: abs(s.drive_ticks - s0.drive_ticks) >= 2 or abs(s.wheel_speed) > 0.05)
            c = first_after(cmd, t, lambda c: abs(getattr(c, 'speed', getattr(c, 'throttle', 0.0))) > 1e-3)
        else:
            hit = first_after(st, t, lambda s: abs(s.steering_angle - s0.steering_angle) > math.radians(0.5))
            c = first_after(cmd, t, lambda c: abs(getattr(c, 'steering_angle', 0.0) - 0.0) > math.radians(0.5))
        rows.append((t, v1, c, hit)); last = t
    res[name] = rows
    print(f'== {name} (axis {ax}): {len(rows)} rest->push steps')
    for t, v1, c, h in rows:
        ts = datetime.datetime.fromtimestamp(t).strftime('%H:%M:%S.%f')[:-3]
        f = lambda x: '-' if x is None else f'{x*1000:.0f}'
        print(f'   {ts} stick {v1:+.2f}  joy->cmd {f(c)} ms  joy->wheel {f(h)} ms')
    got = [h for _, _, _, h in rows if h is not None]
    cg = [c for _, _, c, _ in rows if c is not None]
    if got:
        print(f'   joy->wheel median {statistics.median(got)*1000:.0f} ms, p95 {pct(got,95)*1000:.0f} ms, '
              f'min {min(got)*1000:.0f}, max {max(got)*1000:.0f}, n {len(got)}/{len(rows)}')
    if cg:
        print(f'   joy->command median {statistics.median(cg)*1000:.0f} ms, p95 {pct(cg,95)*1000:.0f} ms')
