#!/usr/bin/env bash
# MRider laptop stack for a real vehicle: SLAM + Nav2 + the F710, one role per terminal.
#
#   ros2_ws/tools/real_car/mitt_demo.sh             # demo: everything, AMCL on the demo map, no bag
#   ros2_ws/tools/real_car/mitt_real.sh demo        # the same
#   ros2_ws/tools/real_car/mitt_real.sh up [map.yaml]   # everything in one terminator window:
#                                                   #   with a map AMCL on it, without one live SLAM
#   ros2_ws/tools/real_car/mitt_real.sh <role>      # one role in this terminal
#   MITT_DRY_RUN=1 ros2_ws/tools/real_car/mitt_real.sh <role>   # print, do not run
#
# Roles, in the order they must come up (each later role waits for the one it needs):
#   agent   micro-ROS agent on the Teensy (UDP-only DDS profile, agent_udp_only.xml)
#   stack   real_stack.launch.py ekf:=false: hardware plugin, controllers, lidar, joy, twist_mux
#           waits for /mitt/dbw/status: mitt_hardware gives up after 10 s without it
#   ekf     robot_localization, yaw from the IMU only (ekf_imu_yaw.yaml)   waits for /joint_states
#   slam    slam_toolbox, new map, near points cut (slam_near_range.yaml)  waits for /odometry/filtered
#   nav2    nav2.launch.py on the live SLAM map, or on loc's saved map     waits for /map
#   savemap map_saver_cli: the live SLAM map to MAP_DIR/<name>.pgm/.yaml   needs role slam
#   loc     map_server + AMCL on MAP (instead of slam)                     waits for /odometry/filtered
#   map     loc when MAP is set, else slam (the 4th pane of up)
#   limits  Nav2 and teleop speed limits (ros2 param set)                  waits for controller_server
#   rviz    rviz2 with mitt_bringup/rviz/mitt_real_monitor.rviz
#   bag     ros2 bag record after Enter (Ctrl-C ends it)
#   autobag ros2 bag record while /mitt/dbw/status is AUTONOMOUS, by itself (autobag.py)
#   overlay RViz text overlays /overlay/state and /overlay/map (mitt_overlay.py); also prints
#           mode and fault changes and link gaps, like status
#   status  /mitt/dbw/status mode and faults (status_watch.py)
#   clean   fastdds shm clean: shared-memory files left by killed ROS processes (up runs it)
#
# Why this order (vehicle 2, 2026-12-20):
#   - the firmware only creates its micro-ROS session in ESTOP-NEUTRAL (SwC KILL), and gives each
#     entity 20 ms (50 ms since firmware 5475088). With the default SHM transport the agent took 36-113 ms per participant and the
#     firmware retried 80+ times; with the UDP-only profile it connected on the 2nd try.
#   - Nav2 starting was enough to drop a connected session once (agent too slow for 3 pings), so the
#     agent and the firmware link come first, Nav2 last, and nothing is restarted in between.
#
# Settings (environment, with defaults):
#   MITT_VEHICLE=2               vehicle number; ROS_DOMAIN_ID = 10 + N (ros2_ws/setup_env.sh)
#   MITT_OVERLAY=                another install/ (or its local_setup.bash) sourced after ros2_ws
#   UROS_WS=$HOME/uros_ws        where micro_ros_agent was built (docs/build/04-firmware.md 4.2)
#   TEENSY_DEV, LIDAR_DEV        found under /dev/serial/by-id, else /dev/ttyACM0, /dev/ttyUSB0
#   MITT_LOCALHOST_ONLY=0        ROS_LOCALHOST_ONLY for every role (all 2026-12-20 runs used 0)
#   CALIB_DIR=<repo>/config/calibration
#   PAD_AXIS_LINEAR=1 PAD_AXIS_ANGULAR=2 PAD_ENABLE=4 PAD_TURBO=5   F710 in D mode (WSL: no xpad)
#   TELEOP_V=0.25 TELEOP_W=0.2   stick scales, m/s and rad/s
#   NAV_V=0.25                   Nav2 speed cap: the drive effort ceiling 0.25 tops out ~0.3 m/s
#   MITT_EKF_YAW=gyro            EKF yaw source: gyro = IMU yaw rate + wheel rate backup (ekf_gyro_yaw.yaml),
#                                imu = IMU absolute yaw only (ekf_imu_yaw.yaml), wheel = ekf_indoor.yaml alone
#   BAG_DIR=$HOME/mitt_bags      where role bag writes
#   MITT_BAG=1                   up, pane 8: 1 = bag (Enter starts), auto = autobag (opt-in), 0 = status
#                                (demo and mitt_demo.sh default to 0: no bag)
#   AUTOBAG_HOLD_S=10            autobag stops this long after AUTONOMOUS was last seen
#   MAP_DIR=<repo>/maps          where role savemap writes (savemap <name>)
#   MAP=                         absolute path of the map .yaml for roles loc, map and overlay
#   INIT_POSE="0 0 0"            loc: x y yaw (m, m, rad) sent once to AMCL when it is active, so map->odom
#                                exists and RViz (Fixed Frame map) draws the map at once. It is only a start:
#                                set the real pose with 2D Pose Estimate. INIT_POSE=none skips it.
#   DEMO_MAP=<repo>/maps/demo_20261220.yaml   the map role demo uses
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "${HERE}/../../.." && pwd)"
SELF="${HERE}/$(basename "${BASH_SOURCE[0]}")"

export MITT_VEHICLE="${MITT_VEHICLE:-2}"
UROS_WS="${UROS_WS:-${HOME}/uros_ws}"
CALIB_DIR="${CALIB_DIR:-${REPO}/config/calibration}"
PAD_AXIS_LINEAR="${PAD_AXIS_LINEAR:-1}"
PAD_AXIS_ANGULAR="${PAD_AXIS_ANGULAR:-2}"
PAD_ENABLE="${PAD_ENABLE:-4}"
PAD_TURBO="${PAD_TURBO:-5}"
TELEOP_V="${TELEOP_V:-0.25}"
TELEOP_W="${TELEOP_W:-0.2}"
NAV_V="${NAV_V:-0.25}"
MITT_EKF_YAW="${MITT_EKF_YAW:-gyro}"
BAG_DIR="${BAG_DIR:-${HOME}/mitt_bags}"
MAP_DIR="${MAP_DIR:-${REPO}/maps}"
DEMO_MAP="${DEMO_MAP:-${MAP_DIR}/demo_20261220.yaml}"

title() { printf '\033]0;%s\007' "$1"; }
say() { echo "[mitt_real $(date +%H:%M:%S)] $*"; }

find_dev() {  # $1 = by-id pattern, $2 = fallback
  local d
  d="$(ls /dev/serial/by-id/ 2>/dev/null | grep -i -m1 -- "$1" || true)"
  if [ -n "${d}" ]; then echo "/dev/serial/by-id/${d}"; else echo "$2"; fi
}
TEENSY_DEV="${TEENSY_DEV:-$(find_dev Teensyduino /dev/ttyACM0)}"
LIDAR_DEV="${LIDAR_DEV:-$(find_dev CP2102 /dev/ttyUSB0)}"

ros_env() {
  # The ROS setup scripts are not written for set -eu.
  set +eu
  # shellcheck disable=SC1091
  source "${REPO}/ros2_ws/setup_env.sh" >/dev/null
  if [ -n "${MITT_OVERLAY:-}" ]; then
    local ov="${MITT_OVERLAY}"
    [ -d "${ov}" ] && ov="${ov}/local_setup.bash"
    # shellcheck disable=SC1090
    source "${ov}"
  fi
  set -eu
  export ROS_LOCALHOST_ONLY="${MITT_LOCALHOST_ONLY:-0}"
}

run() {  # exec the command, or print it with MITT_DRY_RUN=1
  if [ "${MITT_DRY_RUN:-0}" = 1 ]; then printf '%q ' "$@"; echo; exit 0; fi
  exec "$@"
}

wait_topic() {  # $1 = topic, $2 = what to tell the user while waiting, $3.. = QoS options
  [ "${MITT_DRY_RUN:-0}" = 1 ] && return 0
  local n=0 topic="$1" why="$2"
  shift 2
  local qos=("$@")
  [ ${#qos[@]} = 0 ] && qos=(--qos-reliability best_effort)
  until timeout -k 2 3 ros2 topic echo --once "${qos[@]}" "${topic}" >/dev/null 2>&1; do
    n=$((n + 1))
    if [ $((n % 5)) = 1 ]; then say "waiting for ${topic} (${why})"; fi
  done
  say "${topic} is up"
}

pkg_file() { echo "$(ros2 pkg prefix "$1")/share/$1/$2"; }

role="${1:-}"
case "${role}" in
  demo)
    MITT_BAG="${MITT_BAG:-0}" exec "${SELF}" up "${DEMO_MAP}"
    ;;
  up)
    command -v terminator >/dev/null || { echo "terminator is not installed (sudo apt install terminator)" >&2; exit 1; }
    MAP="${2:-${MAP:-}}"
    env_prefix=""
    if [ -n "${MAP}" ]; then
      MAP="$(realpath "${MAP}")"
      [ -f "${MAP}" ] || { echo "no map file ${MAP}" >&2; exit 2; }
      env_prefix="MAP=${MAP} "
      say "AMCL on ${MAP}"
    else
      say "no map given: live SLAM (save it with: mitt_real.sh savemap <name>)"
    fi
    conf="${XDG_RUNTIME_DIR:-/tmp}"; conf="${conf%/}/mitt_real_terminator.conf"
    case "${MITT_BAG:-1}" in
      0) pane8=status; say "pane 8: status (MITT_BAG=0), no bag" ;;
      auto) pane8=autobag; say "pane 8: autobag, a bag per AUTONOMOUS run in ${BAG_DIR}" ;;
      *) pane8=bag ;;
    esac
    sed -e "s|@MITT_REAL_SH@ bag;|@MITT_REAL_SH@ ${pane8};|" -e "s|@MITT_REAL_SH@|${SELF}|g" \
      -e "s|@MITT_ENV@|${env_prefix}|g" "${HERE}/mitt_real.terminator" > "${conf}"
    "${SELF}" clean || true
    say "terminator layout ${conf}"
    run terminator -g "${conf}" -l mitt_real
    ;;
  clean)
    ros_env
    if [ "${MITT_DRY_RUN:-0}" = 1 ]; then echo "fastdds shm clean"; exit 0; fi
    if command -v fastdds >/dev/null; then fastdds shm clean; else say "fastdds tool not found, skipped"; fi
    ;;
  agent)
    title "1 agent"; ros_env
    set +eu
    # shellcheck disable=SC1091
    source "${UROS_WS}/install/local_setup.bash"
    set -eu
    export FASTRTPS_DEFAULT_PROFILES_FILE="${HERE}/agent_udp_only.xml"
    say "Teensy ${TEENSY_DEV}. Put SwC on KILL: the firmware connects only in ESTOP-NEUTRAL."
    run ros2 run micro_ros_agent micro_ros_agent serial --dev "${TEENSY_DEV}" -b 115200
    ;;
  stack)
    title "2 stack"; ros_env
    wait_topic /mitt/dbw/status "agent running? Teensy connected? SwC on KILL?"
    run ros2 launch mitt_bringup real_stack.launch.py vehicle:="${MITT_VEHICLE}" agent:=false \
      ekf:=false teleop:=true axis_linear:="${PAD_AXIS_LINEAR}" axis_angular:="${PAD_AXIS_ANGULAR}" \
      enable_button:="${PAD_ENABLE}" enable_turbo_button:="${PAD_TURBO}" \
      scale_linear:="${TELEOP_V}" scale_linear_turbo:="${TELEOP_V}" scale_angular:="${TELEOP_W}" \
      lidar:=true lidar_port:="${LIDAR_DEV}" camera:=false calibration_dir:="${CALIB_DIR}"
    ;;
  ekf)
    title "3 ekf"; ros_env
    wait_topic /joint_states "role stack"
    files=(--params-file "$(pkg_file mitt_localization config/ekf_indoor.yaml)")
    case "${MITT_EKF_YAW}" in
      gyro) files+=(--params-file "${HERE}/ekf_gyro_yaw.yaml") ;;
      imu) files+=(--params-file "${HERE}/ekf_imu_yaw.yaml") ;;
      wheel) ;;
      *) echo "MITT_EKF_YAW must be gyro, imu or wheel (got ${MITT_EKF_YAW})" >&2; exit 1 ;;
    esac
    say "EKF yaw source: ${MITT_EKF_YAW}"
    run ros2 run robot_localization ekf_node --ros-args -r __node:=ekf_filter_node "${files[@]}" \
      -p use_sim_time:=false
    ;;
  slam)
    title "4 slam"; ros_env
    wait_topic /odometry/filtered "role ekf"
    run ros2 run slam_toolbox async_slam_toolbox_node --ros-args -r __node:=slam_toolbox \
      --params-file "$(pkg_file mitt_navigation config/slam_toolbox.yaml)" \
      --params-file "${HERE}/slam_near_range.yaml"
    ;;
  savemap)
    ros_env
    name="${2:-map_$(date +%Y%m%d_%H%M%S)}"
    mkdir -p "${MAP_DIR}"
    say "saving /map to ${MAP_DIR}/${name}.pgm/.yaml"
    run ros2 run nav2_map_server map_saver_cli -f "${MAP_DIR}/${name}" --ros-args -p use_sim_time:=false
    ;;
  loc)
    title "4 loc"; ros_env
    [ -n "${MAP:-}" ] && [ -f "${MAP}" ] || { echo "set MAP to the absolute path of a map .yaml" >&2; exit 2; }
    wait_topic /odometry/filtered "role ekf"
    say "map ${MAP}. AMCL waits for a 2D Pose Estimate in RViz."
    pose="${INIT_POSE:-0 0 0}"
    if [ "${pose}" != none ] && [ "${MITT_DRY_RUN:-0}" != 1 ]; then
      # Without an initial pose AMCL publishes no map->odom, the map frame does not exist and RViz
      # (Fixed Frame map) draws nothing, so there was no map to click on (2026-12-20 20:20).
      # shellcheck disable=SC2086
      ( until timeout -k 2 5 ros2 lifecycle get /amcl 2>/dev/null | grep -q '^active'; do sleep 2; done
        say "$(python3 -u "${HERE}/send_initial_pose.py" ${pose} 2>&1 | tail -1)" ) &
    fi
    run ros2 launch mitt_navigation localization.launch.py map:="${MAP}" ekf:=false use_sim_time:=false
    ;;
  map)
    if [ -n "${MAP:-}" ]; then exec "${SELF}" loc; else exec "${SELF}" slam; fi
    ;;
  nav2)
    title "5 nav2"; ros_env
    # map_server publishes /map once, transient_local: a volatile echo would wait forever
    wait_topic /map "role slam or loc" --qos-durability transient_local --qos-reliability reliable
    run ros2 launch mitt_navigation nav2.launch.py vehicle:="${MITT_VEHICLE}" use_sim_time:=false
    ;;
  limits)
    title "6 limits"; ros_env
    if [ "${MITT_DRY_RUN:-0}" = 1 ]; then echo "ros2 param set ... desired_linear_vel ${NAV_V}"; exit 0; fi
    until ros2 param get /controller_server FollowPath.desired_linear_vel >/dev/null 2>&1 &&
          ros2 param get /velocity_smoother max_velocity >/dev/null 2>&1; do
      say "waiting for Nav2 (role nav2)"; sleep 3
    done
    # One call can hang while Nav2 is still busy (2026-12-20 15:25: the first set returned and the
    # second never did, so the velocity smoother kept 0.6 m/s). And `ros2 param set` exits 0 even
    # when the node rejects the value, so a "set" is believed only after a `ros2 param get` reads
    # it back (2026-12-20 run 2, 20:52: this role had run, yet /cmd_vel reached 0.60 m/s).
    # Each value gets 10 s per call and 5 tries.
    pis() {  # node param numbers...: true if `ros2 param get` reads back exactly these numbers
      local node="$1" name="$2"; shift 2
      timeout 10 ros2 param get "${node}" "${name}" 2>/dev/null | python3 -c '
import re, sys
text = sys.stdin.read().split("is:", 1)[-1]
got = [float(x) for x in re.findall(r"-?\d+(?:\.\d+)?(?:[eE]-?\d+)?", text.replace("array(\x27d\x27", ""))]
want = [float(x) for x in sys.argv[1:]]
sys.exit(0 if len(got) == len(want) and all(abs(a - b) < 1e-6 for a, b in zip(got, want)) else 1)
' "$@"
    }
    pset() {  # node param value numbers...
      local node="$1" name="$2" value="$3" i; shift 3
      for i in 1 2 3 4 5; do
        timeout 10 ros2 param set "${node}" "${name}" "${value}" >/dev/null 2>&1
        if pis "${node}" "${name}" "$@"; then say "set and read back: ${node} ${name} ${value}"; return 0; fi
        say "retry ${i}: ${node} ${name} ${value} (read back differs)"; sleep 2
      done
      say "FAILED: ${node} ${name} ${value}  (set it by hand before driving)"; return 1
    }
    caps() {
      local ok=0
      pset /controller_server FollowPath.desired_linear_vel "${NAV_V}" "${NAV_V}" || ok=1
      pset /controller_server FollowPath.regulated_linear_scaling_min_speed 0.15 0.15 || ok=1
      pset /velocity_smoother max_velocity "[${NAV_V}, 0.0, 1.0]" "${NAV_V}" 0 1 || ok=1
      pset /velocity_smoother min_velocity "[-${NAV_V}, 0.0, -1.0]" "-${NAV_V}" 0 -1 || ok=1
      return "${ok}"
    }
    if caps && pset /teleop_twist_joy_node scale_angular_turbo.yaw "${TELEOP_W}" "${TELEOP_W}"; then
      say "Nav2 capped at ${NAV_V} m/s, stick turbo yaw ${TELEOP_W}. Ready: SwC KILL -> MANUAL -> AUTO."
    else
      say "NOT all limits are set: see FAILED above. DO NOT drive in AUTO."; exit 1
    fi
    # Keep watching: if Nav2 is restarted or a value is changed, the cap would silently be gone.
    while sleep 5; do
      if ! pis /velocity_smoother max_velocity "${NAV_V}" 0 1 ||
         ! pis /controller_server FollowPath.desired_linear_vel "${NAV_V}"; then
        say "speed cap is NOT ${NAV_V} m/s any more: setting it again"
        caps && say "Nav2 capped at ${NAV_V} m/s again"
      fi
    done
    ;;
  rviz)
    title "7 rviz"; ros_env
    run rviz2 -d "${REPO}/ros2_ws/src/mitt_bringup/rviz/mitt_real_monitor.rviz" \
      --ros-args -p use_sim_time:=false
    ;;
  bag)
    title "8 bag"; ros_env
    mkdir -p "${BAG_DIR}"
    name="${BAG_DIR}/mitt_v${MITT_VEHICLE}_$(date +%Y%m%d_%H%M%S)"
    if [ "${MITT_DRY_RUN:-0}" != 1 ]; then read -r -p "Enter = start recording to ${name} (Ctrl-C ends it) "; fi
    run ros2 bag record -o "${name}" /scan /tf /tf_static /imu/data /odometry/filtered \
      /ackermann_steering_controller/odometry /ackermann_steering_controller/reference_unstamped \
      /mitt/dbw/status /mitt/dbw/command /joy /cmd_vel_joy /cmd_vel /joint_states /plan /goal_pose
    ;;
  autobag)
    title "8 autobag"; ros_env
    export BAG_DIR
    run python3 -u "${HERE}/autobag.py"
    ;;
  overlay)
    title "9 overlay"; ros_env
    export MAP="${MAP:-}"  # mitt_overlay.py reads it: set = AMCL on that map, empty = live SLAM
    run python3 -u "${HERE}/mitt_overlay.py"
    ;;
  status)
    title "9 status"; ros_env
    run python3 -u "${HERE}/status_watch.py"
    ;;
  *)
    sed -n '2,50p' "${SELF}" | sed 's/^# \{0,1\}//'
    [ -z "${role}" ] || { echo "unknown role: ${role}" >&2; exit 2; }
    ;;
esac
