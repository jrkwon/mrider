#!/usr/bin/env bash
# MRider demo, vehicle 2: one command starts the whole laptop stack.
#
#   ros2_ws/tools/real_car/mitt_demo.sh [map.yaml]     # default: maps/demo_20261220.yaml (basement)
#
# It opens one terminator window with 9 panes: agent, stack, ekf, loc (map_server + AMCL), nav2,
# limits, rviz, overlay, status. Each pane waits for the one before it (mitt_real.sh), so nothing
# needs to be started by hand. Then, in RViz: 2D Pose Estimate, SwC to AUTO, 2D Goal Pose.
# No bag is recorded (pane 8 = status). MITT_BAG=auto mitt_demo.sh turns on autobag (a bag per
# AUTONOMOUS run, ~/mitt_bags/mitt_v2_auto_*); off by default since 2026-12-20: on the laptop under
# full load the extra CPU was one suspect for a 5.6 s micro-ROS link drop (session lost -> ESTOP).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "${HERE}/../../.." && pwd)"
MAP="$(realpath "${1:-${DEMO_MAP:-${REPO}/maps/demo_20261220.yaml}}")"
[ -f "${MAP}" ] || { echo "no map file ${MAP}" >&2; exit 2; }

cat <<MSG
================ MRider demo (vehicle ${MITT_VEHICLE:-2}) ================
map: ${MAP}

1. Car on, Teensy USB, LiDAR and pad dongle in. Transmitter SwC on KILL
   (the firmware connects to the laptop only in KILL).
   Nothing past the agent starts (no LiDAR, no map) until the Teensy connects.
2. Wait until pane "6 limits" prints "Ready: SwC KILL -> MANUAL -> AUTO".
3. The map shows by itself once AMCL is up (a start pose at the map origin is sent).
   RViz "2D Pose Estimate": click where the car really is and drag its heading.
   The green AMCL particles gather on the car.
4. Transmitter SwC: KILL -> MANUAL -> AUTO.
5. RViz "2D Goal Pose": click the goal and drag the heading. The car drives.
   Goals 3 m or more ahead work best (Nav2 min turning radius 2.26 m).
Stop: SwC to KILL, or E-stop.
==========================================================
MSG
MITT_BAG="${MITT_BAG:-0}" exec "${HERE}/mitt_real.sh" up "${MAP}"
