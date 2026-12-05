#!/usr/bin/env bash
# Bring up the LiDAR and the front camera on the laptop, and show both in RViz.
#
#     ros2_ws/bringup/launch_sensors_all.sh                 # twin domain (0)
#     MITT_VEHICLE=3 ros2_ws/bringup/launch_sensors_all.sh  # vehicle 3, domain 13
#
# Options (environment variables):
#     LIDAR_PORT=/dev/ttyUSB0      default: /dev/mitt_lidar, else /dev/ttyUSB0
#     CAMERA_DEVICE=/dev/video2    default: /dev/mitt_camera
#     NO_RVIZ=1                    sensors only; wait for Ctrl-C
#
# Sensors only - no robot_state_publisher, no Teensy, no controllers. For the
# whole vehicle use real.launch.py (docs/build/05-software.md 5.10). The node
# settings below are the ones in ros2_ws/README.md and real.launch.py; if one
# changes, change the others.
#
# Closing RViz or pressing Ctrl-C stops every node this script started.

_here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WS="$(dirname "${_here}")"
RVIZ_CONFIG="${WS}/resources/sensors_all.rviz"
FIX_SCRIPT="${WS}/src/mitt_bringup/scripts/scan_range_fix.py"

# setup_env.sh is written for interactive shells and reads unset variables,
# so it is sourced before `set -u`.
# shellcheck source=../setup_env.sh
source "${WS}/setup_env.sh"
set -uo pipefail

if [ -z "${LIDAR_PORT:-}" ]; then
  if [ -e /dev/mitt_lidar ]; then LIDAR_PORT=/dev/mitt_lidar; else LIDAR_PORT=/dev/ttyUSB0; fi
fi
CAMERA_DEVICE="${CAMERA_DEVICE:-/dev/mitt_camera}"
NO_RVIZ="${NO_RVIZ:-0}"

# -- Preflight: refuse with the reason rather than start half the sensors ----
problems=()
[ -e "${LIDAR_PORT}" ] || problems+=("LiDAR port ${LIDAR_PORT} does not exist. lsusb | grep 10c4:ea60, then LIDAR_PORT=/dev/ttyUSBn")
[ -e "${LIDAR_PORT}" ] && [ ! -r "${LIDAR_PORT}" -o ! -w "${LIDAR_PORT}" ] && \
  problems+=("no read/write on ${LIDAR_PORT}. sudo usermod -aG dialout \$USER, then log in again")
[ -e "${CAMERA_DEVICE}" ] || problems+=("camera ${CAMERA_DEVICE} does not exist. udev rule: docs/build/05-software.md 5.6, or CAMERA_DEVICE=/dev/videoN (v4l2-ctl --list-devices)")
for pkg in rplidar_ros usb_cam; do
  ros2 pkg prefix "${pkg}" >/dev/null 2>&1 || problems+=("package ${pkg} not installed. sudo apt install ros-humble-${pkg//_/-}")
done
if [ "${NO_RVIZ}" != 1 ]; then
  command -v rviz2 >/dev/null || problems+=("rviz2 not installed. sudo apt install ros-humble-rviz2")
  [ -f "${RVIZ_CONFIG}" ] || problems+=("RViz config ${RVIZ_CONFIG} is missing")
fi
# Prefer the installed scan_range_fix; fall back to the source tree so this
# works before anyone has run colcon build.
if ros2 pkg executables mitt_bringup 2>/dev/null | grep -q scan_range_fix.py; then
  FIX_CMD=(ros2 run mitt_bringup scan_range_fix.py)
elif [ -f "${FIX_SCRIPT}" ]; then
  FIX_CMD=(python3 "${FIX_SCRIPT}")
else
  problems+=("scan_range_fix.py not found at ${FIX_SCRIPT}")
fi

if [ ${#problems[@]} -gt 0 ]; then
  echo "[sensors] NOT STARTING:" >&2
  for p in "${problems[@]}"; do echo "[sensors]   - ${p}" >&2; done
  exit 1
fi

# -- Process handling ------------------------------------------------------
LOG_DIR="$(mktemp -d "${TMPDIR:-/tmp}/mitt_sensors.XXXXXX")"
pids=()

start() {  # start NAME CMD... : own process group, output to $LOG_DIR/NAME.log
  local name="$1"; shift
  setsid "$@" >"${LOG_DIR}/${name}.log" 2>&1 &
  pids+=("$!")
  echo "[sensors] ${name}: pid $! (log ${LOG_DIR}/${name}.log)"
}

cleaned=0
cleanup() {
  [ "${cleaned}" = 1 ] && return
  cleaned=1
  echo "[sensors] stopping..."
  # `ros2 run` is a wrapper around the real executable; signal the whole group.
  for pid in "${pids[@]}"; do kill -INT -- "-${pid}" 2>/dev/null; done
  for _ in $(seq 50); do
    alive=0
    for pid in "${pids[@]}"; do kill -0 "${pid}" 2>/dev/null && alive=1; done
    [ "${alive}" = 0 ] && break
    sleep 0.1
  done
  for pid in "${pids[@]}"; do kill -KILL -- "-${pid}" 2>/dev/null; done
  echo "[sensors] stopped. Logs: ${LOG_DIR}"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

# -- LiDAR: driver -> /scan_raw -> scan_range_fix -> /scan --------------------
# angle_compensate:=false and the range fix are for A1M8 firmware 1.20; why is
# in ros2_ws/README.md section 1.
start lidar ros2 run rplidar_ros rplidar_node --ros-args \
  -p serial_port:="${LIDAR_PORT}" -p serial_baudrate:=115200 \
  -p frame_id:=laser_link -p angle_compensate:=false \
  -r scan:=/scan_raw
start scan_range_fix "${FIX_CMD[@]}"

# -- Camera: a namespace, not remaps, so the compressed topic follows --------
start camera ros2 run usb_cam usb_cam_node_exe --ros-args \
  -r __node:=camera_front -r __ns:=/camera \
  -p video_device:="${CAMERA_DEVICE}" \
  -p pixel_format:=mjpeg2rgb -p image_width:=1280 -p image_height:=720 -p framerate:=30.0 \
  -p camera_name:=camera_front -p frame_id:=camera_optical_link

# -- Wait for the topics, so a dead driver is reported here, not as an empty RViz
echo "[sensors] waiting for /scan and /camera/image_raw ..."
ok=0
for _ in $(seq 15); do
  for pid in "${pids[@]}"; do
    if ! kill -0 "${pid}" 2>/dev/null; then
      echo "[sensors] a node exited during start-up. Last lines of each log:" >&2
      tail -n 5 "${LOG_DIR}"/*.log >&2
      exit 1
    fi
  done
  topics="$(ros2 topic list 2>/dev/null)"
  if grep -qx /scan <<<"${topics}" && grep -qx /camera/image_raw <<<"${topics}"; then ok=1; break; fi
  sleep 1
done
if [ "${ok}" != 1 ]; then
  echo "[sensors] topics did not appear within 15 s. Logs: ${LOG_DIR}" >&2
  tail -n 5 "${LOG_DIR}"/*.log >&2
  exit 1
fi
echo "[sensors] up: /scan  /camera/image_raw  /camera/image_raw/compressed  (ROS_DOMAIN_ID=${ROS_DOMAIN_ID:-0})"

# -- RViz in the foreground; closing it ends the script ---------------------
if [ "${NO_RVIZ}" = 1 ]; then
  echo "[sensors] NO_RVIZ=1 - Ctrl-C to stop."
  wait
else
  rviz2 -d "${RVIZ_CONFIG}" >"${LOG_DIR}/rviz.log" 2>&1
fi
