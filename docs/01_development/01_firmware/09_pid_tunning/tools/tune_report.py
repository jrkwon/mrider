#!/usr/bin/env python3
"""tune_report.py -- step and speed metrics from a tune.py telemetry.csv.

    python3 docs/01_development/01_firmware/09_pid_tunning/tools/tune_report.py OUT/telemetry.csv [--since EPOCH|-SECONDS] [--plot PNG]

Steering (modes 1 hold, 2 square): one row per target change: the step, the rise time (10-90 %
of the step), the overshoot past the target, the final error (mean of the last 0.15 s) and the
swing in the last half (hunting). The target is the rate-limited setpoint's end value, so the
target limits are already applied.
Drive (mode 4): one row per speed target: mean and spread of v in the last half, and mean u_d.
"""
import argparse
import csv
import statistics
import time


def load(path, since):
    rows = []
    with open(path) as f:
        for r in csv.DictReader(f):
            try:
                rows.append({k: float(v) for k, v in r.items()})
            except (TypeError, ValueError):
                continue
    if since is not None:
        t0 = since if since > 1e9 else (rows[-1]["host_t"] + since if rows else 0)
        rows = [r for r in rows if r["host_t"] >= t0]
    return rows


def segments(rows, mode_set, key):
    seg, out = [], []
    for r in rows:
        if int(r["mode"]) not in mode_set:
            if seg:
                out.append(seg)
            seg = []
            continue
        if seg and (r[key] != seg[-1][key] or r["ms"] - seg[-1]["ms"] > 100):
            out.append(seg)
            seg = []
        seg.append(r)
    if seg:
        out.append(seg)
    return out


def steer_report(rows):
    print("STEER  t        step(deg)  target  rise(s)  overshoot(deg)  final_err(deg)  late_swing(deg)")
    for seg in segments(rows, {1, 2}, "tgt_deg"):
        if seg[-1]["ms"] - seg[0]["ms"] < 300:
            continue
        th0 = seg[0]["theta_deg"]
        tgt = seg[-1]["sp_deg"]
        step = tgt - th0
        if abs(step) < 0.5:
            continue
        sgn = 1 if step > 0 else -1
        t_start = seg[0]["ms"]
        t10 = t90 = None
        peak = th0
        for r in seg:
            prog = (r["theta_deg"] - th0) / step
            if t10 is None and prog >= 0.1:
                t10 = r["ms"]
            if t90 is None and prog >= 0.9:
                t90 = r["ms"]
            if (r["theta_deg"] - peak) * sgn > 0:
                peak = r["theta_deg"]
        rise = (t90 - t10) / 1000 if (t10 is not None and t90 is not None) else float("nan")
        over = max(0.0, (peak - tgt) * sgn)
        tail = [r["theta_deg"] for r in seg if r["ms"] >= seg[-1]["ms"] - 150]
        final = statistics.mean(tail) - tgt
        late = [r["theta_deg"] for r in seg[len(seg) // 2:]]
        swing = max(late) - min(late)
        print("       %s  %+7.2f  %+7.2f  %6.2f   %6.2f          %+6.2f          %5.2f" % (
            time.strftime("%H:%M:%S", time.localtime(seg[0]["host_t"])), step, tgt, rise, over, final, swing))
        _ = t_start


def drive_report(rows):
    print("DRIVE  t        vtgt(m/s)  v_mean  v_std  err    u_d_mean")
    for seg in segments(rows, {4}, "vtgt"):
        if seg[-1]["ms"] - seg[0]["ms"] < 600 or seg[0]["vtgt"] == 0:
            continue
        late = seg[len(seg) // 2:]
        vs = [r["v"] for r in late]
        us = [r["u_d"] for r in late]
        print("       %s  %+6.2f     %+6.3f  %5.3f  %+6.3f  %+6.3f" % (
            time.strftime("%H:%M:%S", time.localtime(seg[0]["host_t"])), seg[0]["vtgt"], statistics.mean(vs),
            statistics.pstdev(vs), statistics.mean(vs) - seg[0]["vtgt"], statistics.mean(us)))


def plot(rows, path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    t0 = rows[0]["host_t"]
    t = [r["host_t"] - t0 for r in rows]
    fig, ax = plt.subplots(3, 1, figsize=(11, 8), sharex=True)
    ax[0].plot(t, [r["sp_deg"] for r in rows], label="setpoint")
    ax[0].plot(t, [r["theta_deg"] for r in rows], label="angle")
    ax[0].set_ylabel("steer (deg)")
    ax[0].legend()
    ax[1].plot(t, [r["vref"] for r in rows], label="v_ref")
    ax[1].plot(t, [r["v"] for r in rows], label="v")
    ax[1].set_ylabel("speed (m/s)")
    ax[1].legend()
    ax[2].plot(t, [r["u_s"] for r in rows], label="u steer")
    ax[2].plot(t, [r["u_d"] for r in rows], label="u drive")
    ax[2].set_ylabel("effort")
    ax[2].set_xlabel("s")
    ax[2].legend()
    fig.tight_layout()
    fig.savefig(path, dpi=110)
    print("plot:", path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv")
    ap.add_argument("--since", type=float, help="epoch seconds, or negative = seconds before the end")
    ap.add_argument("--plot")
    a = ap.parse_args()
    rows = load(a.csv, a.since)
    if not rows:
        print("no telemetry")
        return
    steer_report(rows)
    drive_report(rows)
    if a.plot:
        plot(rows, a.plot)


if __name__ == "__main__":
    main()
