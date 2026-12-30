#!/usr/bin/env python3
"""Does the laptop's system clock step? (WSL: that sent AUTO to ESTOP on 2026-12-21.)

    python3 ros2_ws/tools/real_car/clock_check.py [SECONDS]      # default 70 s; no ROS needed

ros2_control_node (Humble) paces its loop on the system clock. When that clock steps back by 1.5 s
the commands to the Teensy stop for 1.5 s, past the firmware's 500 ms limit, and AUTONOMOUS drops
to ESTOP with fault 2. This compares the system clock with the monotonic one and prints each step
over 20 ms. The steps came about every 31-33 s, so run it for at least 70 s before driving.
Background: docs/01_development/06_ros_stack/02_link_and_clock_troubleshooting.md
"""
import sys
import time


def main():
    seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 70.0
    end = time.monotonic() + seconds
    first = last = time.time() - time.monotonic()
    steps = 0
    while time.monotonic() < end:
        time.sleep(0.002)
        now = time.time() - time.monotonic()
        if abs(now - last) > 0.02:
            steps += 1
            print(f"{time.strftime('%H:%M:%S')}  CLOCK STEP {now - last:+.3f} s", flush=True)
        last = now
    print(f"{steps} step(s) in {seconds:.0f} s, total drift {last - first:+.3f} s  ->  "
          + ("OK" if steps == 0 else "NOT OK: systemctl is-active systemd-timesyncd"))
    sys.exit(0 if steps == 0 else 1)


if __name__ == "__main__":
    main()
