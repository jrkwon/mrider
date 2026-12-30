"""DBW timing from autonomous bags: status rate and gaps, steering and speed lags, command-step latency.

Usage: python3 bag_dbw_timing.py <prefix> <run> [<run> ...]   reads <prefix><run>/{status,command}.csv from bag_extract.py
  e.g. python3 bag_dbw_timing.py /tmp/bags/run_ 203656 205212
"""
import csv, sys, math
import numpy as np
base = sys.argv[1] if len(sys.argv) > 1 else 'run_'
MODES = {0: 'ESTOP', 1: 'MANUAL_RC', 2: 'AUTONOMOUS'}
def load(run, name):
    with open(f'{base}{run}/{name}.csv') as f:
        r = list(csv.DictReader(f))
    return {k: np.array([float(x[k]) for x in r]) for k in r[0]} if r else {}
for run in (sys.argv[2:] or ('203656', '205212')):
    st, cm = load(run, 'status'), load(run, 'command')
    tb, ts = st['t_bag'], st['t_stamp']
    print(f'===== run {run}: status {len(tb)} msgs over {tb[-1]-tb[0]:.1f} s')
    for code, name in MODES.items():
        sel = st['mode'] == code
        print(f'  mode {name:10s}: {sel.mean()*100:5.1f}% of messages')
    auto = st['mode'] == 2
    # rate in 1 s windows (bag time), AUTONOMOUS part
    t0, t1 = tb[auto][0], tb[auto][-1]
    edges = np.arange(t0, t1, 1.0)
    cnt = np.histogram(tb[(tb >= t0) & (tb <= t1)], edges)[0]
    print(f'  AUTONOMOUS {t1-t0:.1f} s: rate per 1 s window median {np.median(cnt):.0f} Hz, min {cnt.min()} Hz, p5 {np.percentile(cnt,5):.0f} Hz')
    for lab, t in (('bag time', tb), ('Teensy stamp', ts)):
        d = np.diff(t)
        big = d[d > 0.1]
        print(f'  gaps by {lab}: >0.1 s x{len(big)}, >0.25 s x{(d>0.25).sum()}, >1 s x{(d>1).sum()}, max {d.max():.3f} s; dt median {np.median(d)*1000:.2f} ms')
    gi = np.where(np.diff(tb) > 0.25)[0]
    for i in gi:
        print(f'     gap {tb[i+1]-tb[i]:.2f} s at +{tb[i]-tb[0]:.1f} s, mode before {MODES[int(st["mode"][i])]} after {MODES[int(st["mode"][i+1])]}')
    f = st['faults'].astype(int)
    print(f'  faults while AUTONOMOUS: AT_LIMIT(4) {((f & 4) > 0)[auto].mean()*100:.1f}% of msgs, ENCODER(1) {((f&1)>0)[auto].sum()}, STALE(2) {((f&2)>0)[auto].sum()}, STALL(8) {((f&8)>0)[auto].sum()}')
    # resample AUTONOMOUS stretches to 200 Hz on bag time
    T = np.arange(t0, t1, 0.005)
    ang = np.interp(T, tb, st['angle']); sp = np.interp(T, tb, st['setpoint'])
    cmd = np.interp(T, cm['t_bag'], cm['steer'])
    wsp = np.interp(T, tb, st['wheel_speed']); vcmd = np.interp(T, cm['t_bag'], cm['speed'])
    def lag(a, b, maxlag=1.0):
        a = a - a.mean(); b = b - b.mean(); best = None
        for k in range(0, int(maxlag / 0.005)):
            c = np.dot(a[:len(a)-k], b[k:]) / (np.linalg.norm(a[:len(a)-k]) * np.linalg.norm(b[k:]) + 1e-12)
            if best is None or c > best[1]: best = (k * 0.005, c)
        return best
    for lab, a, b in (('command -> setpoint', cmd, sp), ('setpoint -> angle', sp, ang), ('command -> angle', cmd, ang),
                      ('speed cmd -> wheel speed', vcmd, wsp)):
        l, c = lag(a, b)
        print(f'  cross-corr lag {lab:26s}: {l*1000:6.0f} ms (r {c:.3f})')
    # onset latency on ramps where the setpoint runs at the 1 rad/s limit, as in the 12-20 MANUAL bag analysis
    dsp = np.gradient(sp, 0.005)
    on = np.abs(dsp) > 0.9
    starts = np.where(on[1:] & ~on[:-1])[0] + 1
    lat, rate = [], []
    for s in starts:
        e = s
        while e < len(on) and on[e]: e += 1
        if (e - s) * 0.005 < 0.08: continue
        sgn = np.sign(dsp[s]); a0 = ang[s]
        k = np.where(sgn * (ang[s:s+200] - a0) > math.radians(0.5))[0]
        if len(k): lat.append(k[0] * 0.005)
        amp = abs(sp[e-1] - sp[s])
        if amp > math.radians(4):
            lo, hi = ang[s] + sgn*0.1*amp*sgn*sgn, None
            seg = sgn * (ang[s:e+200] - ang[s])
            i10 = np.where(seg >= 0.1 * amp)[0]; i90 = np.where(seg >= 0.9 * amp)[0]
            if len(i10) and len(i90) and i90[0] > i10[0]:
                rate.append(0.8 * amp / ((i90[0] - i10[0]) * 0.005))
    if lat:
        print(f'  onset latency (setpoint at 1 rad/s limit -> angle +0.5 deg): n {len(lat)}, median {np.median(lat)*1000:.0f} ms, p95 {np.percentile(lat,95)*1000:.0f} ms, range {min(lat)*1000:.0f}-{max(lat)*1000:.0f}')
    if rate:
        print(f'  10-90 % tracking rate on ramps > 4 deg: n {len(rate)}, median {np.median(rate):.2f} rad/s, range {min(rate):.2f}-{max(rate):.2f}')
    print(f'  command steer range {math.degrees(cmd.min()):.1f}..{math.degrees(cmd.max()):.1f} deg, angle range {math.degrees(ang.min()):.1f}..{math.degrees(ang.max()):.1f} deg, speed cmd max {vcmd.max():.2f} m/s, wheel speed max {wsp.max():.2f}')


# ---- command step -> steering angle +0.5 deg, the twin's 'command latency' definition
allat = []
for run in (sys.argv[2:] or ('203656', '205212')):
    st, cm = load(run, 'status'), load(run, 'command')
    auto = st['mode'] == 2
    t0, t1 = st['t_bag'][auto][0], st['t_bag'][auto][-1]
    T = np.arange(t0, t1, 0.005)
    ang = np.interp(T, st['t_bag'], st['angle']); cmd = np.interp(T, cm['t_bag'], cm['steer'])
    mode = np.interp(T, st['t_bag'], st['mode'])
    lat = []
    i = 40
    while i < len(T) - 400:
        # a command step: |cmd - cmd 50 ms earlier| > 2 deg, command steady for the 200 ms before, angle settled
        if mode[i] > 1.5 and abs(cmd[i] - cmd[i-10]) > math.radians(2) and np.ptp(cmd[i-50:i-10]) < math.radians(0.5) \
           and np.ptp(ang[i-40:i]) < math.radians(0.3):
            sgn = np.sign(cmd[i] - cmd[i-10]); a0 = ang[i-10]
            k = np.where(sgn * (ang[i-10:i+390] - a0) > math.radians(0.5))[0]
            if len(k): lat.append(k[0] * 0.005)
            i += 200
        else:
            i += 1
    allat += lat
    print(run, 'command steps', len(lat), 'latency ms', [round(x*1000) for x in lat])
a = np.array(allat)
print(f'ALL n {len(a)} median {np.median(a)*1000:.0f} ms p95 {np.percentile(a,95)*1000:.0f} ms min {a.min()*1000:.0f} max {a.max()*1000:.0f}')
