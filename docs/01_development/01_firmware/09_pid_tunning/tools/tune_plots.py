#!/usr/bin/env python3
"""Plot a tune_bench steering/drive tuning log so every problem is visible.

Usage (from the repository root; the figures of 01_tuning_process.md were made like this):
    T=docs/01_development/01_firmware/09_pid_tunning
    python3 $T/tools/tune_plots.py $T/data/2026-12-20_wheels_up /tmp/out \
        --pick skp=4,skd=0.15,sff=0.12,ski=0
    then copy /tmp/out/*.png to $T/images/wheels_up/ and /tmp/out/*.csv to the data folder.
    General form: python3 tune_plots.py DIR [OUTDIR] [--pick ...] [--condition TEXT]

--pick marks every steering configuration whose parameters match as the final pick.
--condition TEXT names the test condition in the titles (default "wheels off the floor"); the
floor run: --condition "on the floor, car standing (steering only)".

DIR holds telemetry.csv and events.txt written by the tune_bench host logger.
OUTDIR defaults to DIR. Only reads the log (safe on a log that is still growing).

Writes:
    thresholds.png        ramp tests: effort vs time, motion below, u_start / u_stop
    steer_tuning.png      one row per steering square-wave configuration (run order)
    error_vs_output.png   e (deg) vs u_s, static law, friction bands, rest points
    drive_tuning.png      dv speed runs (only if mode 4 data exists)
    steer_metrics.csv     one row per square-wave step
    steer_summary.csv     one row per steering configuration
Sign convention: e = sp - theta (deg), + means theta is right of (below) the
setpoint and the loop pushes left (+u).
"""
import csv
import math
import os
import re
import sys
import time

import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import matplotlib.transforms as mtransforms  # noqa: E402

# ---------------------------------------------------------------- constants
MODE_NAME = {1: "st", 2: "sq", 3: "rs", 4: "dv", 5: "rd"}
CMD_MODE = {"st": 1, "sq": 2, "rs+": 3, "rs-": 3, "dv": 4, "rd+": 5, "rd-": 5}
DEFAULTS = dict(skp=8.0, ski=0.0, skd=0.0, sff=0.0, sdb=0.5, srate=1.0, scap=0.30,
                dkp=0.2, dki=0.2, dkff=0.5, dff=0.10, dacc=0.5, dcap=0.30)
CONDITION = "wheels off the floor"  # --condition TEXT, shown in the figure titles
SDB_HYST = 0.25          # deg added to sdb to leave the deadband
FINAL_WIN = 0.15         # s, window for final error / final effort
GAP_S = 0.25             # s, telemetry gap that splits segments

BLUE, ORANGE, AQUA, YELLOW = "#257de0", "#f47230", "#00b894", "#f2a600"
MAGENTA, GREEN, VIOLET, RED = "#ee7fac", "#008a17", "#6a4ce2", "#ec4647"
CAT = [BLUE, ORANGE, AQUA, YELLOW, MAGENTA, GREEN, VIOLET, RED]
INK, INK2, GRID = "#191919", "#666666", "#e3e3e3"
BAND = ORANGE

plt.rcParams.update({
    "font.size": 9, "axes.titlesize": 9.5, "axes.labelsize": 9,
    "axes.edgecolor": "#9a9a9a", "axes.labelcolor": INK, "xtick.color": INK2,
    "ytick.color": INK2, "axes.grid": True, "grid.color": GRID, "grid.linewidth": 0.7,
    "axes.spines.top": False, "axes.spines.right": False, "legend.fontsize": 8,
    "legend.frameon": False, "figure.dpi": 100, "savefig.dpi": 110,
    "lines.linewidth": 1.6,
})


# ---------------------------------------------------------------- loading
def load_telemetry(path):
    cols = ["host_t", "ms", "mode", "tgt_deg", "sp_deg", "theta_deg", "u_s",
            "vtgt", "vref", "v", "u_d", "ticks"]
    rows = []
    with open(path, newline="") as f:
        rd = csv.reader(f)
        header = next(rd, None)
        if header is None:
            return {c: np.array([]) for c in cols}
        idx = [header.index(c) for c in cols]
        for r in rd:
            if len(r) != len(header):
                continue                      # partial line of a live log
            try:
                rows.append([float(r[i]) for i in idx])
            except ValueError:
                continue
    a = np.array(rows, dtype=float).reshape(-1, len(cols))
    return {c: a[:, i] for i, c in enumerate(cols)}


def load_events(path):
    """Return list of dicts: {t, kind: 'cmd'|'line', text}."""
    ev = []
    if not os.path.exists(path):
        return ev
    with open(path, errors="replace") as f:
        for line in f:
            line = line.rstrip("\n")
            parts = line.split(" ", 1)
            if len(parts) < 2:
                continue
            try:
                t = float(parts[0])
            except ValueError:
                continue
            txt = parts[1].strip()
            if txt.startswith(">>>"):
                ev.append(dict(t=t, kind="cmd", text=txt[3:].strip()))
            else:
                ev.append(dict(t=t, kind="line", text=txt))
    return ev


def num(s):
    try:
        return float(s)
    except ValueError:
        return None


def walk_events(events):
    """Attach the parameter state to every command and collect ramp results."""
    params = dict(DEFAULTS)
    cmds, results = [], []
    for e in events:
        txt = e["text"]
        if e["kind"] == "cmd":
            tok = txt.split()
            if not tok:
                continue
            if tok[0] == "set" and len(tok) >= 3 and num(tok[2]) is not None:
                params[tok[1]] = num(tok[2])
            cmds.append(dict(t=e["t"], text=txt, name=tok[0], args=tok[1:],
                             params=dict(params)))
        else:
            if txt.startswith("P,"):
                for k, v in re.findall(r"([A-Za-z]\w*)\s+(-?\d+(?:\.\d+)?)", txt[2:]):
                    params[k] = float(v)
            elif txt.startswith("R,"):
                f = txt.split(",")
                if len(f) >= 3:
                    kv = {f[i]: num(f[i + 1]) for i in range(3, len(f) - 1, 2)}
                    results.append(dict(t=e["t"], kind=f[1], sign=f[2], **kv))
    return cmds, results


def segments(T):
    """Contiguous runs of the same nonzero mode (Teensy ms continuity)."""
    n = len(T["ms"])
    segs = []
    if n == 0:
        return segs
    start = 0
    for i in range(1, n + 1):
        brk = (i == n or T["mode"][i] != T["mode"][i - 1]
               or T["ms"][i] - T["ms"][i - 1] > GAP_S * 1000
               or T["ms"][i] < T["ms"][i - 1])
        if brk:
            m = int(T["mode"][start])
            if m != 0 and i - start >= 3:
                sl = slice(start, i)
                seg = {k: v[sl].copy() for k, v in T.items()}
                off = np.min(seg["host_t"] - seg["ms"] / 1000.0)
                seg["epoch0"] = seg["ms"][0] / 1000.0 + off
                seg["epoch1"] = seg["ms"][-1] / 1000.0 + off
                seg["t"] = (seg["ms"] - seg["ms"][0]) / 1000.0
                seg["mode"] = m
                segs.append(seg)
            start = i
    return segs


def attach_commands(segs, cmds):
    """Give each segment the command that started it; merge split segments."""
    out = []
    for s in segs:
        best = None
        for ci, c in enumerate(cmds):
            # epoch0 comes from the host clock; host_t stamps jitter by ~0.1 s
            if c["t"] > s["epoch0"] + 0.5:
                break
            if CMD_MODE.get(c["name"]) == s["mode"]:
                best = ci
        s["cmd_i"] = best
        s["cmd"] = cmds[best] if best is not None else None
        if out and best is not None and out[-1]["cmd_i"] == best and out[-1]["mode"] == s["mode"]:
            p = out[-1]
            for k in ("host_t", "ms", "tgt_deg", "sp_deg", "theta_deg", "u_s",
                      "vtgt", "vref", "v", "u_d", "ticks"):
                p[k] = np.concatenate([p[k], s[k]])
            p["t"] = (p["ms"] - p["ms"][0]) / 1000.0
            p["epoch1"] = s["epoch1"]
            continue
        out.append(s)
    return out


# ---------------------------------------------------------------- thresholds
def threshold_table(results):
    """{('drive'|'steer', '+'|'-'): dict(start=[..], stop=[..])}"""
    tab = {}
    for r in results:
        key = (r["kind"].split("_")[0], r["sign"])
        d = tab.setdefault(key, dict(start=[], stop=[]))
        if r.get("u_start") is not None:
            d["start"].append(abs(r["u_start"]))
        if r.get("u_stop") is not None:
            d["stop"].append(abs(r["u_stop"]))
    return tab


def band(tab, kind, sign):
    d = tab.get((kind, sign))
    if not d or not d["start"] or not d["stop"]:
        return None
    return float(np.mean(d["stop"])), float(np.mean(d["start"]))


def shade_bands(ax, tab, kind, label=True):
    for sign, s in (("+", 1), ("-", -1)):
        b = band(tab, kind, sign)
        if b is None:
            continue
        lo, hi = b
        ax.axhspan(s * lo, s * hi, color=BAND, alpha=0.16, lw=0,
                   label=("friction band u_stop..u_start (mean of ramps)" if label and s == 1 else None))
        for v in (lo, hi):
            ax.axhline(s * v, color=BAND, lw=0.8, alpha=0.8)


# ---------------------------------------------------------------- figure 1
def fig_thresholds(ramps, results, tab, outdir, ff_marks=None):
    """ff_marks: {'steer': (value, label), 'drive': (value, label)} feed-forward to mark."""
    ff_marks = ff_marks or {}
    keys = [("drive", "+"), ("drive", "-"), ("steer", "+"), ("steer", "-")]
    names = {("drive", "+"): "drive + (rd+, forward)", ("drive", "-"): "drive - (rd-, reverse)",
             ("steer", "+"): "steer + (rs+, left)", ("steer", "-"): "steer - (rs-, right)"}
    keys = [k for k in keys if any(r["key"] == k for r in ramps) or k in tab]
    if not keys:
        return None
    nc = len(keys)
    fig = plt.figure(figsize=(max(3.9 * nc, 13.0), 9.4), layout="constrained")
    gs = fig.add_gridspec(3, nc, height_ratios=[1.25, 1.0, 1.05])
    for j, key in enumerate(keys):
        axu = fig.add_subplot(gs[0, j])
        axm = fig.add_subplot(gs[1, j], sharex=axu)
        kind, sign = key
        sgn = 1 if sign == "+" else -1
        rr = [r for r in ramps if r["key"] == key]
        lines = []
        for i, r in enumerate(rr):
            s = r["seg"]
            col = CAT[i] if i < 3 else "#9a9a9a"
            t = s["t"]
            u = np.abs(s["u_d"] if kind == "drive" else s["u_s"])
            if kind == "drive":
                mot = sgn * (s["ticks"] - s["ticks"][0])
            else:
                mot = sgn * (s["theta_deg"] - s["theta_deg"][0])
            axu.plot(t, u, color=col, lw=1.8, label=f"run {i + 1}")
            axm.plot(t, mot, color=col, lw=1.6, drawstyle="steps-post" if kind == "drive" else "default")
            ipk = int(np.argmax(u))
            axu.plot(t[ipk], u[ipk], "o", ms=7, color=col, mec="white", mew=1.2, zorder=5)
            axm.axvline(t[ipk], color=col, lw=0.9, ls=":")
            res = r["res"]
            if res:
                us, up = abs(res["u_start"]), abs(res["u_stop"])
                axu.axhline(us, color=col, lw=0.9, ls="--")
                axu.axhline(up, color=col, lw=0.9, ls=":")
                axu.plot(t[-1], u[-1], "s", ms=6, color=col, mec="white", mew=1.2, zorder=5)
                extra = f", theta {res['theta']:+.2f} deg" if res.get("theta") is not None else ""
                lines.append((col, f"run {i + 1}: u_start {us:.3f}  u_stop {up:.3f}"))
            else:
                lines.append((col, f"run {i + 1}: no R result (aborted?)"))
        for k, (col, txt) in enumerate(lines):
            axu.text(0.06, 0.97 - 0.085 * k, txt, transform=axu.transAxes, va="top",
                     ha="left", fontsize=8, color=INK,
                     bbox=dict(boxstyle="square,pad=0.15", fc="white", ec="none", alpha=0.85))
            axu.plot([0.03], [0.945 - 0.085 * k], "s", ms=6, color=col, transform=axu.transAxes,
                     clip_on=False)
        axu.set_title(names[key], loc="left", fontweight="bold")
        axu.set_ylabel("|u_d| effort" if kind == "drive" else "|u_s| effort")
        top = max([np.max(np.abs(r["seg"]["u_d" if kind == "drive" else "u_s"])) for r in rr] + [0.05])
        axu.set_ylim(0, top * 1.55)
        thr = 2 if kind == "drive" else 0.5
        axm.axhline(thr, color=INK2, lw=0.9, ls="--")
        axm.text(0.02, thr, f"start detect {thr:g} {'ticks' if kind == 'drive' else 'deg'}",
                 transform=axm.get_yaxis_transform(), ha="left", va="bottom", fontsize=7.5,
                 color=INK2)
        axm.set_ylabel("wheel motion (ticks, push dir.)" if kind == "drive"
                       else "theta change (deg, push dir.)")
        axm.set_xlabel("time since ramp start (s)")
        plt.setp(axu.get_xticklabels(), visible=False)

    # summary dumbbell
    ax = fig.add_subplot(gs[2, :])
    labels = {("drive", "+"): "drive fwd (+)", ("drive", "-"): "drive rev (-)",
              ("steer", "+"): "steer left (+)", ("steer", "-"): "steer right (-)"}
    order = [k for k in [("drive", "+"), ("drive", "-"), ("steer", "+"), ("steer", "-")] if k in tab]
    for y, k in enumerate(order):
        d = tab[k]
        if d["start"] and d["stop"]:
            ms_, mp_ = np.mean(d["start"]), np.mean(d["stop"])
            ax.plot([mp_, ms_], [y, y], color=BAND, lw=7, alpha=0.35, solid_capstyle="round")
            ax.text(max(d["start"]) + 0.006, y,
                    f"u_stop {mp_:.3f} .. u_start {ms_:.3f}   gap {ms_ - mp_:.3f} "
                    f"({100 * (ms_ - mp_) / ms_:.0f}% of u_start)",
                    va="center", fontsize=8.5, color=INK)
        if k[0] in ff_marks:
            fv, fl = ff_marks[k[0]]
            ax.plot([fv, fv], [y - 0.32, y + 0.32], color=GREEN, lw=2.2)
            ax.text(fv, y - 0.34, f"{fl} {fv:g}", color=INK, fontsize=7.5, ha="center", va="bottom")
        ax.plot(d["stop"], [y] * len(d["stop"]), "o", ms=8, mfc="white", mec=INK, mew=1.5)
        ax.plot(d["start"], [y] * len(d["start"]), "o", ms=8, color=INK, mec="white", mew=1.0)
    ax.set_yticks(range(len(order)))
    ax.set_yticklabels([labels[k] for k in order])
    ax.invert_yaxis()
    ax.set_ylim(len(order) - 0.4, -0.6)
    xmax = max([max(tab[k]["start"] or [0]) for k in order] + [0.1])
    ax.set_xlim(0, xmax * 2.45)
    ax.set_xlabel("|effort| (fraction of full scale)")
    ax.plot([], [], "o", color=INK, label="u_start (break-away, each run)")
    ax.plot([], [], "o", mfc="white", mec=INK, mew=1.5, label="u_stop (stops sliding, each run)")
    if ff_marks:
        ax.plot([], [], color=GREEN, lw=2.2, label="friction feed-forward in use (sff: final pick, dff: last dv run)")
    ax.legend(loc="upper right")
    ax.set_title("Static friction (u_start) vs sliding friction (u_stop): the gap is the stick-slip cause",
                 loc="left", fontweight="bold")
    ax.grid(axis="y", visible=False)
    fig.suptitle(f"Friction threshold ramps ({CONDITION}).   circle = u_start (peak effort, "
                 "motion detected), dashed line;   square = u_stop (motion stopped), dotted line",
                 fontsize=11, x=0.01, ha="left")
    p = os.path.join(outdir, "thresholds.png")
    fig.savefig(p)
    plt.close(fig)
    return p


# ---------------------------------------------------------------- steering metrics
def law_u(e_deg, P):
    """Static loop law without I and D: zero inside the deadband."""
    e = np.asarray(e_deg, dtype=float)
    u = np.sign(e) * P["sff"] + P["skp"] * np.radians(e)
    u = np.where(np.abs(e) < P["sdb"], 0.0, u)
    return np.clip(u, -P["scap"], P["scap"])


def err_needed(u_thr, P):
    """Smallest |e| (deg) at which the static law reaches |u| >= u_thr."""
    if u_thr is None:
        return float("nan")
    if u_thr > P["scap"]:
        return float("inf")
    if P["sff"] >= u_thr:
        return P["sdb"]
    if P["skp"] <= 0:
        return float("inf")
    return max(P["sdb"], math.degrees((u_thr - P["sff"]) / P["skp"]))


def step_metrics(seg, tab, P):
    t, tgt, sp, th, u = seg["t"], seg["tgt_deg"], seg["sp_deg"], seg["theta_deg"], seg["u_s"]
    ch = [0] + [i for i in range(1, len(t)) if abs(tgt[i] - tgt[i - 1]) > 1e-6]
    steps = []
    for k, i0 in enumerate(ch):
        i1 = ch[k + 1] if k + 1 < len(ch) else len(t)
        if i1 - i0 < 3:
            continue
        ts, te = t[i0], (t[i1] if i1 < len(t) else t[-1] + 0.02)
        sl = slice(i0, i1)
        tt, thh, uu, spp = t[sl], th[sl], u[sl], sp[sl]
        target = tgt[i0]
        th0 = th[i0]
        d = target - th0
        sgn = 1.0 if d >= 0 else -1.0
        rise = float("nan")
        if abs(d) >= 0.8:
            a10 = np.nonzero(sgn * (thh - (th0 + 0.1 * d)) >= 0)[0]
            a90 = np.nonzero(sgn * (thh - (th0 + 0.9 * d)) >= 0)[0]
            if len(a10) and len(a90):
                rise = tt[a90[0]] - tt[a10[0]]
        os_deg = max(0.0, float(np.max(sgn * (thh - target)))) if abs(d) >= 0.3 else float("nan")
        os_pct = 100 * os_deg / abs(d) if abs(d) >= 0.3 else float("nan")
        w = tt >= te - FINAL_WIN
        sp_f = spp[-1]
        th_f = float(np.mean(thh[w]))
        e_f = sp_f - th_f
        u_f = float(np.mean(uu[w]))
        half = tt >= ts + (te - ts) / 2
        swing = float(np.ptp(thh[half])) if np.any(half) else float("nan")
        nz = np.sign(uu[np.abs(uu) > 1e-4])
        rev = int(np.sum(nz[1:] != nz[:-1])) if len(nz) > 1 else 0
        # stopped = theta p-p over the last 0.3 s below 0.25 deg (pot resolution ~0.07 deg)
        wr = tt >= te - 0.3
        rest_pp = float(np.ptp(thh[wr])) if np.any(wr) else float("nan")
        b = band(tab, "steer", "+" if e_f >= 0 else "-")
        u_start = b[1] if b else None
        if abs(e_f) < P["sdb"]:
            status = "in deadband"
        elif abs(u_f) < 1e-3 and abs(e_f) < P["sdb"] + SDB_HYST:
            status = "held by deadband hysteresis"
        elif rest_pp >= 0.25:
            status = "still moving"
        elif u_start is not None and abs(u_f) < u_start:
            status = "STALLED |u|<u_start"
        else:
            status = "stopped |u|>=u_start"
        steps.append(dict(step=len(steps) + 1, t_start=ts, t_end=te, target=target,
                          theta0=th0, step_deg=d, rise_s=rise, overshoot_deg=os_deg,
                          overshoot_pct=os_pct, sp_final=sp_f, theta_final=th_f,
                          e_final=e_f, u_final=u_f, late_swing_deg=swing, rest_pp_deg=rest_pp, u_reversals=rev,
                          status=status))
    return steps


SHORT_COL = {"STALLED |u|<u_start": RED, "held by deadband hysteresis": YELLOW}


def is_short(st):
    return st["status"] in SHORT_COL


def config_label(P):
    s = f"skp {P['skp']:g}  ski {P['ski']:g}  skd {P['skd']:g}  sff {P['sff']:g}  sdb {P['sdb']:g}"
    if abs(P["srate"] - 1.0) > 1e-9 or abs(P["scap"] - 0.30) > 1e-9:
        s += f"  srate {P['srate']:g}  scap {P['scap']:g}"
    return s


def summarize(runs, tab):
    rows = []
    for r in runs:
        st = r["steps"]
        P = r["P"]
        bp, bm = band(tab, "steer", "+"), band(tab, "steer", "-")
        fe = [abs(s["e_final"]) for s in st]
        ri = [s["rise_s"] for s in st if not math.isnan(s["rise_s"])]
        os_ = [s["overshoot_deg"] for s in st if not math.isnan(s["overshoot_deg"])]
        osp = [s["overshoot_pct"] for s in st if not math.isnan(s["overshoot_pct"])]
        rows.append(dict(
            config=r["id"], pick="FINAL" if r["pick"] else "", start_local=r["clock"],
            cmd=r["cmd"], skp=P["skp"], ski=P["ski"], skd=P["skd"],
            sff=P["sff"], sdb=P["sdb"], n_steps=len(st),
            n_stalled=sum(s["status"].startswith("STALLED") for s in st),
            n_hyst_hold=sum(s["status"].startswith("held") for s in st),
            mean_abs_e_final=float(np.mean(fe)) if fe else float("nan"),
            max_abs_e_final=float(np.max(fe)) if fe else float("nan"),
            max_overshoot_deg=max(os_) if os_ else float("nan"),
            max_overshoot_pct=max(osp) if osp else float("nan"),
            mean_rise_s=float(np.mean(ri)) if ri else float("nan"),
            max_late_swing_deg=max(s["late_swing_deg"] for s in st) if st else float("nan"),
            max_u_reversals=max(s["u_reversals"] for s in st) if st else 0,
            e_breakaway_left=err_needed(bp[1] if bp else None, P),
            e_breakaway_right=err_needed(bm[1] if bm else None, P),
            e_stop_left=err_needed(bp[0] if bp else None, P),
            e_stop_right=err_needed(bm[0] if bm else None, P)))
    return rows


def fmt(v, nd=3):
    if isinstance(v, float):
        if math.isnan(v):
            return ""
        if math.isinf(v):
            return "inf"
        return f"{v:.{nd}f}"
    return str(v)


def write_csv(path, rows):
    if not rows:
        return
    with open(path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        w.writeheader()
        for r in rows:
            w.writerow({k: fmt(v, 4) for k, v in r.items()})


# ---------------------------------------------------------------- figure 2
def fig_steer(runs, summ, tab, outdir):
    n = len(runs)
    fig = plt.figure(figsize=(15, 2.75 * n + 0.6), layout="constrained")
    sfs = fig.subfigures(n, 1) if n > 1 else [fig.subfigures(1, 1)]
    for r, sm, sf in zip(runs, summ, np.atleast_1d(sfs)):
        s, P = r["seg"], r["P"]
        a1, a2 = sf.subplots(1, 2, sharex=True, gridspec_kw=dict(width_ratios=[1.2, 1]))
        t = s["t"]
        a1.fill_between(t, s["sp_deg"] - P["sdb"], s["sp_deg"] + P["sdb"], color="#9a9a9a",
                        alpha=0.18, lw=0, label=f"sp +/- sdb ({P['sdb']:g} deg)")
        a1.plot(t, s["tgt_deg"], color="#9a9a9a", lw=1.1, ls="--", label="tgt")
        a1.plot(t, s["sp_deg"], color=INK, lw=1.0, label="sp (rate-limited)")
        a1.plot(t, s["theta_deg"], color=BLUE, lw=2.0, label="theta (measured)")
        amp = max(1.0, float(np.max(np.abs(s["tgt_deg"]))))
        lo = min(float(np.min(s["theta_deg"])), -amp)
        hi = max(float(np.max(s["theta_deg"])), amp)
        pad = 0.18 * (hi - lo)
        a1.set_ylim(lo - pad, hi + pad * 1.6)
        for st in r["steps"]:
            for a in (a1, a2):
                a.axvline(st["t_start"], color="#bdbdbd", lw=0.8, zorder=0)
            bad = is_short(st)
            xm = st["t_end"] - FINAL_WIN / 2
            a1.plot(xm, st["theta_final"], "D", ms=7, color=SHORT_COL.get(st["status"], INK),
                    mec="white", mew=1.0, zorder=6)
            # (annotate() with offset points breaks inside SubFigure on mpl 3.5)
            up = st["e_final"] <= 0
            tr = mtransforms.offset_copy(a1.transData, fig=fig, x=0, y=8 if up else -8,
                                         units="points")
            a1.text(xm, st["theta_final"], f"e {st['e_final']:+.2f}", transform=tr,
                    ha="center", va="bottom" if up else "top", fontsize=7.5,
                    color=INK, fontweight="bold" if bad else "normal")
        a1.set_ylabel("steering angle (deg, + left)")
        a1.set_xlabel("time since sq start (s)")
        if r is runs[0]:
            a1.legend(loc="upper right", ncol=4, fontsize=7.5)
        shade_bands(a2, tab, "steer")
        a2.axhline(0, color=INK2, lw=0.8)
        a2.plot(t, s["u_s"], color=VIOLET, lw=1.5, label="u_s (steering effort)")
        a2.set_ylim(-P["scap"] - 0.04, P["scap"] + 0.09)
        a2.set_ylabel("u_s effort (+ left)")
        a2.set_xlabel("time since sq start (s)")
        if r is runs[0]:
            a2.legend(loc="upper right", ncol=2, fontsize=7.5)
        title = (f"{'[FINAL PICK]  ' if r['pick'] else ''}{r['id']} {r['clock']}  [{r['cmd']}]  "
                 f"{config_label(P)}\n"
                 f"mean|e_final| {fmt(sm['mean_abs_e_final'], 2)} deg, max {fmt(sm['max_abs_e_final'], 2)}"
                 f"   max OS {fmt(sm['max_overshoot_deg'], 2)} deg ({fmt(sm['max_overshoot_pct'], 0)}%)"
                 f"   mean rise {fmt(sm['mean_rise_s'], 2)} s   max late swing "
                 f"{fmt(sm['max_late_swing_deg'], 2)} deg   stalled {sm['n_stalled']}/{sm['n_steps']}"
                 f"   hyst-hold {sm['n_hyst_hold']}/{sm['n_steps']}")
        sf.suptitle(title, x=0.005, ha="left", fontsize=9.5, fontweight="bold", linespacing=1.4,
                    color=GREEN if r["pick"] else INK)
        if r["pick"]:
            for a in (a1, a2):
                for sp_ in a.spines.values():
                    sp_.set_edgecolor(GREEN)
                    sp_.set_linewidth(2.0)
    fig.suptitle("Steering square-wave runs in run order (legend in the first row).  "
                 "e = sp - theta (deg), rise = 10-90 %, late swing = theta p-p over the 2nd half of a step.\n"
                 f"Diamond = rest point (mean of last {FINAL_WIN:g} s of step): red = stalled with "
                 "0 < |u| < u_start,  yellow = stopped at sdb < |e| < sdb+0.25 with u = 0 (deadband "
                 "hysteresis),  black = other.\nGreen frame and title = final pick."
                 , x=0.005, ha="left", fontsize=10.5)
    p = os.path.join(outdir, "steer_tuning.png")
    fig.savefig(p)
    plt.close(fig)
    return p


# ---------------------------------------------------------------- figure 3
def fig_err_out(runs, summ, tab, outdir):
    n = len(runs)
    nc = min(4, n)
    nr = int(math.ceil(n / nc))
    allE = [abs(st["e_final"]) for r in runs for st in r["steps"]]
    fin = [v for sm in summ for v in (sm["e_breakaway_left"], sm["e_breakaway_right"])
           if not math.isinf(v) and not math.isnan(v)]
    xl = min(10.0, max(2.5, 1.35 * max(allE + [0]), 1.25 * max(fin + [0])))
    fig = plt.figure(figsize=(max(4.0 * nc, 16.0), 3.45 * nr + 1.2), layout="constrained")
    gs = fig.add_gridspec(nr + 1, nc, height_ratios=[1.0] * nr + [0.16])
    axs = np.empty((nr, nc), dtype=object)
    for k in range(nr * nc):
        axs[k // nc, k % nc] = fig.add_subplot(gs[k // nc, k % nc],
                                               sharex=axs[0, 0], sharey=axs[0, 0])
    ee = np.linspace(-xl, xl, 2001)
    bp, bm = band(tab, "steer", "+"), band(tab, "steer", "-")
    for k, ax in enumerate(axs.flat):
        if k >= n:
            ax.set_visible(False)
            continue
        r, sm = runs[k], summ[k]
        s, P = r["seg"], r["P"]
        e = s["sp_deg"] - s["theta_deg"]
        u = s["u_s"]
        ax.axvspan(-P["sdb"], P["sdb"], color="#9a9a9a", alpha=0.18, lw=0)
        shade_bands(ax, tab, "steer", label=(k == 0))
        ax.axhline(0, color=INK2, lw=0.7)
        ax.axvline(0, color=INK2, lw=0.7)
        inside = np.abs(e) <= xl
        ax.plot(e[inside], u[inside], "o", ms=2.6, color=BLUE, alpha=0.35, mew=0,
                label="(e, u_s) samples, 50 Hz" if k == 0 else None)
        ul = law_u(ee, P)
        for sgn in (1, -1):
            m = sgn * ee >= P["sdb"]
            ax.plot(ee[m], ul[m], color=INK, lw=2.0,
                    label="static law sign(e)*sff + skp*e (no I/D)" if (k == 0 and sgn == 1) else None)
        stalled = []
        for st in r["steps"]:
            ex = float(np.clip(st["e_final"], -xl, xl))
            ax.plot(ex, st["u_final"], "D", ms=8, color=SHORT_COL.get(st["status"], INK),
                    mec="white", mew=1.2, zorder=6)
            if is_short(st):
                stalled.append(st)
        # label stalled rest points, stacked so they do not collide
        for i, st in enumerate(sorted(stalled, key=lambda z: z["e_final"])):
            ex = float(np.clip(st["e_final"], -xl, xl))
            left = ex < 0
            # put labels in the empty quadrant: e<0 points label upper-left, e>0 lower-right
            yt = (0.79 - 0.075 * i) if left else (0.06 + 0.075 * i)
            why = "|u|<u_start" if st["status"].startswith("STALLED") else "hyst."
            short = np.sign(st["e_final"]) == np.sign(st["step_deg"])
            ax.annotate(f"{'R' if st['step_deg'] < 0 else 'L'}-going, "
                        f"{'short' if short else 'overshot'} {abs(st['e_final']):.2f} deg, "
                        f"u {st['u_final']:+.3f} ({why})",
                        (ex, st["u_final"]), xycoords="data",
                        xytext=(0.03 if left else 0.97, yt), textcoords="axes fraction",
                        ha="left" if left else "right", va="center", fontsize=6.8, color=INK,
                        bbox=dict(boxstyle="square,pad=0.1", fc="white", ec="none", alpha=0.85),
                        arrowprops=dict(arrowstyle="-", color=INK2, lw=0.6))
        for v, b in ((sm["e_breakaway_left"], bp), (-sm["e_breakaway_right"], bm)):
            if b is None or math.isnan(v):
                continue
            if math.isinf(v):
                continue
            ax.axvline(v, color=RED, lw=1.0, ls="--")
        nout = int(np.sum(~inside))
        txt = (f"break-away needs e >= {fmt(sm['e_breakaway_left'], 2)} (L) / "
               f"<= -{fmt(sm['e_breakaway_right'], 2)} (R) deg\n"
               f"stalled {sm['n_stalled']}  hyst-hold {sm['n_hyst_hold']}  (of {sm['n_steps']})   "
               f"mean|e_f| {fmt(sm['mean_abs_e_final'], 2)} deg"
               + (f"\n{nout} samples beyond +/-{xl:.1f} deg not shown" if nout else ""))
        ax.text(0.02, 0.98, txt, transform=ax.transAxes, va="top", ha="left", fontsize=7.2,
                color=INK, bbox=dict(boxstyle="square,pad=0.2", fc="white", ec="none", alpha=0.85))
        ax.set_title(f"{'[FINAL PICK] ' if r['pick'] else ''}{r['id']} {r['clock']} [{r['cmd']}]\n"
                     f"{config_label(P)}", loc="left", fontsize=8.5,
                     color=GREEN if r["pick"] else INK, fontweight="bold" if r["pick"] else "normal")
        if r["pick"]:
            for sp_ in ax.spines.values():
                sp_.set_visible(True)
                sp_.set_edgecolor(GREEN)
                sp_.set_linewidth(2.0)
        ax.set_xlim(-xl, xl)
        ax.set_ylim(-P["scap"] - 0.03, P["scap"] + 0.03)
        if k % nc == 0:
            ax.set_ylabel("u_s effort (+ left)")
        if k // nc == nr - 1 or k + nc >= n:
            ax.set_xlabel("e = sp - theta (deg)")
            ax.tick_params(labelbottom=True)
    axs.flat[0].plot([], [], "D", ms=7, color=RED, mec="white", label="rest point: stalled, 0<|u|<u_start")
    axs.flat[0].plot([], [], "D", ms=7, color=YELLOW, mec="white",
                     label="rest point: u=0, sdb<|e|<sdb+0.25 (hysteresis)")
    axs.flat[0].plot([], [], "D", ms=7, color=INK, mec="white", label="rest point: other")
    axs.flat[0].plot([], [], color=RED, ls="--", lw=1, label="error needed for break-away (law = u_start)")
    axs.flat[0].axvspan(0, 0, color="#9a9a9a", alpha=0.18, label="deadband |e| < sdb")
    h, l = axs.flat[0].get_legend_handles_labels()
    axl = fig.add_subplot(gs[nr, :])
    axl.axis("off")
    axl.legend(h, l, loc="center", ncol=4, fontsize=8)
    fig.suptitle("Error vs steering effort per configuration: where the loop output drops into the "
                 "friction band, the wheel stalls short of target", x=0.005, ha="left", fontsize=11,
                 fontweight="bold")
    p = os.path.join(outdir, "error_vs_output.png")
    fig.savefig(p)
    plt.close(fig)
    return p


# ---------------------------------------------------------------- figure 4
def drive_metrics(seg):
    t, vt, vr, v = seg["t"], seg["vtgt"], seg["vref"], seg["v"]
    ch = [0] + [i for i in range(1, len(t)) if abs(vt[i] - vt[i - 1]) > 1e-6]
    out = []
    for k, i0 in enumerate(ch):
        i1 = ch[k + 1] if k + 1 < len(ch) else len(t)
        if i1 - i0 < 5:
            continue
        sl = slice(i0, i1)
        tt = t[sl]
        late = tt >= tt[0] + 0.5 * (tt[-1] - tt[0])
        err = (v[sl] - vr[sl])[late]
        tgt = vt[i0]
        os_ = float(np.max(np.sign(tgt) * (v[sl] - tgt))) if abs(tgt) > 1e-3 else float("nan")
        out.append(dict(vtgt=tgt, mean_err=float(np.mean(err)), ripple=float(np.std(v[sl][late])),
                        overshoot=max(0.0, os_) if not math.isnan(os_) else os_))
    return out


def encoder_dropouts(seg, u_min=0.06, group_s=0.3):
    """Tick steps against the effort sign (|u_d| >= u_min), grouped within group_s.

    Returns [dict(t0, t1, epoch, count, dir, nsteps)], count = tick count right after
    the first backward step (absolute encoder count)."""
    t, tk, ud = seg["t"], seg["ticks"], seg["u_d"]
    back = [i for i in range(1, len(t))
            if tk[i] != tk[i - 1] and abs(ud[i]) >= u_min and np.sign(tk[i] - tk[i - 1]) != np.sign(ud[i])]
    eps = []
    for i in back:
        if eps and t[i] - eps[-1]["t1"] <= group_s:
            eps[-1]["t1"] = t[i]
            eps[-1]["nsteps"] += 1
        else:
            eps.append(dict(t0=t[i - 1], t1=t[i], count=int(tk[i]), dir=int(np.sign(ud[i])),
                            nsteps=1, epoch=seg["epoch0"] + t[i]))
    return eps


def shade_dropouts(ax, eps, label=False):
    for k, e in enumerate(eps):
        ax.axvspan(e["t0"], e["t1"] + 0.02, color=RED, alpha=0.22, lw=0,
                   label=("encoder dropout (tick steps against u_d sign)" if label and k == 0 else None))


def fig_drive(druns, tab, outdir):
    n = len(druns)
    alleps = []
    fig = plt.figure(figsize=(16, 2.9 * n + 3.6), layout="constrained")
    sfs = fig.subfigures(n + 1, 1, height_ratios=[2.9] * n + [3.2])
    for r, sf in zip(druns, sfs[:n]):
        s, P = r["seg"], r["P"]
        eps = encoder_dropouts(s)
        for e in eps:
            e["run"] = r["id"]
            w = (s["t"] >= e["t0"]) & (s["t"] <= e["t1"] + 0.3)
            e["u_peak"] = float(np.max(np.abs(s["u_d"][w])))
            w2 = (s["t"] >= e["t1"]) & (s["t"] <= e["t1"] + 0.6)
            e["v_over"] = float(np.max(e["dir"] * (s["v"][w2] - s["vref"][w2]))) if np.any(w2) else float("nan")
        alleps += eps
        a1, a2, a3 = sf.subplots(1, 3, sharex=True, gridspec_kw=dict(width_ratios=[1.15, 1, 0.85]))
        t = s["t"]
        shade_dropouts(a1, eps, label=True)
        a1.plot(t, s["vtgt"], color="#9a9a9a", ls="--", lw=1.1, label="vtgt")
        a1.plot(t, s["vref"], color=INK, lw=1.0, label="vref (ramped)")
        a1.plot(t, s["v"], color=BLUE, lw=2.0, label="v (measured)")
        vlo = min(float(np.min(s["v"])), float(np.min(s["vtgt"])), 0.0)
        vhi = max(float(np.max(s["v"])), float(np.max(s["vtgt"])), 0.0)
        pad = 0.15 * (vhi - vlo + 1e-3)
        a1.set_ylim(vlo - pad, vhi + 3.2 * pad)
        for e in eps:
            a1.text((e["t0"] + e["t1"]) / 2, vhi + 1.2 * pad, f"{e['count']}", ha="center",
                    va="bottom", fontsize=7.5, color=INK, fontweight="bold")
        a1.set_ylabel("speed (m/s)")
        a1.set_xlabel("time since dv start (s)")
        if r is druns[0]:
            a1.legend(loc="upper left", ncol=4, fontsize=7.2)
        shade_dropouts(a2, eps)
        shade_bands(a2, tab, "drive")
        cap = P.get("dcap", 0.3)
        for c in (cap, -cap):
            a2.axhline(c, color=INK2, lw=0.9, ls="--")
        a2.text(0.995, -cap, f"-dcap {cap:g}", transform=a2.get_yaxis_transform(), ha="right",
                va="bottom", fontsize=7, color=INK2)
        a2.axhline(0, color=INK2, lw=0.8)
        a2.plot(t, s["u_d"], color=VIOLET, lw=1.5, label="u_d (drive effort)")
        a2.set_ylim(-cap - 0.05, cap + 0.10)
        a2.set_ylabel("u_d effort (+ fwd)")
        a2.set_xlabel("time since dv start (s)")
        if r is druns[0]:
            a2.legend(loc="lower left", ncol=1, fontsize=7.2)
        shade_dropouts(a3, eps)
        a3.plot(t, s["ticks"], color=INK, lw=1.4, drawstyle="steps-post")
        a3.set_ylabel("encoder count (ticks, absolute)")
        a3.set_xlabel("time since dv start (s)")
        dm = drive_metrics(s)
        mt = "  ".join(f"[{d['vtgt']:+.2f}: err {d['mean_err']:+.3f}, ripple {d['ripple']:.3f},"
                       f" OS {fmt(d['overshoot'], 2)}]" for d in dm if abs(d["vtgt"]) > 1e-3)
        title = (f"{r['id']} {r['clock']}  [{r['cmd']}]  dkp {P['dkp']:g}  dki {P['dki']:g}  "
                 f"dkff {P['dkff']:g}  dff {P['dff']:g}  dacc {P.get('dacc', 0):g}  |  "
                 f"dropouts {len(eps)}  |  {mt} m/s")
        sf.suptitle(title, x=0.005, ha="left", fontsize=9, fontweight="bold")
    # summary: count at each dropout episode
    sfb = sfs[n]
    ax, axt = sfb.subplots(1, 2, gridspec_kw=dict(width_ratios=[1.6, 1]))
    axt.axis("off")
    if alleps:
        idx = np.arange(1, len(alleps) + 1)
        cnt = np.array([e["count"] for e in alleps])
        dirs = np.array([e["dir"] for e in alleps])
        for dval, col, lab in ((1, BLUE, "forward (u_d > 0)"), (-1, ORANGE, "reverse (u_d < 0)")):
            m = dirs == dval
            if np.any(m):
                ax.plot(idx[m], cnt[m], "o-", color=col, ms=8, mec="white", mew=1.2, lw=1.2, label=lab)
        for i in range(len(alleps)):
            # offset text via offset_copy: annotate(offset points) fails in SubFigure on mpl 3.5
            fw = dirs[i] > 0     # label on the side away from the line
            ax.text(idx[i], cnt[i], f"{cnt[i]}", fontsize=8, color=INK, ha="right" if fw else "left",
                    va="bottom", transform=mtransforms.offset_copy(ax.transData, fig=fig,
                                                                     x=-5 if fw else 5, y=5, units="points"))
        spac = []
        for i in range(1, len(alleps)):
            if dirs[i] == dirs[i - 1]:
                dd = abs(int(cnt[i] - cnt[i - 1]))
                spac.append(dd)
                fw = dirs[i] > 0
                ax.text((idx[i] + idx[i - 1]) / 2, (cnt[i] + cnt[i - 1]) / 2, f"{dd}",
                        fontsize=7, color=INK2, ha="left" if fw else "right", va="top",
                        transform=mtransforms.offset_copy(ax.transData, fig=fig, x=4 if fw else -4,
                                                          y=-4, units="points"))
        ax.set_xlabel("dropout episode # (time order, all dv runs)")
        ax.set_ylabel("encoder count at episode (ticks)")
        ax.set_xticks(idx)
        ax.legend(loc="upper left")
        ax.set_title("Encoder count at each dropout episode (grey numbers = spacing in counted ticks)",
                     loc="left", fontweight="bold")
        uniq = sorted(set(spac))
        lines = [f"episodes: {len(alleps)}  (forward {int(np.sum(dirs > 0))}, reverse {int(np.sum(dirs < 0))})",
                 f"spacing between same-direction episodes: {', '.join(map(str, uniq)) or '-'} ticks",
                 "wheel turn = 36 ticks (encoder spec)",
                 f"peak |u_d| within 0.3 s of an episode: {min(e['u_peak'] for e in alleps):.2f}"
                 f" .. {max(e['u_peak'] for e in alleps):.2f}",
                 f"max v - vref within 0.6 s after an episode: "
                 f"{np.nanmin([e['v_over'] for e in alleps]):+.2f} .. {np.nanmax([e['v_over'] for e in alleps]):+.2f} m/s",
                 "",
                 "detection: tick step opposite to sign(u_d)",
                 "with |u_d| >= 0.06; steps within 0.3 s grouped",
                 "",
                 "during each episode the measured v reads ~0 or",
                 "against the push direction while u_d is applied."]
        axt.text(0.0, 0.95, "\n".join(lines), va="top", ha="left", fontsize=9, color=INK,
                 transform=axt.transAxes)
    else:
        ax.axis("off")
        axt.text(0.0, 0.9, "no encoder dropout episodes detected", fontsize=10, transform=axt.transAxes)
    fig.suptitle(f"Drive speed runs (dv), {CONDITION}.  Red spans = encoder dropout episodes "
                 "(number above = encoder count).  err = mean(v - vref), ripple = std(v) over the late half of "
                 "each target", x=0.005, ha="left", fontsize=11)
    p = os.path.join(outdir, "drive_tuning.png")
    fig.savefig(p)
    plt.close(fig)
    return p, alleps


# ---------------------------------------------------------------- main
def main(argv):
    global CONDITION
    pick = {}
    pos = []
    it = iter(argv[1:])
    for a in it:
        if a.startswith("--condition"):
            CONDITION = a.split("=", 1)[1] if a.startswith("--condition=") else next(it, "")
        elif a.startswith("--pick"):
            spec = a.split("=", 1)[1] if a.startswith("--pick=") else next(it, "")
            for kv in spec.split(","):
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    pick[k.strip()] = float(v)
        else:
            pos.append(a)
    if not pos:
        print(__doc__)
        return 2
    d = pos[0]
    outdir = pos[1] if len(pos) > 1 else d
    os.makedirs(outdir, exist_ok=True)
    T = load_telemetry(os.path.join(d, "telemetry.csv"))
    events = load_events(os.path.join(d, "events.txt"))
    cmds, results = walk_events(events)
    segs = attach_commands(segments(T), cmds)
    tab = threshold_table(results)

    # ramps with their R result
    used = set()
    ramps = []
    for s in segs:
        if s["mode"] not in (3, 5) or s["cmd"] is None:
            continue
        kind = "drive" if s["mode"] == 5 else "steer"
        sign = s["cmd"]["name"][-1]
        res = None
        for i, rr in enumerate(results):
            if i in used or not rr["kind"].startswith(kind) or rr["sign"] != sign:
                continue
            if rr["t"] >= s["cmd"]["t"] and rr["t"] <= s["epoch1"] + 2.0:
                res = rr
                used.add(i)
                break
        ramps.append(dict(key=(kind, sign), seg=s, res=res))

    runs, druns = [], []
    for s in segs:
        if s["cmd"] is None:
            continue
        if s["mode"] == 2:
            P = s["cmd"]["params"]
            ispick = bool(pick) and all(abs(P.get(k, float("nan")) - v) < 1e-6 for k, v in pick.items())
            runs.append(dict(id=f"C{len(runs) + 1}", cmd=s["cmd"]["text"], P=P, seg=s, pick=ispick,
                             clock=time.strftime("%H:%M:%S", time.localtime(s["cmd"]["t"]))))
        elif s["mode"] == 4:
            druns.append(dict(id=f"D{len(druns) + 1}", cmd=s["cmd"]["text"], P=s["cmd"]["params"], seg=s,
                              clock=time.strftime("%H:%M:%S", time.localtime(s["cmd"]["t"]))))
    for r in runs:
        r["steps"] = step_metrics(r["seg"], tab, r["P"])
    summ = summarize(runs, tab)

    outs = []
    ff = {}
    picks = [r for r in runs if r["pick"]]
    if picks:
        ff["steer"] = (picks[-1]["P"]["sff"], "sff")
    if druns:
        ff["drive"] = (druns[-1]["P"]["dff"], "dff")
    p = fig_thresholds(ramps, results, tab, outdir, ff)
    if p:
        outs.append(p)
    if runs:
        outs.append(fig_steer(runs, summ, tab, outdir))
        outs.append(fig_err_out(runs, summ, tab, outdir))
        steps_rows = []
        for r in runs:
            for st in r["steps"]:
                row = dict(config=r["id"], cmd=r["cmd"], skp=r["P"]["skp"], ski=r["P"]["ski"],
                           skd=r["P"]["skd"], sff=r["P"]["sff"], sdb=r["P"]["sdb"])
                row.update(st)
                steps_rows.append(row)
        write_csv(os.path.join(outdir, "steer_metrics.csv"), steps_rows)
        write_csv(os.path.join(outdir, "steer_summary.csv"), summ)
        outs += [os.path.join(outdir, "steer_metrics.csv"), os.path.join(outdir, "steer_summary.csv")]
    alleps = []
    if druns:
        p, alleps = fig_drive(druns, tab, outdir)
        outs.append(p)

    # console report
    print("thresholds (mean |u|):")
    for k in [("drive", "+"), ("drive", "-"), ("steer", "+"), ("steer", "-")]:
        if k in tab:
            print(f"  {k[0]:5s} {k[1]}  u_start {np.mean(tab[k]['start']):.3f}  "
                  f"u_stop {np.mean(tab[k]['stop']):.3f}  (n={len(tab[k]['start'])})")
    if summ:
        hdr = ("cfg", "pick", "time", "cmd", "skp", "ski", "skd", "sff", "mean|ef|", "max|ef|", "maxOS", "OS%",
               "rise", "swing", "stall", "hyst", "eBA_L", "eBA_R")
        print(" ".join(f"{h:>8s}" for h in hdr))
        for sm in summ:
            vals = (sm["config"], sm["pick"], sm["start_local"], sm["cmd"].replace("sq ", ""), sm["skp"], sm["ski"], sm["skd"], sm["sff"],
                    sm["mean_abs_e_final"], sm["max_abs_e_final"], sm["max_overshoot_deg"],
                    sm["max_overshoot_pct"], sm["mean_rise_s"], sm["max_late_swing_deg"],
                    f"{sm['n_stalled']}/{sm['n_steps']}", f"{sm['n_hyst_hold']}/{sm['n_steps']}", sm["e_breakaway_left"], sm["e_breakaway_right"])
            print(" ".join(f"{fmt(v, 2) if isinstance(v, float) else v:>8}" for v in vals))
    print(f"drive runs: {len(druns)}")
    for e in alleps:
        print(f"  dropout {e['run']} t={e['t0']:.2f}-{e['t1']:.2f} s dir {e['dir']:+d} count {e['count']} "
              f"steps {e['nsteps']} u_peak {e['u_peak']:.3f} v_over {e['v_over']:+.3f}")
    for o in outs:
        print("wrote", o)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
