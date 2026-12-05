# 5. Software Install: ROS 2 Humble Stack

**Goal:** stand up the ROS 2 stack on the laptop, connect it to the Teensy over micro-ROS, and
confirm the vehicle interface end to end.

Install ROS 2 Humble and the packages the design set names, settle the Gazebo pairing, build
the micro-ROS agent from source, and verify `DbwCommand`/`DbwStatus` round-trip at rate.

- **Prerequisites:** Section 4 complete (Teensy passes Stage 0–2 gates).
- **Specification:** [design/software.md](../design/software.md)
- **Expected outcome:** `/mitt/dbw/status` at ≥ 50 Hz, `ros2_control` loaded, TF tree complete,
  and the identical launch working in simulation.

> [!WARNING]
> **Draft — not yet validated on hardware**
>
> Commands are derived from [software.md](../design/software.md). No MRider has been brought
> up, so package versions and device paths are **unconfirmed**. Record what you actually
> install — under this architecture, your pinned versions *are* the reproducibility claim
> ([software.md §6.3](../design/software.md#63-version-pinning)).

---

## 5.1 What is reused and what is new

The controller change does **not** touch the autonomy stack. Everything that carries MRider's
navigation sits *above* the vehicle interface and is transport-agnostic.

| Reused from B-MROVER | Status |
|---|---|
| `robot_localization` EKF configs, `slam_toolbox`, Nav2 params | ADAPT — re-parameterize for the real chassis (§5.8) |
| URDF/xacro Ackermann structure, Gazebo worlds | ADAPT — same distro, minimal change |
| `data_collection`, `neural_net/` behavior cloning | REUSE — phase 2 |

| New in MRider | Why |
|---|---|
| **`mitt_hardware`** | A real `ros2_control` `hardware_interface` bridging to the micro-ROS topics. B-MROVER's `carlikebot_system.cpp` is an **unmodified upstream demo stub** — `read()` echoes the command back as state, `write()` only logs (finding F3). There was never working code here to reuse. |
| **`mitt_msgs`** | `DbwCommand` / `DbwStatus`, replacing `px4_msgs` |
| **Odometry node** | Bicycle model from `DbwStatus` → `wheel/odometry` |
| **`mitt_bench`** | Produces the quantified acceptance numbers |

**Retired:** `mavlink_bridge.py`, `px4_msgs`, the Micro-XRCE-DDS agent, the ASCII feedback
driver, and the command shim. The vehicle interface is two typed topics on one transport
([ADR-SW1](../design/software.md#adr-sw1-one-transport-one-clock-typed-messages)).

## 5.2 Install ROS 2 Humble and packages

```bash
source /opt/ros/humble/setup.bash

sudo apt install -y \
  ros-humble-ackermann-steering-controller \
  ros-humble-joint-state-broadcaster \
  ros-humble-controller-manager \
  ros-humble-ros2controlcli \
  ros-humble-robot-localization \
  ros-humble-slam-toolbox \
  ros-humble-nav2-bringup \
  ros-humble-nav2-smac-planner \
  ros-humble-twist-mux \
  ros-humble-teleop-twist-joy \
  ros-humble-joy \
  ros-humble-xacro \
  ros-humble-robot-state-publisher \
  ros-humble-rplidar-ros \
  ros-humble-usb-cam

# Record exactly what you got — this is the reproducibility claim
apt list --installed 2>/dev/null | grep -E "ros-humble-(ackermann|ros-gz|robot-local|slam|nav2|twist-mux|rplidar|usb-cam)" \
  | tee ~/mrider_pinned_versions.txt
```

This is the list in [Environment Setup §4](../course/environment.md#4-install-the-course-packages),
plus the two sensor drivers `real.launch.py` starts. **Gazebo is not in it on purpose.** *Until
2026-11-29 this block also installed `ros-humble-gz-ros2-control` and `ros-humble-ros-gz-sim`,
which are the Fortress packages and conflict with the Harmonic pairing §5.3 settles on.* Install
Gazebo Harmonic and build `gz_ros2_control` from source as
[Environment Setup §5](../course/environment.md#5-install-gazebo-harmonic) describes.

## 5.3 Settle the Gazebo pairing — do this in week 1, not week 12

> [!CAUTION]
> **Humble's paired Gazebo is Fortress; this lab machine has Harmonic**
>
> `gz sim 8.14.0` (Harmonic) is installed, but Humble's apt `ros_gz` (0.244.x) and
> `gz_ros2_control` (0.7.x) are built against **Fortress**. This is a known mismatch, and
> resolving it is a **week-1 gate with a one-day cap**
> ([software.md §6.2](../design/software.md#62-gazebo-pairing-resolved-2026-08-08)).

```bash
gz sim --version                       # what is actually installed
ros2 pkg prefix ros_gz_sim             # what ROS thinks it has
ros2 launch ros_gz_sim gz_sim.launch.py gz_args:="-r empty.sdf"
```

> [!TIP]
> **Resolved 2026-08-08 — narrower than this section assumed**
>
> **`ros_gz` was never at risk.** The machine has `ros-humble-ros-gzharmonic` 0.244.12,
> the Harmonic-paired variant OSRF publishes under a different name from the
> Fortress-targeted `ros-humble-ros-gz-*`. It works against Harmonic as installed.
>
> **`gz_ros2_control` was the whole gate** and it needed the source build this section
> advised against — there is no Harmonic build of it for Humble in apt. It builds cleanly
> (all `libgz-sim8-dev` headers were already present) and links against `libgz-sim8`.
> See [software.md §6.2](../design/software.md#62-gazebo-pairing-resolved-2026-08-08).
>
> The "do not source-build" advice was written to protect the schedule and would instead
> have cost the twin its defining property (ADR-SW4). One package is not a fork of `ros_gz`.

## 5.4 Build the micro-ROS agent from source

`micro_ros_agent` is **not in the Humble apt repositories.** Build it now, during Track A —
not in week 5 when it blocks the vehicle.

```bash
mkdir -p ~/uros_ws/src && cd ~/uros_ws
git clone -b humble https://github.com/micro-ROS/micro_ros_setup.git src/micro_ros_setup
rosdep install --from-paths src --ignore-src -y
colcon build && source install/local_setup.bash

ros2 run micro_ros_setup create_agent_ws.sh
ros2 run micro_ros_setup build_agent.sh && source install/local_setup.bash

ros2 pkg prefix micro_ros_agent        # confirm it exists
```

Record the commit you built.

## 5.5 Build the workspace

```bash
cd ~/mrider/ros2_ws
rosdep install --from-paths src --ignore-src -y
colcon build --symlink-install
source install/setup.bash
```

## 5.6 Stable device names

Under this architecture there is **one** MCU, so the old two-way `/dev/ttyUSB*` ambiguity is
gone — but the LiDAR is also a USB serial device, so pin both.

```bash
udevadm info -a -n /dev/ttyACM0 | grep -E "idVendor|idProduct|serial" | head
```

`/etc/udev/rules.d/99-mrider.rules`:

```
# Teensy 4.1 (VID 16c0) — fill in the serial from the command above
SUBSYSTEM=="tty", ATTRS{idVendor}=="16c0", ATTRS{serial}=="XXXXXXXX", SYMLINK+="mitt_dbw"
# LiDAR — fill in from udevadm
SUBSYSTEM=="tty", ATTRS{idVendor}=="XXXX", ATTRS{idProduct}=="XXXX", SYMLINK+="mitt_lidar"
# Front camera (32e6:9221 "Web Camera") — index 0 is the capture node; index 1 is metadata only
SUBSYSTEM=="video4linux", ATTRS{idVendor}=="32e6", ATTRS{idProduct}=="9221", ATTR{index}=="0", SYMLINK+="mitt_camera", RUN+="/usr/bin/v4l2-ctl -d $devnode -c exposure_dynamic_framerate=0 -c power_line_frequency=2"
```

```bash
sudo udevadm control --reload-rules && sudo udevadm trigger
ls -l /dev/mitt_dbw /dev/mitt_lidar /dev/mitt_camera
```

The camera gets a name for the same reason, plus one more: a laptop with a built-in webcam
already owns `/dev/video0`, so the external camera lands on `/dev/video2` and a launch that
defaults to `video0` streams the *webcam* without any error. Check yours with
`udevadm info -q property -n /dev/videoN | grep -E 'ID_VENDOR_ID|ID_MODEL_ID'`.

The `RUN+=` sets two controls that do not survive a replug, and `usb_cam` sets neither:

- **`exposure_dynamic_framerate=0`.** With it on, the camera lengthens exposure indoors by
  dropping frames: measured **20.0 fps** at 1280×720 MJPG under the lab's fluorescent lights,
  **29.96 fps** with it off (2026-12-02, `v4l2-ctl --stream-mmap`). The 10 fps it costs is
  not a ROS problem, and `ros2 topic hz` cannot tell you that.
- **`power_line_frequency=2` (60 Hz).** Korea's mains; the camera ships set to 50 Hz, which
  beats against fluorescent lighting as rolling bands.

```bash
v4l2-ctl -d /dev/mitt_camera -C exposure_dynamic_framerate,power_line_frequency  # expect 0, 2
```

> [!CAUTION]
> **Give `/dev/mitt_dbw` a direct laptop port, not a hub**
>
> This link carries the steering **setpoint** as well as feedback. A dropout removes the
> setpoint and drops the vehicle to `ESTOP`
> ([failsafe row 2](../design/safety.md#2-failsafe-matrix)) — safe, but a flaky link is a
> vehicle that stops repeatedly.

## 5.7 `mitt_hardware` — the `ros2_control` interface

The plugin implements `read()` by taking the latest `DbwStatus` and `write()` by publishing a
`DbwCommand`. The controller stack above it is upstream
`ackermann_steering_controller`: front steer = **position**, rear drive = **velocity**.

**The point of this design** is that the *same* controller stack and the *same* Nav2/SLAM
configs run in simulation and on the vehicle. Only the plugin differs:

| Context | `hardware_interface` plugin |
|---|---|
| Simulation | `gz_ros2_control` |
| Vehicle | `mitt_hardware` |

That is [ADR-SW4](../design/software.md#7-software-adr-summary), and it is what makes the twin
a development vehicle rather than a demonstration. If you find yourself adding a
sim-only or vehicle-only node above this line, stop — you are re-introducing the divergence
the design exists to prevent.

## 5.8 Re-parameterize for the real chassis

> [!CAUTION]
> **Treat every B-MROVER dimension as a placeholder**
>
> B-MROVER's URDF mixes a simulation chassis (`chassis_length=1.3`) with a controller
> `wheelbase=0.325` — these are simulation artifacts, not measurements
> ([software.md §3.2](../design/software.md#32-ackermann-kinematic-parameters)). Measure
> everything on your vehicle. The one value consistent across three independent files is the
> **±22.5° steering range**, adopted as the design target and still to be re-verified against
> the real mechanical lock.

| Parameter | Source | Action |
|---|---|---|
| `wheelbase`, track, `wheel_radius` | Measured in step 2 | Set in URDF + controller config |
| Steering range | Measured mechanical lock | Verify against ±22.5° |
| Drive encoder PPR | **Measured on the part fitted** | Do **not** inherit 52 — the source project conflicts with itself (F7) |
| `robot_radius`, velocity limits | Real chassis | Nav2 params |
| **Minimum turning radius** | **Measured at both locks** ([calibration.md §1.5](../design/calibration.md#15-minimum-turning-radius-measured-not-derived)) | `min_turning_radius` in `config/vehicles/vehicle<n>.yaml`, then `minimum_turning_radius` in Nav2 |

## 5.9 EKF and TF

Three corrections carried over from the design verification
([software.md §7](../design/software.md#7-software-adr-summary)):

1. SLAM `base_frame: base_footprint` vs EKF `base_link` — reconcile to one convention.
2. `navsat_transform` magnetic declination is set for **Lisbon** in B-MROVER — set the local
   value.
3. Nav2's DWB controller is diff-drive-oriented. *Closed 2026-08-09: RPP and SmacPlannerHybrid run instead, and DWB was never run ([ADR-SW2](../design/software.md#adr-sw2-nav2-local-controller-for-ackermann)).*

EKF inputs: `odom0: wheel/odometry` from the new odometry node, `imu0: /imu/data`, which the
**Teensy firmware** publishes from the BNO085 on its second I²C bus — there is no IMU driver to
install on the laptop ([sensors.md §3](../design/sensors.md#3-imu)). The estimator was always
`robot_localization` (finding F11).

## 5.10 Bring-up smoke test

```bash
# EVERY terminal — the number on the vehicle selects its ROS domain (10 + N)
MITT_VEHICLE=2 source ros2_ws/setup_env.sh

# Terminal 1 — vehicle bring-up: agent, ros2_control, twist_mux, LiDAR, camera
ros2 launch mitt_bringup real.launch.py vehicle:=2

# Terminal 2 — verify
ros2 topic hz /mitt/dbw/status          # target >= 50 Hz
ros2 topic echo /mitt/dbw/status --once # mode, faults, measured angle
ros2 control list_controllers           # ackermann + joint_state_broadcaster: active
ros2 run tf2_tools view_frames          # map -> odom -> base_link -> sensors
```

`real.launch.py` checks before it starts anything, and refuses with the reason: the shell is in
the vehicle's domain ([software.md §3.4](../design/software.md#34-ros-domain-one-per-vehicle)),
`mitt_hardware` is installed, and `/dev/mitt_dbw`, `/dev/mitt_lidar` and the camera exist. Pass
`agent:=false` to run the agent in its own terminal and watch its log.

*Written 2026-11-16 and not yet run on a vehicle: `mitt_hardware` did not exist then, so what has
been exercised is the launch file's refusals and its node list, not a bring-up. It starts no IMU
driver because there is none to start: the IMU is on the Teensy and `/imu/data` arrives through the
agent.*

Then run the **identical** stack in simulation and confirm only the plugin differs:

```bash
ros2 launch mitt_bringup sim.launch.py
```

| Link | Target | Measured | ☐ |
|---|---|---|---|
| Command stream (laptop → Teensy) | ≥ 50 Hz | *(record)* | ☐ |
| Steering position loop (Teensy) | ≥ 200 Hz | *(from step 4)* | ☐ |
| Actuation frame (Teensy → MUX → MDDS30) | **measure & pin** | *(from step 4)* | ☐ |
| Status feedback (Teensy → laptop) | ≥ 50 Hz | *(record)* | ☐ |
| IMU | ≥ 100 Hz | *(record)* | ☐ |
| RC override (RC serial) | ~50 Hz | *(record)* | ☐ |

## 5.11 Gate to step 6

- [ ] All apt packages installed and versions recorded
- [ ] **Gazebo pairing settled** (§5.3) and the choice written down
- [ ] `micro_ros_agent` built from source; commit recorded
- [ ] Workspace builds clean; `colcon test` passes
- [ ] udev gives stable `/dev/mitt_dbw` and `/dev/mitt_lidar`; Teensy on a direct port
- [ ] `/mitt/dbw/status` ≥ 50 Hz with **zero session dropouts over 30 min**
- [ ] `ros2_control` controllers active; TF tree complete with no warnings
- [ ] **The same launch runs in sim and on hardware, differing only in the plugin**
- [ ] Chassis dimensions and encoder PPR are *measured* values, not inherited ones
- [ ] Full toolchain pinned in `docs/build/`

---

> [!TIP]
> **You can run the whole autonomy stack right now, with no hardware**
>
> Once the workspace builds, the simulated vehicle will map an indoor world and navigate it
> on this laptop alone — that is Track A, and it does not wait on the vehicle arriving. See
> **[Running the Digital Twin](../run-the-twin.md)** for the tested step-by-step.

---

**Previous:** [4. Firmware bring-up](04-firmware.md) · **Next:** [6. Bench test](06-bench-test.md)
