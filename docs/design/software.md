# MRider Software Design

This document specifies the **ROS 2 software stack** for MRider: which B-MROVER
(`jrkwon/mrover`) packages are reused verbatim, which are adapted, and which are new; the
topic/interface contract between the autonomy laptop and the vehicle; the TF tree and
Ackermann kinematics; the SLAM / Nav2 / EKF configuration plan; and the data-collection +
end-to-end neural-network pipeline for behavior cloning.

It is a sibling of [`architecture.md`](architecture.md) (system architecture),
[`dbw.md`](dbw.md) (drive-by-wire + numeric interface contract),
[`safety.md`](safety.md), [`sensors.md`](sensors.md), [`calibration.md`](calibration.md),
[`vehicle.md`](vehicle.md), and [`bom.md`](bom.md).

**Target:** ROS 2 **Humble** on Ubuntu 22.04 (B-MROVER's validated distro), vehicle interface
via **micro-ROS**. All reuse claims were verified against the local checkout at
`/mnt/data/projects/mrover`; file paths are cited inline.

---

## 1. Reuse posture

The guiding rule is **reuse before invent** — applied honestly. A
[direct re-reading of the B-MROVER source](adr-dbw-architecture-review.md) established which
reuse claims hold and which did not survive contact with the code.

**Reuse that is real, and carries most of MRider's autonomy.** `robot_localization` EKF,
slam_toolbox mapping, Nav2 navigation, the URDF/xacro Ackermann structure, the Gazebo worlds,
the data-collection recorder, and the Keras end-to-end training/inference pipeline. All of it
sits **above** the vehicle interface and is transport-agnostic, so the controller change
below does not touch it. Same distro (Humble), so these port with minimal change.

**Three things change:**

1. **The controller topology** — a single **Teensy 4.1 running micro-ROS** replaces the
   Pixhawk 6C + Arduino Nano pair ([D3](adr-dbw-architecture-review.md#46-decision-adopted-2026-08-07)).
   This retires `mavlink_bridge.py`, the `px4_msgs` dependency, and the XRCE agent from the
   command path (ADR-SW1).
2. **The vehicle interface** — typed `DbwCommand`/`DbwStatus` on one transport with one clock,
   replacing the split MAVLink-command / I²C-feedback arrangement.
3. **Kinematic and frame parameters** — re-parameterized for the chassis, and three B-MROVER
   config artifacts corrected (§4).

> [!WARNING]
> **One reuse claim was withdrawn (finding F3)**
>
> Earlier drafts marked the `ros2_control` hardware interface **REUSE**, citing B-MROVER's
> `carlikebot_system.cpp`. That file is the **unmodified upstream demo stub**: namespace
> `ros2_control_demo_example_11` (`:27`), `read()` assigns
> `state.position = command.position` — echoing the command back as state (`:280`) — and
> `write()` only calls `RCLCPP_INFO` (`:304`). Both are bracketed by the upstream comment
> *"This part here is for exemplary purposes - Please do not copy to your production code"*.
> **There is no hardware I/O in it**, so B-MROVER's `steering_position_controller` is wired
> to a mock. What was reusable is an interface *shape*, not working code. That row is now
> **NEW**.

---

## 2. ROS 2 stack: reused / adapted / new

Legend: **REUSE** = used essentially as-is; **ADAPT** = kept but reconfigured/retargeted;
**NEW** = MRider-authored.

| Subsystem | B-MROVER artifact (verified path) | Status | MRider change |
|-----------|-----------------------------------|--------|---------------|
| MAVLink ↔ ROS 2 command bridge | `dev_ws/src/mrover/mrover/mavlink_bridge.py:79-126` | **RETIRED** | Not used. Note the path it implemented was **MAVLink emitted laptop-side** (`:79-82`, `:105-126` call `mav.manual_control_send()` over its own `mavutil` connection), not XRCE-to-PX4 as earlier diagrams showed (finding F5). Retained as reference for the ±22.5° range only. |
| **Encoder feedback path** | `mavlink_bridge.py:231-260` (`wheel_distance_callback_mavlink`) → `Control` on `/rover` (`:76`) | **RETIRED** | Replaced by typed `DbwStatus` over micro-ROS. Its runtime auto-ranging (`:47-50`, `:243-250`) expands min/max *during operation* and rescales past values, with asymmetric defaults (`-600`, `180`) making boot center arbitrary (F4) — a defect to avoid, not a design to inherit. |
| Micro-XRCE-DDS agent | `agent_config.xml` (domainId 10) | **REPLACED** | `micro_ros_agent` (USB serial transport) instead. Must be **built from source** via `micro_ros_setup` — not available in the Humble apt repositories. |
| PX4 message set | `dev_ws/src/px4_msgs/` | **RETIRED** | Replaced by `mitt_msgs` (`DbwCommand`, `DbwStatus`). Dependency removed entirely. |
| Robot-localization EKF | `dev_ws/src/mrover/config/ekf.yaml` | **ADAPT** | Reuse dual-EKF structure (local `odom` + global `map`+GPS) and `two_d_mode`; retarget inputs (§4), fix magnetic declination. **Note this was already the estimator** — PX4 supplied raw IMU only (F11) — so removing PX4 changes the IMU *driver*, not the estimator. |
| SLAM (slam_toolbox) | `dev_ws/src/mrover/config/slam/mapper_params_online_async.yaml` | **ADAPT** | Reuse CeresSolver online-async mapping; reconcile `base_frame` (§4.1). |
| Nav2 | `dev_ws/src/mrover/config/slam/nav2_params.yaml` | **ADAPT** | Reuse NavFn planner + costmaps; re-evaluate DWB controller for Ackermann (§4.3); re-parameterize `robot_radius`/velocities. |
| ros2_control hardware interface | `dev_ws/src/mrover/hardware/carlikebot_system.cpp` | **NEW** (was mis-marked REUSE — F3) | `mitt_hardware`: a real `hardware_interface` bridging `ros2_control` to the micro-ROS `DbwCommand`/`DbwStatus` topics. B-MROVER's file is an unmodified demo stub with no hardware I/O — see the §1 warning. The reusable part is the *interface shape*: front steer = **position**, rear drive = **velocity**. |
| ros2_control **sim** interface | — | **REUSE (upstream)** | `gz_ros2_control` in simulation. The same controller stack and configs run in sim and on hardware; only this plugin swaps. This is what makes the twin a development vehicle rather than a demo. |
| Ackermann controller | `dev_ws/src/mrover/config/ackermann/carlike_controllers.yaml` | **REPLACE with upstream** | Use `ackermann_steering_controller` from `ros2_controllers` (`ros-humble-ackermann-steering-controller`, available from apt) rather than B-MROVER's fork of `ros2_control_demo_example_11`. |
| Bicycle steering controller | `dev_ws/src/mrover/config/ackermann/carlike_controllers.yaml` | **ADAPT** | `BicycleSteeringController`; re-parameterize `wheelbase`/`wheel_radius` for real chassis (§3.2). |
| URDF / xacro | `dev_ws/src/mrover/description/ackermann/robot_core2_urdf.xacro` | **ADAPT** | Reuse Ackermann structure; replace placeholder dimensions with measured chassis values (§3.2). |
| LiDAR driver | `dev_ws/src/ydlidar_ros2_driver/`, `config/ydlidar_params.yaml` | **REUSE/ADAPT** | Reuse if YDLidar retained; swap driver if a different LiDAR is chosen ([`sensors.md`](sensors.md)). |
| Data-collection recorder | `dev_ws/src/data_collection/data_collection/data_collection_main.py:69-71` | **ADAPT** | Reuse ROS 2 recorder (Control + Odometry + Image); retarget `vehicle_control_topic` to `/mitt/dbw/status`. Phase 2. |
| End-to-end NN training | `neural_net/net_model.py`, `neural_net/train.py`, `drive_train.py` | **REUSE** | Keras PilotNet-class models unchanged. Phase 2. |
| End-to-end NN inference | `dev_ws/src/run_neural/run_neural/run_neural.py` (+ `run_neural_rn.py`) | **REUSE** | Runtime inference node. Phase 2. |
| Teensy firmware | `code/code.ino` | **PORT (logic only)** | Encoder-read logic ported to Teensy hardware quadrature decoders. **PPR not inherited** — the source conflicts with itself (52 PPR in `code.ino:27` vs 16 PPR in its own BOM), so it must be verified on the part fitted (F7). The I²C register map and ASCII prints are dropped. |
| Vehicle interface messages | `mrover_control/msg/Control.msg` | **ADAPT** | `mitt_msgs/DbwCommand`, `DbwStatus` — lineage from `Control.msg` (`timestamp, throttle, steer, steer_angle`), extended with setpoint, ticks, mode, and a fault bitfield. |
| Odometry node | — | **NEW** | Bicycle-model odometry from `DbwStatus` (steer angle + drive ticks) → `wheel/odometry` for the EKF. |
| Validation bench | — | **NEW** | `mitt_bench`: scripts producing the quantified acceptance numbers (steering accuracy, odometry drift, latency). See §8. |

### ADR-SW1 — One transport, one clock, typed messages

- **Decision.** The entire vehicle interface is two typed micro-ROS topics —
  `/mitt/dbw/command` and `/mitt/dbw/status` — over a single USB serial link to the Teensy.
  Retire the MAVLink command path, the `WHEEL_DISTANCE` feedback path, the ASCII serial
  protocol, and the I²C register map.
- **Alternatives.** (a) The superseded split arrangement: MAVLink command via PX4, feedback via
  a separate Nano→I²C/USB path. (b) A hand-rolled framed binary protocol on the same link
  (**retained as the fallback** if no Humble `micro_ros_arduino` release exists — see
  [`dbw.md §9`](dbw.md#9-teensy-41-firmware-platform-and-version-pinning)).
- **Rationale.** Under the split arrangement, command and feedback shared **neither a clock nor
  a transport**. A symptom observed at the ROS layer could originate in any of four subsystems,
  and no single log contained both sides of the loop — which is precisely the "integration
  complexity" the lab diagnosed as a root cause of the previous generations falling short.
  One transport with one clock makes `ros2 topic echo` authoritative and `ros2 bag` complete.
- **Consequence.** The link now carries the **steering setpoint** as well as feedback, so a USB
  dropout removes the setpoint — a genuine regression analyzed and accepted in
  [safety.md failsafe row 2](safety.md#2-failsafe-matrix). USB session stability is a Stage 0
  measured gate, not an assumption.

---

## 3. Interfaces, topics, and kinematics

### 3.1 Topic / interface contract

| Topic | Type | Direction | Notes |
|-------|------|-----------|-------|
| `/mitt/dbw/command` | `mitt_msgs/DbwCommand` | `mitt_hardware` → Teensy (micro-ROS) | `steering_angle` (**rad**), `speed` (m/s). ≥ 50 Hz; staleness > 500 ms → `ESTOP`. |
| `/mitt/dbw/status` | `mitt_msgs/DbwStatus` | Teensy → stack (micro-ROS) | Measured angle, setpoint, wheel speed, cumulative ticks, mode, fault bitfield. ≥ 50 Hz. |
| `/imu/data` | `sensor_msgs/Imu` | Teensy → EKF (micro-ROS) | BNO085 on the Teensy's second I²C bus; `frame_id: imu_link`, ≥ 100 Hz. No laptop-side driver ([sensors.md §3](sensors.md#3-imu)). EKF `imu0`. |
| `/scan` | `sensor_msgs/LaserScan` | LiDAR → SLAM | slam_toolbox `scan_topic: /scan`. |
| `/camera/image_raw` | `sensor_msgs/Image` | camera → recorder/NN | The name the twin publishes and `real.launch.py` remaps the camera driver onto. *B-MROVER's recorder defaulted to `/camera/color/image_raw`, a RealSense name; this row carried it until 2026-11-16 although nothing in MRider ever published it.* |
| `wheel/odometry` | `nav_msgs/Odometry` | odometry node → EKF | Bicycle model from `DbwStatus`. EKF `odom0` (`ekf.yaml`). |
| `odometry/gps` | `nav_msgs/Odometry` | navsat → map-EKF | EKF `odom1` (global). Phase 2. |

Nav2 and the behavior-cloning policy both drive `ros2_control`'s
`ackermann_steering_controller`, which reaches the vehicle through `mitt_hardware` — so
teleop, Nav2, and the learned policy all use **the same single datapath**, in both simulation
and hardware.

**Message lineage.** `DbwStatus` descends from `dev_ws/src/mrover_control/msg/Control.msg`,
whose verified fields are:

```
uint64  timestamp     # microseconds since system start
float64 throttle
float64 steer
float64 steer_angle
```

MRider retains `timestamp` and `steer_angle` (now **radians**, from the absolute load-side
sensor) and adds `steering_setpoint`, `wheel_speed`, `drive_ticks`, `mode`, and `faults`.
Full field tables are in [`dbw.md §10.1`](dbw.md#101-primary-transport-micro-ros-typed-messages).

### 3.2 Ackermann kinematic parameters

The chassis is **TBD** ([`vehicle.md`](vehicle.md)), so kinematics are **parameterized**.
B-MROVER's values are the reference model, to be replaced with measured values after purchase
and set once in [`calibration.md`](calibration.md).

| Parameter | B-MROVER reference (verified) | Source | MRider action |
|-----------|-------------------------------|--------|---------------|
| Steering range | **±22.5°** | `robot_core2_urdf.xacro:26` (`steer_limit_deg=22.5`); cross-confirmed by the bridge count→±22.5° map (`mavlink_bridge.py:251-253`) and `steering_angle_max: 22.5` (`config/data_collection/rover_template.yaml`) | Keep as design target; re-verify mechanical limit on real column ([`calibration.md`](calibration.md)). |
| Wheelbase | `0.325` m (controller) / placeholder `1.3` m chassis in URDF | `carlike_controllers.yaml:13`; `robot_core2_urdf.xacro:15` | Measure on real chassis; set `wheelbase`. |
| Track (wheel separation) | `wheel_separation_w = 0.4` m (sim placeholder) | `robot_core2_urdf.xacro:9-10` | Measure; set track. |
| Wheel radius | `0.1397` m | `robot_core2_urdf.xacro:19` | Measure; also drives `robot_radius` sanity in Nav2. |
| Steer joint type | `revolute`, limits ±22.5° | `robot_core2_urdf.xacro:148-156` (`virtual_front_wheel_joint`) | Keep. |
| Drive joint type | `continuous` | `robot_core2_urdf.xacro:187-193` (`virtual_rear_wheel_joint`) | Keep. |

> **Note (honest caveat):** B-MROVER's URDF mixes a simulation chassis (`chassis_length=1.3`)
> with a much smaller controller `wheelbase=0.325`; these are simulation artifacts, not a
> real measurement. MRider treats **all** dimensions as placeholders until measured. The one
> value that is consistent across three independent files — the **±22.5° steering range** — is
> adopted as the design target.

**Three vehicles, one set of estimates, three overlays** *(decided 2026-11-17)*. Three teams build
three vehicles and no two will measure the same wheelbase. `mitt_description/config/
mitt_dimensions.yaml` stays the estimates. What team *N* has measured is
`config/vehicles/vehicle<N>.yaml`: a key there replaces the estimate for vehicle *N* only, and a key
absent from it is still an estimate — so the overlay shows at a glance what has been measured.

| Consumer | How it gets vehicle *N*'s values |
|---|---|
| URDF | `xacro … vehicle:=N` merges the overlay (`urdf/mitt_dimensions.xacro`) |
| `ackermann_steering_controller` | `mitt_controllers.yaml` holds its own copy of five numbers; the launch files generate a copy of that file with the vehicle's values (`mitt_description/config/vehicle_config.py`) |
| Both launch files | `sim.launch.py vehicle:=N` is the twin of vehicle *N*; `real.launch.py vehicle:=N` is the vehicle. `vehicle:=0`, the twin's default, is the estimates |
| Nav2 | `nav2.launch.py vehicle:=N` generates a copy of `nav2_params.yaml` with three things replaced: the costmap **footprint** (the outline of that vehicle's body box and wheels, edges rounded outward to a centimeter), the costmaps' **`inflation_radius`** (the distance from `base_link` to that footprint's farthest corner, rounded up to 5 cm; §4.7) and the planner's **`minimum_turning_radius`** (5 % above that vehicle's measured `min_turning_radius`). The committed file stays the estimates. With `use_sim_time:=false` it refuses to start unless `vehicle:=` is 1, 2 or 3, the shell is in that vehicle's ROS domain (§3.4), and that vehicle's `min_turning_radius` has been measured |

Verified 2026-11-17 in the twin with a test overlay: the controller reported the overlay's
wheelbase and wheel radius, and both controllers activated. Verified 2026-11-18, again with a test
overlay and without the twin running: the generated Nav2 file differed from the committed one in
the two footprints and the planner radius and nowhere else, `planner_server` and both costmaps
reported the generated values, and each of the three real-vehicle refusals fired. Nav2 has not
planned a path on it. No vehicle has measured values yet.

### 3.3 TF tree

MRider follows REP-105: `map` → `odom` → `base_link` → sensor frames. The `map`→`odom`
transform is published by the global (map) EKF / SLAM; `odom`→`base_link` by the local EKF;
sensor frames are static (URDF).

```mermaid
flowchart TD
    map["map"] --> odom["odom"]
    odom --> base["base_link"]
    base --> cam["camera_link<br/>(front camera)"]
    base --> lidar["laser / lidar_link<br/>(/scan)"]
    base --> imu["imu_link<br/>(BNO085-class IMU)"]
    base --> gnss["gnss_link<br/>(optional GNSS)"]
    base --> fsteer["front_steer<br/>(virtual_front_wheel_joint, ±22.5°)"]
    base --> rwheel["rear_wheel<br/>(virtual_rear_wheel_joint)"]
```

Extrinsics (camera/LiDAR → `base_link`), IMU alignment, and steering zero are established in
[`calibration.md`](calibration.md).

**Passive front wheels must still be declared to `ros2_control` — fixed 2026-08-09.** The
front road wheels free-wheel: nothing drives them, so they were initially left out of the
`<ros2_control>` block. The consequence was not cosmetic. `joint_state_broadcaster` only
publishes joints it knows about, so `robot_state_publisher` could not compute
`front_{left,right}_wheel_link`, and **those two frames were absent from TF altogether** —
surfacing as errors on the RobotModel display in RViz. They are now listed with
`state_interface` only and no `command_interface`.

Declaring them `fixed` would also have silenced RViz and would have been the wrong fix:
Gazebo would then *drag* the front wheels rather than roll them, quietly corrupting the
steering and friction behavior the twin exists to reproduce.

**This creates a Track B obligation.** `ros2_control` validates the URDF against the hardware
plugin and refuses to start on a mismatch, so `mitt_hardware/MittSystem` must export these
two interfaces. The real vehicle has **no front-wheel encoders**, so what it reports will be
a kinematic estimate, `ω = v / wheel_radius`, not a measurement. Nothing in the stack may
consume them as feedback — same rule as the shared rear encoder (ADR C).

### 3.4 ROS domain: one per vehicle

**Decided 2026-11-16. Vehicle *N* uses ROS domain 10 + *N*.**

| | `ROS_DOMAIN_ID` | Set by |
|---|---|---|
| Digital twin, any laptop | 0 (unset) | nothing — `ROS_LOCALHOST_ONLY=1` already makes each machine an island |
| Vehicle 1 | **11** | firmware build for vehicle 1 · `MITT_VEHICLE=1 source ros2_ws/setup_env.sh` |
| Vehicle 2 | **12** | firmware build for vehicle 2 · `MITT_VEHICLE=2 source ros2_ws/setup_env.sh` |
| Vehicle 3 | **13** | firmware build for vehicle 3 · `MITT_VEHICLE=3 source ros2_ws/setup_env.sh` |
| Vehicle 88 | **98** | firmware build for vehicle 88 · `MITT_VEHICLE=88 source ros2_ws/setup_env.sh` |

Vehicles 1 to 3 are the course vehicles. **Vehicle 88 is a vehicle built outside the course**
([Builder's Path](../build/builders-path.md)), added 2026-11-29. It was given a number of its own
so that vehicle 0 keeps its one meaning, the unmeasured estimates, which both launch files refuse
on hardware. Domain 98 is inside the range ROS 2 documents as safe on Linux (0 to 101).

**Why a vehicle needs what the twin does not.** Three vehicles are built and driven in one room.
`ROS_LOCALHOST_ONLY=1` keeps each laptop's traffic on loopback, and while it is set the domain
number is irrelevant. But it is one exported variable, and the first time a team wants RViz on a
second laptop somebody will switch it off. On a shared domain that puts three vehicles on one
graph: `/mitt/dbw/command` from team A's joystick is a valid command to team B's Teensy, and
nothing anywhere reports an error. A domain per vehicle makes the isolation survive that.

**Why 11–13 and not 1–3 or 0–2.** The digit is the vehicle's number, so the value can be checked
by looking at the car. None of them is 0, so a laptop left in the twin's default domain cannot
reach a vehicle either.

**The firmware names the domain, not the agent.** A micro-ROS client asks for its own domain when
it creates its session; exporting `ROS_DOMAIN_ID` in the agent's terminal does not move it. So
the number is a **build-time constant of each vehicle's firmware**
([build step 4](../build/04-firmware.md#bring-up-micro-ros)), and the laptop is what has to match.
*Stated from the micro-ROS client API, not from a test: no vehicle firmware exists as of
2026-11-16, so the first Stage 0 bring-up is where this is confirmed.*

**Three places hold the rule, and they are checked against each other** (check 25 in
`scripts/check_docs.sh`): `DOMAIN_BASE` in `mitt_bringup/launch/real.launch.py`, the `case` in
`ros2_ws/setup_env.sh`, and this section. `real.launch.py` will not start unless the shell's
`ROS_DOMAIN_ID` is the one its `vehicle:=` argument implies.

**Not covered.** Two laptops deliberately put in the same vehicle's domain with localhost-only
off will both command it; that is a choice, not an accident. And the hardware override layers do
not depend on any of this ([safety.md §1.2](safety.md#12-live-override-inside-dbw-mode-two-layers)).

---

## 4. SLAM / Nav2 / EKF configuration plan

Grounded in B-MROVER's existing configs, with three specific corrections MRider must make.

### 4.1 robot_localization EKF — `config/ekf.yaml`

B-MROVER runs a **dual-EKF** setup (verified):

- `ekf_filter_node` (local): `world_frame: odom`, fuses `odom0: wheel/odometry` (vx, vy,
  vyaw) and `imu0: imu/data` (yaw, vyaw, ax). `two_d_mode: true`, `frequency: 30.0`,
  `sensor_timeout: 0.1`, frames `map`/`odom`/`base_link`.
- `ekf_filter_node_map` (global): `world_frame: map`, adds `odom1: odometry/gps` (x, y) plus
  a `navsat_transform` node for GNSS fusion.

**MRider plan:**
- Keep the dual-EKF structure and `two_d_mode` (planar ride-on).
- Retarget `odom0: wheel/odometry` to odometry derived from `/mitt/dbw/status` (bicycle model
  from steer angle + drive ticks) — a new odometry node performs the conversion.
- Keep `imu0: imu/data`, now published by the **Teensy firmware** from the BNO085 on its second
  I²C bus ([sensors.md §3](sensors.md#3-imu)). Note this is a *source* swap only: B-MROVER's estimator was already `robot_localization` with PX4
  supplying raw `sensor_combined` (finding F11), so the fusion structure is unchanged.
- **Correction:** `navsat_transform.magnetic_declination_radians` is set for **Lisbon** in
  B-MROVER (`ekf.yaml`, `# For lat/long of Lisbon, Portugal`). MRider must set the local
  (Ann Arbor) declination — tracked in [`calibration.md`](calibration.md). GNSS is optional
  ([`sensors.md`](sensors.md)); the map-EKF runs GNSS-free until a receiver is added.

### 4.2 slam_toolbox — `config/slam/mapper_params_online_async.yaml`

Verified: `solver_plugin: CeresSolver`, `mode: mapping`, `odom_frame: odom`, `map_frame: map`,
`scan_topic: /scan`, `resolution: 0.05`, `max_laser_range: 10.0`, `transform_publish_period:
0.02`.

**MRider plan:** reuse as-is for mapping; switch `mode` to `localization` (with a saved map)
for repeat runs. **Correction:** `base_frame: base_footprint` here, but the EKF uses
`base_link`. MRider must reconcile these to one convention (recommend `base_link` throughout,
or add a static `base_link`→`base_footprint` transform) so TF stays consistent.

### 4.3 Nav2 — `config/slam/nav2_params.yaml`

Verified plugins: controller `FollowPath: dwb_core::DWBLocalPlanner` (`max_vel_x: 0.26`,
`max_vel_theta: 1.0`, `max_vel_y: 0.0`), planner `GridBased: NavfnPlanner`
(`expected_planner_frequency: 20.0`), recoveries `spin`/`back_up`/`wait`, `robot_radius:
0.1397`.

**MRider plan:** reuse NavFn planner and costmap layers; re-parameterize `robot_radius` and
velocity limits for the real (larger) chassis. **Design note (ADR-SW2 below):** DWB is a
diff-drive/omni-oriented local planner; on a true Ackermann vehicle with a ±22.5° steering
limit, a curvature-aware controller (e.g., Regulated Pure Pursuit) is often a better fit.
MRider keeps DWB as the reused default for first bring-up and flags RPP as the evaluation
alternative.

#### ADR-SW2 — Nav2 local controller for Ackermann

- **Decision.** Start with B-MROVER's DWB (reuse), evaluate Regulated Pure Pursuit as a
  swap after basic navigation works.
- **Alternatives.** DWB only (max reuse, but ignores the non-holonomic turning constraint);
  RPP from the start (better kinematic fit, less directly reused).
- **Rationale.** Reuse-first for bring-up velocity; the ±22.5° minimum-turn-radius constraint
  is real and may make DWB paths infeasible, so RPP is pre-registered as the fallback with a
  concrete trigger (path-tracking error or infeasible commands during turning tests).
- **RESOLVED 2026-08-08 — RPP adopted, DWB never run.** The pre-registered trigger is met
  *analytically*, before any test: `R_min = 0.63 / tan(22.5°) = 1.52 m`. DWB samples angular
  velocities assuming the base can rotate about its own center, which this vehicle cannot, so
  most of its velocity space is physically unreachable. Running it first to watch it fail
  would have spent a week confirming trigonometry. The reuse-first instinct was right in
  general; it loses to a number here. Planner remains NavFn — but see §4.4 F-N3: NavFn
  ignores kinematics, and `SmacPlannerHybrid` is the next step if precise pose arrival is
  needed.

---

### 4.4 Nav2 bring-up in the twin — RESULT 2026-08-08

First end-to-end Nav2 run in the depot world. **Navigation works**, with one config change
and two structural fixes. All four findings below were failures in the *stack wiring or the
vehicle's kinematics*, not in Nav2.

**Verified result.** From a 90%-explored SLAM map (525×302 @ 5 cm, 3989 wall cells, saved to
`mitt_navigation/maps/depot.{pgm,yaml}`), the vehicle accepted a goal 12.95 m away, planned,
drove across the map, and stopped 0.43 m from it — `bt_navigator: Goal succeeded`.

**F-N1 — Nav2's output reached nothing.** `twist_mux` owns the remap onto
`ackermann_steering_controller/reference_unstamped`, and it was launched from
`teleop.launch.py`. An autonomy-only session (sim + slam + nav2, no joystick) therefore had
no mux: `/cmd_vel` had one publisher and **zero subscribers**. Nav2 accepted goals, planned,
and commanded into the void while the vehicle sat still — with no error anywhere. Moved to
`mitt_control/launch/twist_mux.launch.py`, included by `sim.launch.py`. Its `navigation`
input was also corrected from `cmd_vel_nav` to `cmd_vel`: on Humble the former is the
*input* to `velocity_smoother`, so subscribing there silently bypassed acceleration limiting.

**F-N2 — the stock behavior trees will not load.** They call `Spin` and `BackUp`;
`behavior_server` loads only `wait`, because this vehicle can do neither. Result:
`Exception when loading BT: Action server spin not available`, `bt_navigator` stuck
unconfigured, and `lifecycle_manager` aborting bringup of the **whole** stack. The symptom
misleads badly — planner, controller and both costmaps report `active` while navigation is
simply absent and no goal is ever accepted. Fixed with MITT trees in
`mitt_navigation/behavior_trees/`; both `navigate_to_pose` and `navigate_through_poses` must
be overridden, since `bt_navigator` loads both at configure time.

**F-N3 — the goal checker was asking for a parallel park.** At 0.25 m / 0.35 rad the vehicle
arrived within 0.75 m and then **orbited the goal indefinitely** — (-4.19,-1.46),
(-5.41,0.43), (-2.28,0.81), (-4.51,-1.35), repeating. It never converged and never failed.
With a 1.52 m turning radius, no in-place rotation, and `allow_reversing: false`, a 0.75 m
pose error is not reducible: the car can only loop past and retry. Widened to 0.6 m / 0.6 rad
(~40% of the turning radius, achievable in one pass). **This is a workaround.** Precise pose
arrival needs the kinematically-aware planner ADR-SW2 already pre-registered —
`SmacPlannerHybrid`, which takes `minimum_turning_radius` directly.

**F-N4 — the vehicle can trap itself, and no software recovery exists.** Given a goal 0.05 m
from a wall, RPP correctly drove to it and refused the last meter (`detected collision
ahead!`). But that left the car nosed up to the obstacle, where **every subsequent plan
starts in collision**: it cannot spin, cannot reverse, and clear-costmap-then-wait changes
nothing. A U-turn goal from that pose failed identically. Recovery required reversing under
manual command.

This is the safety model working as designed rather than a defect — `safety.md §1.2` already
states recovery is an operator taking the RC sticks — but it is now *demonstrated*, and it
sets a real operational constraint: **an autonomous run that noses into an obstacle is over
until a human intervenes.** *(This paragraph ended, until 2026-11-19, by calling reverse a
hardware question because the vehicle had no rear sensing. It has: see the correction in §4.5.)*

**Method note.** Two goals were rejected before a valid test was possible — one 0.05 m from
a wall, one in free space not *connected* to the robot. Goals for this vehicle must be
checked for footprint-scale clearance (≥ ~1 m, since the footprint reaches 0.81 m ahead of
`base_link`) **and** for connectivity, not merely for being unoccupied.

**Still open.** `ros2 action send_goal /navigate_to_pose` hangs without the server ever
logging receipt; publishing to `/goal_pose` works and is what the runs above used. Not yet
diagnosed — it may share a root cause with the RMW issue in §6.2.1.

Note also that `ros2 topic pub --once /goal_pose` is unreliable: the publisher exits before
DDS discovery completes and the goal is silently dropped, with no error and no log line.
Use `ros2 topic pub -r 2` under a `timeout`, or RViz's **2D Goal Pose** button.

### 4.5 Planner swap to SmacPlannerHybrid — RESOLVED 2026-08-09

§4.4 F-N4 recorded that a vehicle which noses into an obstacle is stuck until a human
reverses it. Testing made the deeper problem clear: it was not only the trap case. **NavFn
plans as though the robot were a free-turning point**, so it routinely returned paths this
car cannot drive, and RPP rejected them mid-follow with `detected collision ahead!` on
geometry that was never feasible. Tuning the controller could not fix a path that is
undrivable by construction.

**Planner is now `nav2_smac_planner/SmacPlannerHybrid`,** searching (x, y, heading) with
Reeds-Shepp curves bounded by `minimum_turning_radius: 1.6`. This closes the second half of
ADR-SW2, which pre-registered exactly this step. `allow_reversing` is now `true` on RPP —
note it was *inert* before this change, because RPP only reverses where the path reverses
and NavFn never produced such a path. The two changes only work together.

**Verified.** From a 58.9%-explored map: a 8.98 m traverse succeeded (stopped 0.44 m from
goal). Then the decisive test — a goal **2.5 m directly behind** the vehicle, geometrically
impossible forward-only at a 1.6 m turning radius. The vehicle reversed 2.1 m in a straight
line, heading unchanged at ~3°, and arrived 0.40 m from the goal. Before this change that
maneuver had no solution at all.

**Reverse is deliberately expensive, not merely permitted** (`reverse_penalty: 2.5`): a
maneuver of last resort, used to leave a dead end and not to shortcut a turn. 2.5 is the value
the run above was verified with, and it is a tuning value.

**Autonomous reverse on a real vehicle is unproven**, because it has been driven in the twin
only. The first reverse goals on a vehicle are a team's test to run, at walking speed with the
operator on the sticks, like every first run in [build step 8](../build/08-autonomous.md).

*CORRECTED 2026-11-19. Until then this section said the vehicle had no rear sensing: that the
LiDAR faced forward, that reverse was blind and ran on costmap memory, and that Track B had to
choose between adding rear sensing, capping reverse in firmware, and forbidding autonomous
reverse on hardware. The premise was wrong, and it was never checked against this repo's own
sensor pages. The LiDAR is a 360° unit on a cap on top of the mast, above the roofline
([sensors.md §5](sensors.md#5-mounting-mast-concept), `mitt_sensors.xacro`), so the costmap behind the vehicle is updated
from live scans as the costmap ahead is. `BackUp` was excluded on the same premise; Nav2's
`BackUp` also checks the local costmap before it moves. Neither parameter has been changed: the
reason given for them has.*

*What is true, in every direction and not only behind: a 2D LiDAR sees one slice at mast height
and nothing lower, the camera looks forward and Nav2 does not use it, and there is no bumper or
contact sensor.*

`minimum_turning_radius` is the one place the turning circle enters Nav2. Its 1.6 is the derived
`0.63 / tan(22.5°) = 1.52 m` plus margin, and the real figure is **measured by each team on its
own vehicle** ([calibration.md §1.5](calibration.md#15-minimum-turning-radius-measured-not-derived)),
recorded as `min_turning_radius` in that vehicle's overlay (`config/vehicles/vehicle<N>.yaml`,
§3.2). `nav2.launch.py vehicle:=N` then plans at 5 % above that vehicle's own figure; the 1.6 in
the committed file is checked against the estimate only (`scripts/check_vehicle_dims.py`).

*Until 2026-11-16 this paragraph named a second parameter, `min_turning_radius` on `FollowPath`,
and the config carried it. Nav2 1.1.20's RPP declares no such parameter — the name is absent from
the installed library — so the key was ignored at runtime. It has been removed. RPP stays inside
the turning circle because the path it follows was planned inside it, not because of a setting of
its own.*

### 4.6 Does the vehicle need `BackUp`? — RESULT 2026-11-19

`BackUp` was left out of the behavior trees in August for a reason that §4.5 now records as
wrong. That does not make it needed. This is the trial that asked.

**Setup.** Twin, headless (`sim.launch.py gz_args:="-r -s"`), estimates (`vehicle:=0`), AMCL on
the committed `maps/depot.yaml`, Nav2 from `nav2.launch.py`. Repo at `9e5406a` plus the
`map_server` block that became `6099516`. The vehicle was driven on the joystick input until its
nose was pressed 3–5 cm into an obstacle, and then given a goal on `/goal_pose`. "With `BackUp`"
is the same parameter file with `backup` added to `behavior_plugins` and
`<BackUp backup_dist="0.30" backup_speed="0.05"/>` after `Wait` in the recovery `RoundRobin`,
the stock Nav2 values.

| # | Config | Pressed into | Goal | Outcome |
|---|---|---|---|---|
| 1 | committed | post, 2 cm short | 3.6 m behind | reversed 3.1 m, **succeeded** |
| 2 | committed | post | beyond the post | reversed, went round, **succeeded** |
| 3 | committed | wall, at ~59° | (4.0, 1.5) | **never moved**: RPP `detected collision ahead!`, three waits, failed |
| 4 | with `BackUp` | same pose as 3, vehicle not moved | (4.0, 1.5) | `backup completed`, left the wall, drove 3.4 m, then stalled near (5.0, 3.1) and failed; a second `BackUp` there was refused: `Collision Ahead - Exiting DriveOnHeading` |
| 5 | with `BackUp` | wall, ~98° | 2 m straight behind | **succeeded**, `BackUp` never called |
| 6 | with `BackUp` | wall, ~97° | (4.0, 1.5) | **succeeded**, no recovery at all |
| 7 | with `BackUp` | wall, ~89° | (4.0, 1.5) | six RPP refusals, one `BackUp`, **succeeded** |
| 8 | committed | wall, ~86° | (4.0, 1.5) | left the wall unaided, then stalled near (4.8, 2.4) and failed |

**What it shows.**

- **The committed configuration usually frees itself.** The planner plans a reverse segment and
  RPP follows it (runs 1, 2 and 8, and 5 and 6 where `BackUp` was available and unused).
  *Corrected the same day by §4.7: it freed itself because the planner did not see the wall it
  was pressed into. With the inflation radius fixed, the planner refuses a start pose that is in
  collision, which is the right answer.*
- **It does not always.** In run 3 the vehicle never moved, and in run 4 `BackUp` freed it from
  that same pose. That pair is the only direct comparison, and the oblique pose of run 3 was not
  reproduced.
- **`BackUp` is not blind.** In run 4 it refused to reverse towards an obstacle behind the
  vehicle. That is the costmap check §4.5 describes, observed.
- **Runs 4 and 8 stalled mid-route, not at the wall**, both while reversing near (5, 2.4–3.1),
  with RPP refusing on every retry. `BackUp` did not clear it. Diagnosed in §4.7.

**Decision: `BackUp` stays out.** One direct comparison is thin evidence for a change to what a
real vehicle does unprompted, the case it fixes is rare and is already covered by the operator
on the RC sticks ([safety.md §1.2](safety.md)), and `backup_speed: 0.05` has never been tried on
a real motor. Putting it back needs the plugin in `behavior_server` and the node in both trees.
§4.7 changes one of the reasons and not the decision: a vehicle pressed into a wall is now
refused by the planner, but a vehicle stopped 5 cm short of it, which is where Nav2 itself
stops, drove out in every run.

**Limits.** Eight runs, one world, one map, no fixed seed; runs 6 and 7 differ under the same
conditions. Why RPP refused in run 3 is not known. The logs and the two modified files are in
`.omc/artifacts/backup-trial-2026-11-19/` on the instructor's machine, which is not in this
repository.

**Found on the way.** `localization.launch.py` had never loaded a map: `nav2_params.yaml` had no
`map_server` block for `nav2_bringup` to rewrite `yaml_filename` in. Fixed in `6099516`.

### 4.7 The planner did not see the front corners — RESOLVED 2026-11-19

**Symptom.** The mid-route stall of §4.6: reversing past a 0.2 m post near (5.3, 2.5) in the
depot map, the vehicle stopped and RPP logged `detected collision ahead!` on every retry until
the goal failed. Reproduced on the first attempt, at (4.83, 2.34), yaw 70°.

**What was there.** The post was 0.13 m outside the right edge of the footprint, level with the
LiDAR. The planned path reversed along a minimum-radius arc, and on that arc the front-right
corner sweeps a circle about 1 cm larger than the post's distance from the turning center. RPP,
checking the footprint against the local costmap, was right to refuse. The planner had returned
a path it should not have.

**Cause.** `inflation_radius` was **0.55 m** in both costmaps, under a footprint whose farthest
corner is **0.857 m** from `base_link`. `SmacPlannerHybrid` saves time by skipping the footprint
collision check wherever the cost under `base_link` is below the cost at the circumscribed radius
(`findCircumscribedCost`, `nav2_smac_planner/utils.hpp`). That shortcut assumes inflation reaches
the circumscribed radius. Here the cost is zero from 0.55 m outward, so an obstacle between
0.55 m and 0.857 m from `base_link` was never checked, and that band is exactly where the front
corners are. The planner's internal values were not printed; the trial below is the evidence.

**Fix.** `inflation_radius: 0.90` in both costmaps: the circumscribed radius rounded up to 5 cm.
It is now derived, not typed: `vehicle_config.inflation_radius()` computes it from the
footprint, `nav2.launch.py vehicle:=N` generates it for a vehicle whose measured body differs,
and `scripts/check_vehicle_dims.py` fails if the committed value is not the rule applied to the
estimates.

**Trial.** Same twin setup as §4.6. "Stuck pose" runs change only the parameter file, with the
vehicle not moved in between.

| Test | 0.55 (before) | 0.90 (after) |
|---|---|---|
| Stuck beside the post at (4.83, 2.34), goal (4.0, 1.5) | 28 refusals over two goals, failed | reached |
| Stuck beside the post at (4.56, 1.91), goal (4.0, 1.5) | 28 refusals over two goals, failed | reached, no refusal |
| Nose 5 cm from the wall, then goal (4.0, 1.5) | stuck in 1 of 3 | reached in 7 of 7; one run logged two refusals on the way |
| Nose pressed 3–5 cm into the wall | drove out in most runs (§4.6) | refused in 3 of 3: `Starting point in lethal space!` |

The first four of the seven "after" runs changed the global costmap only; the last three, and
the committed file, change both. The committed file was then run through `nav2.launch.py`
itself, three more times from the wall: reached in 3 of 3, one run logging four refusals on the
way. `local_costmap` reported `inflation_radius` 0.9; the same query to `global_costmap`
answered `Node not found` and was not repeated.

**What changes for a team.** Paths keep further from obstacles, and a gap that was planned
through at 0.55 may now be refused. A path that is returned is one the controller will follow.
A vehicle that has been pushed into contact with an obstacle is not planned out of it: that is
the operator's recovery, as before.

**Limits.** One world, one stretch of one route, no fixed seed. 0.90 is the rule's value, not
the best of several tried. Logs are in `.omc/artifacts/inflation-trial-2026-11-19/` on the
instructor's machine, not in this repository. Twice in two days Nav2's lifecycle bring-up hung
at `configure` with `failed to send response to /controller_server/change_state (timeout)` and
came up on a relaunch. Not diagnosed, and not connected to this finding by any evidence.
*(§4.8 finds one cause of a bring-up that does not finish. It is not shown to be this one.)*

### 4.8 Nav2 does not come up until AMCL has a pose — RESULT 2026-11-20

**Symptom.** `localization.launch.py` is running, `nav2.launch.py` is started, and bring-up never
finishes. `Managed nodes are active` does not appear, no goal is accepted, and there is no error.
`controller_server` and `smoother_server` report `active`; `planner_server` sits in its
activation, and everything after it stays `inactive`.

**Cause.** AMCL here has `set_initial_pose: false`, so until it is given a pose it publishes no
`map` → `odom`, and the `map` frame does not exist. `planner_server` activates its global costmap,
which waits for `base_link` in `map`, and the lifecycle manager waits for the planner. The only
sign is an `INFO` line, repeated about twice a second:

```
[global_costmap.global_costmap]: Timed out waiting for transform from base_link to map to become available
```

It is not a fault and nothing has to be restarted: Nav2 is waiting for the pose.

**Trial, in the twin, depot world and map, commit `787c4b7`.** One simulator; for each cycle
`localization.launch.py`, then `nav2.launch.py`, then up to 150 s for `Managed nodes are active`.

| Initial pose | Cycles | Came up | Time to active |
|---|---:|---:|---|
| Never given | 10 | **0** | not within 150 s; 311 of the lines above in the first cycle |
| Published to `/initialpose` before Nav2 was started | 8 | **8** | 12–14 s |
| Published 45 s after Nav2 was started | 4 | **4** | 54–55 s, that is about 10 s after the pose |

**What changes for a team.** Give AMCL its **2D Pose Estimate before starting Nav2**, or give it
afterwards and wait: Nav2 finishes on its own. With `slam.launch.py` this does not arise, because
`slam_toolbox` publishes `map` → `odom` from its first scan.

**Limits.** 22 cycles on one machine, twin only. The pose was published from the command line at
the spawn point, not set in RViz. The `change_state (timeout)` error recorded in §4.7 did **not**
occur in any of the 22 cycles, so this explains a bring-up that never finishes and does not
explain that error. It may be the same event seen differently, since a pose published before AMCL
is active is dropped and leaves this state; that is a guess, not a result. Logs are in
`.omc/artifacts/lifecycle-trial-2026-11-20/` on the instructor's machine.

**A second way into the same state: the EKF died.** In one of 24 starts of
`localization.launch.py` that day, `ekf_node` exited with code -11 (a segmentation fault) within
seconds of starting. The EKF is the only publisher of `odom` → `base_link`, so AMCL accepted the
pose and still could not place the vehicle in `map`, and Nav2 waited exactly as above. The one line
that tells the two apart is in the **localization** terminal:

```
[ERROR] [ekf_node-1]: process has died [pid ..., exit code -11, ...]
```

Relaunching localization cleared it. Seen once, not reproduced, cause unknown.

**Follow-up on §4.7, same day, commit `8aa18e8`.** Eight goals alternating between (4.0, 1.5) and
(0.5, 0.0), both in open floor, with the committed parameters: **8 of 8 reached.** RPP printed
`detected collision ahead!` three times in all, in two of the four runs back towards (0.5, 0.0),
which ends about 1.2 m from a wall, and never on the way out. So the refusals that remain after
§4.7 are brief, come near a wall, and did not fail a goal here. Eight runs, one pair of points.

---

## 5. Data collection + end-to-end NN pipeline

MRider reuses B-MROVER's behavior-cloning pipeline nearly verbatim.

### 5.1 Data collection

`dev_ws/src/data_collection/data_collection/data_collection_main.py` (ROS 2) subscribes
(verified `:69-71`):

- `Control` on `vehicle_control_topic` (steering + throttle label),
- `Odometry` on `base_pose_topic` (pose/velocity),
- `Image` on `camera_image_topic` (front camera),

and records synchronized samples to `e2e_data`. Config
`config/data_collection/rover_template.yaml` sets `camera_image_topic:
/camera/color/image_raw`, `vehicle_control_topic: /rover`, `steering_angle_max: 22.5`, and the
image crop/size.

**MRider change:** retarget `vehicle_control_topic` from `/rover` to **`/mitt/dbw/status`**
(the steering-angle-labeled source), and `base_pose_topic` to the EKF odometry output.
The legacy ROS 1 `data_collection_board.py` (rospy / `ScoutControl`) is **not** used.

> [!NOTE]
> **Phase 2**
>
> Behavior cloning is deferred out of semester 1 (§8). It is documented here because the
> pipeline is reused intact and the **label quality depends on the DBW work**: B-MROVER's
> steering labels came from a runtime-auto-ranged incremental encoder whose zero drifts
> (F4), which is a poor training signal. MRider's absolute load-side angle is a materially
> better label, and that is a research contribution in its own right.

### 5.2 End-to-end model

`neural_net/net_model.py` defines Keras models (verified): `model_ce491` is the classic
PilotNet architecture (Conv 24→36→48→64→64 with a normalization `Lambda x/127.5−1.0`, then
Dense 100→50→10→`num_outputs`), plus `model_agribot` and `model_jaerock` variants and a
ResNet inference path (`run_neural_rn.py`). Config `config/neural_net/rover_template.yaml`:
`num_outputs: 1` (steering; optionally throttle), input image `160×160×3`, selectable
`network_type`.

**Pipeline (reused):** `neural_net/train.py` / `drive_train.py` train from `e2e_data`;
`dev_ws/src/run_neural/run_neural/run_neural.py` runs inference at drive time. In MRider the
inference output drives the **same `ros2_control` stack** as Nav2 and teleop, so the learned
policy uses the exact single pinned datapath ([`dbw.md`](dbw.md)) — and can be exercised in
simulation first, because the twin and the vehicle differ only in the `hardware_interface`
plugin.

```mermaid
flowchart LR
    subgraph COLLECT["Data collection"]
        IMG["/camera/image_raw"] --> REC["data_collection_main.py"]
        FB["/mitt/dbw/status (absolute steer label)"] --> REC
        ODO["EKF odometry"] --> REC
        REC --> DS["e2e_data (image + steer/throttle)"]
    end
    DS --> TRAIN["neural_net/train.py<br/>PilotNet (model_ce491)"]
    TRAIN --> WTS["trained weights"]
    WTS --> INF["run_neural.py (inference)"]
    INF --> RC2["ros2_control<br/>ackermann_steering_controller"]
    RC2 --> HW["mitt_hardware -> /mitt/dbw/command"]
```

---

## 6. Toolchain, environment, and version pinning

### 6.1 Verified on the lab machine

| Component | Status |
|---|---|
| Ubuntu 22.04.5, ROS 2 Humble | installed |
| `slam_toolbox`, `nav2_bringup`, `ros_gz`, `controller_manager` | installed |
| `ackermann_steering_controller`, `gz_ros2_control`, `robot_localization`, `rplidar_ros`, `joint_state_broadcaster` | available from apt |
| `micro_ros_agent` | **not in apt** — build from source via `micro_ros_setup` |
| Gazebo | **Harmonic (gz-sim 8.14.0) installed**; Humble's apt `ros_gz` (0.244.x) and `gz_ros2_control` (0.7.x) target **Fortress** |

### 6.2 Gazebo pairing — RESOLVED 2026-08-08

> [!TIP]
> **Closed. Humble + Harmonic works, and the gate was narrower than written.**
>
> This section previously treated the whole Gazebo stack as at risk, and advised against a
> source build. Both halves turned out to be wrong, in opposite directions.
>
> **`ros_gz` was never the problem.** The lab machine has
> **`ros-humble-ros-gzharmonic` 0.244.12** — OSRF publishes a Harmonic-paired variant under
> that name, distinct from the Fortress-targeted `ros-humble-ros-gz-*`. Bridge, sim and
> interfaces all work against Harmonic out of the box.
>
> **`gz_ros2_control` was the whole gate.** There is *no* Harmonic build of it for Humble in
> apt — only 0.7.20, which targets Fortress. Since [ADR-SW4](#7-software-adr-summary) makes
> the shared controller stack the entire justification for the twin, that package had to be
> built from source:
>
> ```bash
> cd ros2_ws/src && git clone -b humble https://github.com/ros-controls/gz_ros2_control.git
> cd .. && GZ_VERSION=harmonic colcon build --packages-select gz_ros2_control
> ```
>
> It builds cleanly — all `libgz-sim8-dev` headers were already present — and the resulting
> plugin links against **`libgz-sim8`**, confirming Harmonic. Verified by running the twin:
> both controllers activate and `slam_toolbox` maps the depot world.
>
> Set `COLCON_IGNORE` in `gz_ros2_control_demos`, `gz_ros2_control_tests`,
> `ign_ros2_control` and `ign_ros2_control_demos` — the demos need `control_toolbox`
> (absent, and unnecessary), and the `ign_*` packages are the Fortress variants.
>
> **The advice not to source-build was wrong for this package specifically.** It was written
> to protect the schedule, and would instead have cost the twin its main property.
> A one-package source build is not the same risk as forking `ros_gz`.

### 6.2.1 RMW: use FastRTPS, not CycloneDDS — open issue

`~/.bashrc` sets `RMW_IMPLEMENTATION=rmw_cyclonedds_cpp`. CycloneDDS is installed and works
for ordinary topics and services, but **the twin does not come up under it.**

`controller_manager` runs inside the Gazebo process (the `gz_ros2_control` plugin), and the
spawner's calls to `/controller_manager/list_controllers` never receive a *response*:

```
Failed getting a result from calling /controller_manager/list_controllers in 10.0.
(Attempt 1 of 3.)
```

The service is discovered and the model spawns; only the reply fails to arrive. Under
FastRTPS everything works — both controllers activate, odometry runs at ~100 Hz, and
`slam_toolbox` maps the world.

**Workaround:** `source ros2_ws/setup_env.sh` in every terminal. It must be consistent across
the whole session — setting the RMW only for the launch would leave your `ros2 topic list` on
CycloneDDS and unable to see any of the sim's topics, which looks like a dead simulator.

**Unresolved, and worth someone's time:** `ip link show lo` reports `LOOPBACK` **without**
`MULTICAST`, and CycloneDDS discovers via multicast by default. A unicast/loopback
`CYCLONEDDS_URI` config is the obvious next thing to try; it was drafted but not conclusively
tested before this was parked. Enabling multicast on `lo` is the other candidate. Until then
FastRTPS is the supported configuration for the twin, and that should be stated in the build
docs rather than left for the next person to rediscover.

### 6.3 Version pinning

Pin and record: the `micro_ros_arduino` release, the PlatformIO Teensy platform version,
Teensyduino version, ROS 2 package versions for the controllers, and the Gazebo pairing chosen
in §6.2. Do not float on `main`.

This obligation is **heavier than it was under PX4**, and deliberately so. As recorded in
[adr §4.6](adr-dbw-architecture-review.md#46-decision-adopted-2026-08-07), the platform's
replication claim no longer rests on an upstream autopilot's provenance — it rests on MRider's
own pinned toolchain and its measured bring-up numbers (§8).

### 6.4 Fallbacks

- **No Humble `micro_ros_arduino` release** → framed **binary** protocol with CRC and sequence
  numbers over the same USB serial link. Never unframed ASCII. Keeps every architectural gain
  of D3 except typed-message convenience.
- **Steering loop cannot meet accuracy at bring-up Stage 1** → adopt the pre-registered E4
  motion-controller fallback rather than tuning without bound
  ([`dbw.md §3`](dbw.md#3-adr-e-steering-control-loop-location-the-key-dbw-decision)).
- **Actuation frame rate caps below what the loop needs** → accept it and restate the loop
  figure as a sampling rate, per option 2 of the
  [§4 warning](dbw.md#4-adr-motor-driver-control-mode-independent-rc-teensy-as-both-masters).
  Packetized serial is *not* an available escape — it cannot coexist with the RC signal MUX.

---

## 7. Software ADR summary

| ID | Decision | Rationale |
|----|----------|-----------|
| ADR-SW1 | One transport, one clock: typed `DbwCommand`/`DbwStatus` over micro-ROS; retire MAVLink, ASCII framing, and the I²C register map | The split command/feedback arrangement shared neither clock nor transport, which is what made faults unlocalizable. |
| ADR-SW2 | **CLOSED 2026-08-09.** Nav2: Regulated Pure Pursuit + SmacPlannerHybrid (Reeds-Shepp, reverse enabled). DWB and NavFn both dropped without a trial run. | The ±22.5° limit gives R_min = 1.52 m. DWB's velocity space is mostly unreachable at that radius, and NavFn returns paths the car cannot drive. Both were rejected on geometry, not on measurement. See §4.4–4.5. |
| ADR-SW3 | `mitt_hardware` is **NEW**, not reused | B-MROVER's `carlikebot_system.cpp` is an unmodified demo stub with no hardware I/O (F3). Only the interface *shape* was reusable. |
| ADR-SW5 | **One ROS domain per vehicle: 10 + vehicle number** (§3.4, 2026-11-16). The twin stays on 0 behind `ROS_LOCALHOST_ONLY` | Three vehicles share a room; isolation must not rest on one environment variable nobody ever unsets. |
| ADR-SW4 | Same `ros2_control` stack in sim and on hardware; only the plugin swaps (`gz_ros2_control` ↔ `mitt_hardware`) | Makes the twin a real development vehicle and gives sim-to-real parity by construction rather than by discipline. |
| — | Reuse EKF/SLAM/Nav2/NN configs, re-parameterize for real chassis | These carry most of MRider's autonomy and are transport-agnostic, so D3 does not touch them. |
| — | Pin the full toolchain (§6.3); three named fallbacks (§6.4) | Reproducibility now rests on MRider's own pinning, not upstream provenance. |

**Config corrections MRider must make (found during verification):**

1. SLAM `base_frame: base_footprint` vs EKF `base_link` — reconcile to one convention (§4.2).
2. `navsat_transform` magnetic declination set for Lisbon — set local (Ann Arbor) value (§4.1).
3. Nav2 DWB controller — re-evaluate for Ackermann kinematics (§4.3).
4. Treat **all** B-MROVER URDF dimensions as placeholders until measured (§3.2 caveat), and
   **do not inherit 52 PPR** — the source project conflicts with itself (F7).

---

## 8. Semester-1 scope and software acceptance gates

Semester 1 (~14 weeks) commits to a **trustworthy DBW, a working twin, and an indoor SLAM
map**. Nav2 autonomous goal-seeking is the stretch. **Deferred to phase 2:** outdoor GNSS
waypoint following and behavior cloning.

> [!NOTE]
> **Scope amended 2026-08-20 — the team is 24, not 1–3, and the course kit is not deferred**
>
> This section was written for 1–3 students. Semester 1 is now **Fall 2026's
> [자율주행미들웨어응용](../course/index.md)**: 24 graduate students in four tracks —
> Electrical, Chassis, Simulation, Software — merging into one vehicle by Week 14.
>
> Two consequences for what is written below:
>
> - **The `docs/learn/` course kit is no longer phase 2.** It is assigned reading, week by week.
> - **The Track A/B split still holds, but is now staffed in parallel rather than sequenced.**
>   Track A work is owned by the Simulation and Software teams, Track B by Electrical and
>   Chassis. The acceptance gates below are unchanged and are what the teams are graded against.

The scoping rationale is that the previous generations did not fall short on planning or
perception — so the semester's prize is a vehicle whose feedback can be *believed*, evidenced
by numbers. Autonomy on trustworthy feedback is comparatively fast; autonomy on untrustworthy
feedback is what burned the earlier attempts.

**Two tracks run in parallel from week 1**, because a simulator structurally cannot test
backlash, encoder noise, USB latency, or motor stall — the layers that actually failed:

| Weeks | Track A — Twin (no hardware needed) | Track B — Hardware |
|---|---|---|
| 1–4 | Settle the Gazebo pairing (§6.2); build `micro_ros_agent` from source; scaffold `ros2_ws`; port `mitt_description` Ackermann URDF with parameterized dimensions; `gz_ros2_control` + `ackermann_steering_controller`; joystick teleop in sim | **Bench gate: measure steering-shaft travel before ordering** ([dbw.md §6](dbw.md#6-adr-angle-sensor-technology-magnetic-encoder-vs-potentiometer)); order parts; steering spike — angle sensor + PID on the bench, no ROS ([safety.md Stage 0–1](safety.md#6-bring-up-protocol-staged-wheels-off-first)) |
| 5–8 | `mitt_hardware` plugin; odometry node; EKF bring-up | micro-ROS on the Teensy; throttle shaping; **both override layers demonstrated** (Stage 2); relay MUX + E-stop (Stage 3); teleop on the real vehicle (Stage 5) |
| 9–11 | Feed measured values back into the twin so sim and real agree within 10% | `mitt_bench` validation — the numbers below |
| 12–14 | Nav2 params for the real chassis | LiDAR + camera, TF/extrinsics, `slam_toolbox` hallway map |

### Software acceptance gates

- [ ] `colcon build && colcon test` clean; twin teleop launch runs headless in a scripted check
- [ ] `ros2 topic hz /mitt/dbw/status` sustains **≥ 50 Hz**; **zero USB session dropouts over ≥ 30 min** (safety.md row 2)
- [ ] Joystick → wheel motion latency **≤ 100 ms at p95**
- [ ] Identical teleop launch runs in sim and on hardware, differing **only** in the `hardware_interface` plugin (ADR-SW4)
- [ ] Twin's steering range, rate limit, wheelbase, and command latency match measured hardware within **10%**
- [ ] Odometry: translational drift **≤ 2%** of distance over 20 m straight; heading error **≤ 5°** after a closed 20 m figure-8
- [ ] `slam_toolbox` closes a **≥ 30 m** hallway loop; repeated observations of the same wall agree within **≤ 10 cm**; map loads in Nav2 without manual editing
- [ ] All numbers recorded in `docs/build/` — this report *is* the replication claim (§6.3)

Hardware and safety gates are in [`dbw.md §12`](dbw.md#12-numeric-interface-contract) and
[`safety.md`](safety.md).

---

*Cross-references:* [`architecture.md`](architecture.md) · [`dbw.md`](dbw.md) ·
[`safety.md`](safety.md) · [`sensors.md`](sensors.md) · [`calibration.md`](calibration.md) ·
[`vehicle.md`](vehicle.md) · [`bom.md`](bom.md)
