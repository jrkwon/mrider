#!/usr/bin/env python3
# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""steer_pot_calib -- calibrate and monitor the steering pot through bench pot_check.

USAGE
-----
  # 1. the Teensy runs pot_check (firmware/bench, env pot_check); close any other serial monitor
  # 2. calibrate (the pot on the front RIGHT kingpin uses the vehicle 2 end angles by default)
  python3 firmware/bench/tools/steer_pot_calib.py --kingpin right
  # 3. monitor the wheel angle later with a saved calibration
  python3 firmware/bench/tools/steer_pot_calib.py --load steer_pot_calib_20261219_2300.json
  # 4. one position without the keys: hold the wheels still, prints the median and the spread
  python3 firmware/bench/tools/steer_pot_calib.py --seconds 3
  # 5. the math only, no Teensy: from raw values already recorded (c0, c_L, c_R)
  python3 firmware/bench/tools/steer_pot_calib.py --compute 3503 3709 3223
  python3 firmware/bench/tools/steer_pot_calib.py --selftest
  # options: --port /dev/ttyACM0  --theta-left 15.52 --theta-right -20.46  --log raw.csv
  #          --out-dir DIR (where s saves the JSON, default the current folder)

KEYS (no Enter)
  c  wheels straight -> c0        l  full left lock -> c_L       r  full right lock -> c_R
     (each key takes the median of the next 1 s of samples: hold the wheels still)
  s  save the calibration as JSON (date, git commit, values)     x  clear      q  quit

The tool only reads the lines pot_check prints ("raw NNNN ..."); it sends nothing to the Teensy,
so the sketch's own c/l/r records are not used. Calibration follows docs/design/calibration.md
§1.1-1.2: theta = k (raw - c0), k = (theta_L - theta_R) / (c_L - c_R).

WHERE THE VALUES GO: c_L, c_R and k into firmware/mitt_dbw/include/config/vehicle_config.h (the
tool prints the three lines). c0 does not: the zero service of the main firmware saves it in the
Teensy's EEPROM. The c0 taken here only checks the fit. Step by step (Korean):
docs/02_guide/01_firmware/05_steer_pot_guide.md chapter 3.

END ANGLES: by default the vehicle 2 values of the front RIGHT road wheel, measured 2026-11-28 by
the simulation team with lines and trigonometry, not an angle gauge
(ros2_ws/src/mitt_description/config/vehicles/vehicle2.yaml, commit c0b4828):
+15.52 deg at full left lock (outer wheel), -20.46 deg at full right lock (inner wheel).
--kingpin left mirrors them (+20.46 / -15.52): an assumption of left-right symmetry, not a
measurement. Measured angles go in with --theta-left / --theta-right.
"""

import argparse
import datetime as dt
import json
import os
import re
import select
import statistics
import subprocess
import sys
import time

ADC_MAX = 4095
RAIL_MARGIN = 40            # pot_check kRailMargin
HOLD_SAMPLES = 10           # 1 s at the 10 Hz print rate of pot_check
HOLD_SPREAD_WARN = 12       # counts: more than this while "holding still" means it moved
LINEARITY_WARN = 0.08       # per-side k differ by more than 8 % -> suspect R2 or the angles
ANGLES = {
    "right": (15.52, -20.46),
    "left": (20.46, -15.52),
}
LINE_RE = re.compile(r"raw\s+(\d+)\s+V\s+([\d.]+)\s+noise\s+(-?\d+)")


# ---------------------------------------------------------------- math (no I/O, see --selftest)
def compute(c0, cl, cr, theta_l, theta_r):
    """Return the calibration result and a list of warnings. Any of c0/cl/cr may be None."""
    out, warn = {}, []
    if cl is None or cr is None:
        return out, warn
    span = cl - cr
    out["span"] = span
    if span == 0:
        warn.append("c_L == c_R: the pot did not turn between the locks")
        return out, warn
    k = (theta_l - theta_r) / span
    out["k"] = k
    out["pot_deg_full_scale"] = abs(k) * (ADC_MAX + 1)
    out["c0_fit"] = round(cl - theta_l / k)     # the straight-ahead raw the end angles imply
    out["c0_valid"] = [min(cl, cr) + 1, max(cl, cr) - 1]    # outside: FAULT_ENCODER for good
    if span < 0:
        warn.append("raw grows toward the RIGHT lock: k is negative (fine, recorded as is)")
    for name, c in (("c_L", cl), ("c_R", cr)):
        if c <= RAIL_MARGIN or c >= ADC_MAX - RAIL_MARGIN:
            warn.append(f"{name}={c} is at a rail: the pot reaches its stop before the wheel")
    if c0 is None:
        return out, warn
    if not (min(cl, cr) < c0 < max(cl, cr)):
        warn.append("c0 is not between c_L and c_R: re-record (wheels straight)")
        return out, warn
    kl = theta_l / (cl - c0)
    kr = theta_r / (cr - c0)
    out["k_left"], out["k_right"] = kl, kr
    out["linearity"] = abs(kl - kr) / abs(k)
    out["theta_left_fit"] = k * (cl - c0)
    out["theta_right_fit"] = k * (cr - c0)
    out["zero_offset_deg"] = k * ((cl + cr) / 2 - c0)
    if out["linearity"] > LINEARITY_WARN:
        warn.append(
            f"left/right k differ {out['linearity'] * 100:.1f} %: straight set only roughly "
            f"(the end angles fit c0 = {out['c0_fit']}), a lock not reached, R2 still on, a bent "
            "pot curve, or end angles that do not belong to this kingpin")
    return out, warn


def vehicle_config_lines(cl, cr, theta_l, theta_r):
    """The three lines of the pot block in firmware/mitt_dbw/include/config/vehicle_config.h."""
    return [
        f"constexpr float kSteerPotDegPerCount = ({theta_l:.2f}f - ({theta_r:.2f}f)) / ({cl} - {cr});",
        f"constexpr uint16_t kSteerPotRawLeft = {cl};",
        f"constexpr uint16_t kSteerPotRawRight = {cr};",
    ]


def print_compute(c0, cl, cr, theta_l, theta_r):
    r, w = compute(c0, cl, cr, theta_l, theta_r)
    print(f"c0 {c0}  c_L {cl}  c_R {cr}   end angles L {theta_l:+.2f} / R {theta_r:+.2f} deg")
    if "k" in r:
        print(f"k {r['k']:.5f} deg/count   pot {r['pot_deg_full_scale']:.0f} deg over 0..4095")
        print(f"c0 that fits the end angles {r['c0_fit']}   valid c0 {r['c0_valid'][0]}..{r['c0_valid'][1]}")
    if "linearity" in r:
        print(f"k left {r['k_left']:.5f}  k right {r['k_right']:.5f}  differ {r['linearity'] * 100:.1f} %")
        print(f"angle at the locks with this c0: L {r['theta_left_fit']:+.2f}  R {r['theta_right_fit']:+.2f} deg")
    if "k" in r:
        print("vehicle_config.h:")
        for line in vehicle_config_lines(cl, cr, theta_l, theta_r):
            print("  " + line)
    for x in w:
        print("WARN " + x)


def selftest():
    # an ideal 300-deg pot on the right kingpin, centre 2700
    k_true = 300.0 / 4096
    c0 = 2700
    cl = round(c0 + 15.52 / k_true)
    cr = round(c0 - 20.46 / k_true)
    r, w = compute(c0, cl, cr, 15.52, -20.46)
    assert abs(r["k"] - k_true) / k_true < 0.01, r
    assert r["linearity"] < 0.01, r
    assert not w, w
    # reversed pot direction
    r, w = compute(c0, c0 - (cl - c0), c0 + (c0 - cr), 15.52, -20.46)
    assert r["k"] < 0 and any("negative" in x for x in w), (r, w)
    # R2 squeezes the top: left side compressed
    r, w = compute(c0, c0 + 150, cr, 15.52, -20.46)
    assert any("differ" in x for x in w), (r, w)
    # c0 outside the locks
    r, w = compute(100, cl, cr, 15.52, -20.46)
    assert any("not between" in x for x in w), w
    # the values in vehicle_config.h (2026-12-20 13:56) and the c0 the end angles imply
    r, w = compute(3503, 3709, 3223, 15.52, -20.46)
    assert abs(r["k"] - 0.07403) < 1e-5 and r["c0_fit"] == 3499, r
    assert r["c0_valid"] == [3224, 3708] and not w, (r, w)
    # line parser
    m = LINE_RE.search("raw 2718  V 2.190  noise   6  min 2716 max 2766  [---]")
    assert m and int(m.group(1)) == 2718 and int(m.group(3)) == 6
    print("selftest OK")


# ---------------------------------------------------------------- helpers
def git_commit():
    here = os.path.dirname(os.path.abspath(__file__))
    try:
        h = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=here,
                           capture_output=True, text=True, check=True).stdout.strip()
        dirty = subprocess.run(["git", "status", "--porcelain", "--", "firmware/bench"],
                               cwd=os.path.join(here, "..", "..", ".."),
                               capture_output=True, text=True).stdout.strip()
        return h + ("-dirty(bench)" if dirty else "")
    except Exception:
        return "unknown"


def bar(raw, lo, hi, marks, width=60):
    lo, hi = min(lo, raw), max(hi, raw)
    if hi <= lo:
        hi = lo + 1
    cells = ["-"] * width
    pos = lambda v: max(0, min(width - 1, round((v - lo) * (width - 1) / (hi - lo))))
    for ch, v in marks:
        if v is not None:
            cells[pos(v)] = ch
    cells[pos(raw)] = "#"
    return f"{lo:4d} [{''.join(cells)}] {hi:4d}"


class Port:
    """pyserial with reconnect (usbip on WSL drops the Teensy now and then)."""

    def __init__(self, path):
        self.path, self.s, self.buf = path, None, b""

    def ensure(self):
        if self.s is not None:
            return True
        try:
            import serial
            self.s = serial.Serial(self.path, 115200, timeout=0)
            self.buf = b""
            return True
        except Exception:
            self.s = None
            return False

    def lines(self):
        if not self.ensure():
            return None
        try:
            self.buf += self.s.read(4096)
        except Exception:
            try:
                self.s.close()
            except Exception:
                pass
            self.s = None
            return None
        *done, self.buf = self.buf.split(b"\n")
        return [d.decode(errors="replace") for d in done]

    def fileno(self):
        return self.s.fileno() if self.s is not None else None


# ---------------------------------------------------------------- main loop
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--kingpin", choices=("right", "left"), default="right")
    ap.add_argument("--theta-left", type=float, help="measured wheel angle at full left lock, deg (> 0)")
    ap.add_argument("--theta-right", type=float, help="measured wheel angle at full right lock, deg (< 0)")
    ap.add_argument("--load", help="a JSON saved by this tool: monitor with its c0, c_L, c_R, k")
    ap.add_argument("--log", help="append every sample to this CSV (t, raw, volts, noise, angle)")
    ap.add_argument("--seconds", type=float, help="run this long without a keyboard, then summarise")
    ap.add_argument("--out-dir", default=".", help="folder for the JSON that s saves")
    ap.add_argument("--compute", nargs=3, type=int, metavar=("C0", "C_L", "C_R"),
                    help="no Teensy: print k, the fit and the vehicle_config.h lines for these values")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        selftest()
        return

    st = {"c0": None, "cl": None, "cr": None, "spread": {}}
    theta_l, theta_r = ANGLES[a.kingpin]
    angle_src = f"vehicle 2 front-right placeholder ({a.kingpin} kingpin)"
    if a.load:
        with open(a.load) as f:
            j = json.load(f)
        st.update(c0=j["c0"], cl=j["c_L"], cr=j["c_R"])
        theta_l, theta_r = j["theta_L_deg"], j["theta_R_deg"]
        angle_src = f"loaded {os.path.basename(a.load)}"
        a.kingpin = j.get("kingpin", a.kingpin)
    if a.theta_left is not None:
        theta_l, angle_src = a.theta_left, "measured (command line)"
    if a.theta_right is not None:
        theta_r, angle_src = a.theta_right, "measured (command line)"

    if a.compute:
        print_compute(*a.compute, theta_l, theta_r)
        return

    port = Port(a.port)
    logf = open(a.log, "a") if a.log else None
    msgs = []
    pending = None          # (key, [samples])
    cur = {"raw": None, "v": 0.0, "noise": -1}
    seen = {"min": None, "max": None, "n": 0, "rail": 0, "all": []}
    t_start = time.time()
    interactive = a.seconds is None and sys.stdin.isatty()

    def say(m):
        msgs.append(time.strftime("%H:%M:%S ") + m)
        del msgs[:-8]

    def save():
        r, w = compute(st["c0"], st["cl"], st["cr"], theta_l, theta_r)
        if st["c0"] is None or "k" not in r:
            say("save: record c, l and r first")
            return
        name = os.path.join(a.out_dir, time.strftime("steer_pot_calib_%Y%m%d_%H%M%S.json"))
        rec = {
            "date": dt.datetime.now().isoformat(timespec="seconds"),
            "firmware_commit": git_commit(), "sketch": "firmware/bench pot_check",
            "kingpin": a.kingpin, "port": a.port,
            "c0": st["c0"], "c_L": st["cl"], "c_R": st["cr"], "hold_spread": st["spread"],
            "theta_L_deg": theta_l, "theta_R_deg": theta_r, "theta_source": angle_src,
            **{k: v for k, v in r.items()}, "warnings": w,
        }
        try:
            os.makedirs(a.out_dir, exist_ok=True)
            with open(name, "w") as f:
                json.dump(rec, f, indent=2)
        except OSError as e:
            say(f"save FAILED: {e}")
            return
        say(f"saved {os.path.abspath(name)}")

    def finish(key, samples):
        med = int(statistics.median(samples))
        spread = max(samples) - min(samples)
        st[{"c": "c0", "l": "cl", "r": "cr"}[key]] = med
        st["spread"][key] = spread
        label = {"c": "c0 ", "l": "c_L", "r": "c_R"}[key]
        say(f"{label} = {med}  (spread {spread} over {len(samples)} samples)")
        if spread > HOLD_SPREAD_WARN:
            say(f"  WARN spread {spread} > {HOLD_SPREAD_WARN}: it moved, record {key} again")

    def render():
        r, w = compute(st["c0"], st["cl"], st["cr"], theta_l, theta_r)
        L = []
        L.append(f"steer_pot_calib  port {a.port}  kingpin {a.kingpin}   "
                 f"end angles L {theta_l:+.2f} / R {theta_r:+.2f} deg ({angle_src})")
        raw = cur["raw"]
        if port.s is None:
            L.append(f"-- {a.port} not open: waiting for the Teensy (another monitor open? usbipd attach?)")
        elif raw is None:
            L.append("-- no 'raw' lines yet: is pot_check on the Teensy?")
        else:
            ang = ""
            if "k" in r and st["c0"] is not None:
                ang = f"   wheel angle {r['k'] * (raw - st['c0']):+6.2f} deg"
            rail = "   RAIL" if raw <= RAIL_MARGIN or raw >= ADC_MAX - RAIL_MARGIN else ""
            L.append(f"raw {raw:4d}   V {cur['v']:.3f}   noise {cur['noise']:3d}{ang}{rail}")
            known = [v for v in (st["cr"], st["c0"], st["cl"]) if v is not None]
            lo, hi = (min(known) - 60, max(known) + 60) if len(known) >= 2 else (0, ADC_MAX)
            L.append(bar(raw, lo, hi, [("R", st["cr"]), ("0", st["c0"]), ("L", st["cl"])]))
        L.append("")
        L.append(f"c0  = {st['c0']}   c_L = {st['cl']}   c_R = {st['cr']}"
                 + (f"   [recording {pending[0]}: {len(pending[1])}/{HOLD_SAMPLES}, hold still]" if pending else ""))
        if "k" in r:
            L.append(f"span c_L - c_R = {r['span']} counts   k = {r['k']:.5f} deg/count   "
                     f"pot ~{r['pot_deg_full_scale']:.0f} deg over 0..4095")
        if "linearity" in r:
            L.append(f"k left {r['k_left']:.5f}  k right {r['k_right']:.5f}  -> differ "
                     f"{r['linearity'] * 100:.1f} %   (fit puts the straight-ahead "
                     f"{r['zero_offset_deg']:+.2f} deg off the lock midpoint)")
            L.append(f"the end angles fit c0 = {r['c0_fit']}   valid c0 {r['c0_valid'][0]}..{r['c0_valid'][1]}")
            L.append("vehicle_config.h (vehicle 2, pot) -- c0 is stored by the zero service, not here:")
            L += ["  " + x for x in vehicle_config_lines(st["cl"], st["cr"], theta_l, theta_r)]
        for x in w:
            L.append("WARN " + x)
        L.append("")
        L.append("keys: c centre  l left lock  r right lock  s save  x clear  q quit")
        L += msgs
        sys.stdout.write("\x1b[H" + "".join(l + "\x1b[K\n" for l in L) + "\x1b[J")
        sys.stdout.flush()

    old = None
    if interactive:
        import termios
        import tty
        old = termios.tcgetattr(sys.stdin)
        tty.setcbreak(sys.stdin.fileno())
        sys.stdout.write("\x1b[2J")
    last_draw = 0.0
    try:
        while True:
            if a.seconds is not None and time.time() - t_start > a.seconds:
                break
            fds = [sys.stdin] if interactive else []
            pf = port.fileno()
            if pf is not None:
                fds.append(pf)
            rd = select.select(fds, [], [], 0.1)[0] if fds else (time.sleep(0.1) or [])
            lines = port.lines()
            if lines is None:
                cur["raw"] = None
            for ln in lines or []:
                m = LINE_RE.search(ln)
                if not m:
                    continue
                cur.update(raw=int(m.group(1)), v=float(m.group(2)), noise=int(m.group(3)))
                v = cur["raw"]
                seen["n"] += 1
                if not interactive:
                    seen["all"].append(v)
                seen["min"] = v if seen["min"] is None else min(seen["min"], v)
                seen["max"] = v if seen["max"] is None else max(seen["max"], v)
                seen["rail"] += v <= RAIL_MARGIN or v >= ADC_MAX - RAIL_MARGIN
                if pending:
                    pending[1].append(v)
                    if len(pending[1]) >= HOLD_SAMPLES:
                        finish(*pending)
                        pending = None
                if logf:
                    r, _ = compute(st["c0"], st["cl"], st["cr"], theta_l, theta_r)
                    ang = r["k"] * (v - st["c0"]) if "k" in r and st["c0"] is not None else ""
                    logf.write(f"{time.time():.3f},{v},{cur['v']:.3f},{cur['noise']},{ang}\n")
            if interactive and sys.stdin in rd:
                ch = sys.stdin.read(1).lower()
                if ch == "q":
                    break
                if ch in "clr" and ch:
                    pending = (ch, [])
                elif ch == "s":
                    save()
                elif ch == "x":
                    st.update(c0=None, cl=None, cr=None, spread={})
                    pending = None
                    say("cleared")
            if interactive and time.time() - last_draw > 0.1:
                render()
                last_draw = time.time()
    except KeyboardInterrupt:
        pass
    finally:
        if old is not None:
            import termios
            termios.tcsetattr(sys.stdin, termios.TCSADRAIN, old)
        if logf:
            logf.close()
    if not interactive:
        if seen["n"]:
            print(f"median raw {statistics.median(seen['all']):.0f}  spread {seen['max'] - seen['min']}"
                  + (f"  WARN more than {HOLD_SPREAD_WARN}: it moved, take it again"
                     if seen["max"] - seen["min"] > HOLD_SPREAD_WARN else ""))
        else:
            print("no samples: is pot_check on the Teensy, and no other program on the port?")
        print(f"samples {seen['n']}  min {seen['min']}  max {seen['max']}  rail {seen['rail']}  "
              f"last raw {cur['raw']}  noise {cur['noise']}")
        if a.load:
            r, _ = compute(st["c0"], st["cl"], st["cr"], theta_l, theta_r)
            if cur["raw"] is not None and "k" in r:
                print(f"wheel angle {r['k'] * (cur['raw'] - st['c0']):+.2f} deg")


if __name__ == "__main__":
    main()
