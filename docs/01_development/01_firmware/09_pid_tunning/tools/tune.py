#!/usr/bin/env python3
"""tune.py -- PC side of firmware/bench/src/tune_bench.cpp (vehicle 2, wheels up or on the floor).

Sends commands to the Teensy, logs the 50 Hz telemetry, prints results and information lines.

    pio run -e tune_bench -t upload            (firmware/bench; stop the micro-ROS agent first)
    python3 docs/01_development/01_firmware/09_pid_tunning/tools/tune.py                  # type commands at the prompt
    python3 docs/01_development/01_firmware/09_pid_tunning/tools/tune.py --fifo           # also take lines from OUT/cmd.fifo
    python3 docs/01_development/01_firmware/09_pid_tunning/tools/tune.py --script s.txt   # send a file; "sleep S" waits S seconds

Writes OUT/telemetry.csv (host time + the T fields) and OUT/events.txt (every other line, with
host time). OUT defaults to ./tune_<date>_<time>. Analyse with tune_report.py OUT/telemetry.csv.
Commands: see the header of tune_bench.cpp (g1/g0, x, p, set NAME V, rs+/rs-, rd+/rd-, st DEG,
sq AMP PERIOD N, dv MPS [S]). Ctrl-C sends "x" and "g0" before it exits.
"""
import argparse
import os
import sys
import threading
import time

import serial

T_FIELDS = "host_t,ms,mode,tgt_deg,sp_deg,theta_deg,u_s,vtgt,vref,v,u_d,ticks"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--out", default=time.strftime("tune_%Y%m%d_%H%M%S"))
    ap.add_argument("--fifo", action="store_true", help="also read commands from OUT/cmd.fifo")
    ap.add_argument("--script", help="send this file's lines, then keep running")
    ap.add_argument("--no-stdin", action="store_true", help="do not read commands from stdin")
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    tel = open(os.path.join(args.out, "telemetry.csv"), "a", buffering=1)
    if tel.tell() == 0:
        tel.write(T_FIELDS + "\n")
    ev = open(os.path.join(args.out, "events.txt"), "a", buffering=1)
    port = serial.Serial(args.port, 115200, timeout=0.1)
    lock = threading.Lock()
    stop = threading.Event()

    def send(line):
        line = line.strip()
        if not line or line.startswith("#"):
            return
        with lock:
            port.write((line + "\n").encode())
        ev.write("%.3f >>> %s\n" % (time.time(), line))

    def reader():
        buf = b""
        while not stop.is_set():
            data = port.read(512)
            if not data:
                continue
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode(errors="replace").strip()
                now = time.time()
                if line.startswith("T,"):
                    tel.write("%.3f,%s\n" % (now, line[2:]))
                else:
                    ev.write("%.3f %s\n" % (now, line))
                    if not line.startswith("I,"):
                        print(time.strftime("%H:%M:%S ") + line, flush=True)

    def fifo_reader():
        path = os.path.join(args.out, "cmd.fifo")
        if not os.path.exists(path):
            os.mkfifo(path)
        while not stop.is_set():
            with open(path) as f:
                for line in f:
                    run_line(line)

    def run_line(line):
        s = line.strip()
        if s.startswith("sleep "):
            time.sleep(float(s.split()[1]))
        else:
            send(s)

    threading.Thread(target=reader, daemon=True).start()
    if args.fifo:
        threading.Thread(target=fifo_reader, daemon=True).start()
    print("logging to %s (telemetry.csv, events.txt)%s" % (args.out, ", fifo cmd.fifo" if args.fifo else ""),
          flush=True)
    try:
        if args.script:
            with open(args.script) as f:
                for line in f:
                    run_line(line)
        if args.no_stdin:
            while True:
                time.sleep(1)
        for line in sys.stdin:
            run_line(line)
    except KeyboardInterrupt:
        pass
    finally:
        send("x")
        send("g0")
        time.sleep(0.3)
        stop.set()


if __name__ == "__main__":
    main()
