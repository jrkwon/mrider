#!/usr/bin/env python3
"""Gate 3: were /mitt/dbw/status messages lost, or did the laptop clock step?

Usage:  python3 status_loss.py BAG_DIR [--gap 0.25] [--rate 208.333]

`ros2 bag` stamps a message with the laptop's system clock. If that clock steps forward by 0.6 s,
the recording shows a 0.6 s gap although every message arrived. The firmware publishes one status
per tick (4.8 ms), so the messages can be counted instead of trusting the clock:

  1. each receive gap > --gap is listed with the change of the firmware stamp over the same pair.
     Lost messages: the firmware stamp jumps by the same amount. Clock step: it moves one tick.
     (After a clock step the stamp jumps too, at the next time sync up to 10 s later, but then
     without a receive gap.)
  2. losses of any length: both clocks jump by more than 3 ticks at the same message.
  3. the rate over the whole run by receive time. Messages lost over a run lower it.

Reads the sqlite3 bag directly (no ROS needed). Never run it on a bag that is still recorded.
"""
import argparse
import glob
import os
import sqlite3
import struct


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("bag")
    ap.add_argument("--gap", type=float, default=0.25)
    ap.add_argument("--rate", type=float, default=1000.0 / 4.8, help="messages per second sent (Hz)")
    a = ap.parse_args()
    rows = []
    for db in sorted(glob.glob(os.path.join(os.path.expanduser(a.bag), "*.db3"))):
        c = sqlite3.connect(f"file:{db}?mode=ro", uri=True)
        q = ("select m.timestamp, substr(m.data,5,8) from messages m join topics t on "
             "m.topic_id=t.id where t.name='/mitt/dbw/status' order by m.id")
        for t, b in c.execute(q):
            sec, nsec = struct.unpack("<iI", b)     # CDR header 4 bytes, then stamp
            rows.append((t * 1e-9, sec + nsec * 1e-9))
    if len(rows) < 2:
        raise SystemExit("no /mitt/dbw/status in this bag")
    t0 = rows[0][0]
    gaps = [(b[0] - t0, b[0] - p[0], b[1] - p[1]) for p, b in zip(rows, rows[1:])
            if b[0] - p[0] > a.gap]
    step = [g for g in gaps if abs(g[2]) < 0.05]
    dur = rows[-1][0] - t0
    tick = 1.0 / a.rate
    lost = [(b[0] - t0, b[1] - p[1]) for p, b in zip(rows, rows[1:])
            if b[0] - p[0] > 3 * tick and b[1] - p[1] > 3 * tick]
    print(f"{len(rows)} messages over {dur:.1f} s of the laptop clock: {(len(rows) - 1) / dur:.2f} Hz "
          f"(sent {a.rate:.2f} Hz)")
    print(f"receive gaps > {a.gap} s: {len(gaps)}, of them with the firmware stamp continuous: {len(step)}")
    for at, dr, ds in gaps:
        print(f"  t={at:8.1f} s   receive +{dr:.2f} s   firmware stamp {ds:+.3f} s")
    print(f"losses (both clocks jump > {3 * tick * 1000:.0f} ms): {len(lost)}"
          + "".join(f"\n  t={at:8.1f} s   {ds:.3f} s of firmware time" for at, ds in lost))
    print(f"messages short of the sent rate over the run: {a.rate * dur - (len(rows) - 1):.0f} "
          "(clock steps and clock speed count too, not only losses)")


if __name__ == "__main__":
    main()
