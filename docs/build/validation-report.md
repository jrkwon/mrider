# Validation report — vehicle 2 (Team 2)

The gate entries of vehicle 2, in one place. Each **Yours** column in steps 2–8 of this guide that
vehicle 2 filled points back here. The longer write-ups are in the team's validation pages under
`docs/03_validation/`, linked from each row. The final report is
[`docs/course/reports/vehicle2.md`](../course/reports/vehicle2.md).

- **Vehicle:** 2 (`MITT_VEHICLE=2`, `ROS_DOMAIN_ID` 12, `vehicle:=2`)
- **Firmware on the vehicle:** `96db352` (`firmware/steer-drive`, 2026-12-20), the same tree as
  `firmware/mitt_dbw` on the team `main`
- **Recorded:** 2026-11-23 to 2026-12-21
- **Convention:** a row that was not measured says *Not measured* and why. No blank means "passed".

## 1. Acceptance gates

From [software.md §8](../design/software.md#8-semester-1-scope-and-software-acceptance-gates) and
[Week 14](../course/weeks/w14.md#the-acceptance-gates).

| Gate | Target | Vehicle 2 (number and spread) | Trials | Procedure and conditions | Raw data | Verdict |
|---|---|---|---|---|---|---|
| `colcon build && colcon test`; twin teleop launch in a scripted check | clean; non-linter tests; headless | Build passes. 244 tests, 66 failures = 59 linter (57 in four upstream files, 2 in the team's `mitt_control/scripts/zero_sign_filter.py`) + 7 per-package aggregates. **Non-linter tests 109/109** (`mitt_bench` 60, `mitt_hardware` gtest 49). Twin teleop stack up headless in 21 s, `launch_inventory check` passes | 1 (CI on every PR) | 2026-12-21, commit `cfa6ada` (= `main` `67e39d9` + two pending PRs), Humble, `gz_ros2_control`·`rplidar_ros` sources excluded. `twin_launch_check --vehicle 2` | `ros2_ws/build/*/test_results/`; `docs/03_validation/07_acceptance_gates/data/2026-12-21_twin_main/result.txt` | **Not clean** (linters); non-linter and headless pass |
| `/mitt/dbw/status` rate | ≥ 50 Hz | **208.3 Hz** mean over 30.3 min; 1 s windows median 211, p5 202, min 55 Hz. Autonomous bags: median 211 Hz | 1 × 30.3 min (+ 2 autonomous bags) | Vehicle on the floor, stack only (`mitt_hardware`, controllers, LiDAR, F710), laptop load 0.2–1.3, status bag, 2026-12-20 23:48 – 12-21 00:19 | [gates C-5](../03_validation/07_acceptance_gates/01_vehicle2_gates.md), `data/2026-12-20_vehicle2/gate3_usb30_run2.txt` | **Pass** |
| USB session dropouts | 0 over ≥ 30 min | **0 losses > 0.25 s** in 30.3 min; longest loss 29 ms; 208.30 Hz received of 208.33 Hz sent. *Corrected 2026-12-21:* the 28 gaps first reported here (0.41–0.82 s, about every 33 s) were forward steps of the laptop (WSL) clock that stamps the bag. The firmware stamp moves one tick (0.005 s) across every one of them | 1 × 30.3 min (+ one 27.0 min run that ended when `usbipd` detached all three devices; longest loss 283 ms) | Same run. A loss needs both the receive time and the firmware stamp to jump (`status_loss.py`); the first count used the receive time only | same, `status_loss_gate3_run2.txt`, `_run1.txt`; first output `gate3_usb30_run1.txt`, `_run2.txt` | **Pass** (corrected; the final report as submitted, [§4.7](../course/reports/vehicle2.md#47-usb-33-0608-s-estop), still has the first reading, *not met*. [Analysis](../01_development/06_ros_stack/02_link_and_clock_troubleshooting.md)) |
| F710 gamepad → wheel motion | ≤ 100 ms p95 | Drive: **p95 198 ms**, median 132, min 56, max 213 ms. Laptop share (stick → `/mitt/dbw/command`): p95 9 ms. Steering (reference): median 85, p95 232 ms | 16 pushes from rest (drive), 18 (steer) | Wheels off, AUTONOMOUS, LB held, 2026-12-20 23:12–23:14. Latency = stick leaves centre → 2 encoder ticks or > 0.05 m/s | [gates C-3](../03_validation/07_acceptance_gates/01_vehicle2_gates.md), `gate4_joy_rest_to_push.txt` | **Not met** — firmware drive ramp `kDriveAccelMax` 0.5 m/s² |
| Same launch, sim and hardware | differs only in the plugin | **15 differences, all in the four allowed rows**, 0 unexpected. `check` passes on both sides | 1 + 1 | Vehicle: stack only, 2026-12-21 00:24, `launch_inventory record`. Twin: `twin_launch_check`, `5311c41`. Compare: `launch_inventory compare`, `9070c7f` | [gates C-4](../03_validation/07_acceptance_gates/01_vehicle2_gates.md), `data/2026-12-21_twin_main/`, `data/2026-12-20_vehicle2/gate5_real_inventory.yaml` | **Pass** |
| Twin against vehicle | steering range, rate limit, wheelbase, command latency within 10% | Wheelbase 0%. Turning radius −3.5% / −0.4%. Steering range: outer 0%, **inner −24%** (the twin takes one symmetric limit). Rate limit 1.0 vs 1.0 rad/s (0%); tracked rate 0.76 rad/s. **Latency:** start of motion 228 ms (MANUAL, 134–254, n 6); autonomous command → angle median 295 ms, p95 1.0 s (n 57) vs twin 20 ms | twin: 2 circles, 12 steps; vehicle: 6 + 57 segments | Twin `sim_vs_real` `535cbfa` 2026-11-29; vehicle bags 2026-12-20 (MANUAL: firmware not recorded; autonomous: `96db352`) | [01_sim_vs_real.md](../03_validation/04_simulation/01_sim_vs_real.md), [08_bag_vs_twin.md](../03_validation/04_simulation/08_bag_vs_twin.md) | **Not met** (inner lock, latency) |
| Odometry, 20 m straight | drift ≤ 2% | End-position error **4.17 / 1.30 / 3.96%** (mean 3.14, max 4.17). Along-track 0.8–1.2% long every time; the misses are sideways | 3 | Basement corridor, RC driving, EKF with IMU gyro yaw, 20 m tape, 2026-12-21 00:03–00:14, firmware `96db352` | [gates C-2](../03_validation/07_acceptance_gates/01_vehicle2_gates.md), `gate7_straight_{1,2,3}.txt` | **Not met** (1 of 3) |
| Odometry, closed 20 m figure-8 | heading ≤ 5° | **Not measured on the vehicle** — no time, and a 20 m figure-8 does not fit vehicle 2's 2.15 m turning radius. Twin: end 0.004°, worst on the way 7.1° | twin 1 | `odometry_rehearsal` `20357e7` | [05_odometry_rehearsal.md](../03_validation/04_simulation/05_odometry_rehearsal.md) | Not measured |
| SLAM loop and walls | closes ≥ 30 m; same wall ≤ 10 cm | **No closed loop on the vehicle.** Basement map (no loop) built in one pass. Lobby: 3 attempts failed (19 m / 24.6°, 18.5 m / −76° with doubled walls, IMU re-initialised). Same-wall agreement not measured. Twin loop: 100% (mast LiDAR), 91.8% (as built), 61.1% (car settings) of walls within 10 cm | vehicle 1 + 3; twin 3 | slam_toolbox, `max_laser_range` 12 m (16 m in lobby attempt 2), `min_laser_range` 0.6 m, 2026-12-20 | [mitt_hardware validation](../03_validation/06_ros_stack/01_mitt_hardware.md), [04_slam_rehearsal.md](../03_validation/04_simulation/04_slam_rehearsal.md) | **Not met** |
| Map loads in Nav2 unedited | loads unedited | **Pass.** `maps/demo_20261220` loaded as saved; AMCL + Nav2 reached a 9 m goal (2026-12-20 17:43–18:00) and 2 of 3 goals in two autonomous runs (the third ended in a link-loss ESTOP) | 1 + 2 | `mitt_real.sh demo`, speed cap 0.25 m/s, firmware `96db352` | [08_bag_vs_twin.md](../03_validation/04_simulation/08_bag_vs_twin.md) | **Pass** |
| All numbers recorded in `docs/build/` | — | This page, and the Yours columns of steps 2–8 | — | — | — | Recorded |

## 2. Bring-up stages ([safety.md §6](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first))

**No stage was passed in order.** The integrated firmware arrived on 2026-12-17–20 and the
vehicle went to floor driving and Nav2 on 2026-12-20 with the rows below still open.

### Stage 0 — [04 §4.3](04-firmware.md#43-stage-0-teensy-alone-no-motor-wired)

| Check | Vehicle 2 |
|---|---|
| Angle sensor monotonic, no wrap | **Yes, on the potentiometer** that replaced the AS5600: raw 0..4093 in even steps (`pot_check` `9f42e42`, 2026-12-19); 79 s sweep with `FAULT_ENCODER` 0 and at most 0.66° per tick (2026-12-20) |
| counts → radians against a digital angle gauge | **Not done.** End angles 15.52° / −20.46° come from lines drawn along the wheel and trigonometry (2026-11-28) |
| Unplugged sensor rejected | **Not tested on the potentiometer.** With the AS5600 not reading, the zero service refused and the vehicle would not arm (2026-12-19) |
| `/mitt/dbw/status` ≥ 50 Hz, 0 dropouts over 30 min | Yes: 208.3 Hz, no loss > 0.25 s in 30.3 min (§1). Measured on the night of 2026-12-20, after the first floor drives |
| Encoder sign forward | Yes: +108 ticks over 1.92 m pushed forward (`eafda41`) |

### Stage 1 — the six steering measurements ([04 §4.4](04-firmware.md#44-stage-1-steering-motor-on-the-bench-current-limited))

On the vehicle with the wheels off, not on a bench motor. Loop: deadband 0.5° (re-enters at 0.75°),
`u = sign(e)·0.12 + 4.0·e − 0.15·rate`, effort ≤ 0.30, 208 Hz (`6f167bb`).

| Measurement | Target | Vehicle 2 |
|---|---|---|
| Steady-state error | ≤ 1.0° | **≤ 0.64°** wheels off (±1/±2/±5° steps); on the floor ≤ 0.5° (±2/±5°) |
| RMS error over a sweep | ≤ 1.5° | Not measured |
| Step response, 10° | 90% ≤ 400 ms, overshoot ≤ 15% | Not measured at 10°. At ±1/2/5°: every step starts within 0.2 s, overshoot ≤ 0.74° wheels off, ≤ 1.0° on the floor |
| Backlash / hysteresis | record | Not measured |
| Drift over 30 min | ≤ 0.5° | Not measured with the loop holding. A 21 min sensor record (255,808 messages) has no step above 1° |
| Disturbance rejection | returns to setpoint | Not recorded |
| R/C signal-loss timeout (Teensy halted) | motor stops | **Not tested** |
| Limit clamp, stall, staleness, freewheel | demonstrated | Setpoint clamp 1.5° inside each lock and `AT_LIMIT` seen while driving (about 14% of autonomous time). Stall, staleness and freewheel not demonstrated as tests |
| E4 decision | taken | **Not needed:** the Teensy loop holds ≤ 1° |

### Stage 2 — [04 §4.5](04-firmware.md#45-stage-2-both-channels-and-both-override-layers)

| Check | Vehicle 2 |
|---|---|
| Both channels from one controller | Yes: steering position loop and drive speed loop on the Teensy (`4b0b719`), driven on the floor 2026-12-20 |
| Layer A (RC serial) | RC driving in `MANUAL_RC` on the floor, 2026-12-20; `DbwStatus.mode` shows it. The ≤ 200 ms switch from AUTONOMOUS was not timed |
| **Layer B with the Teensy halted** | **Not done.** A Layer B sweep on 2026-12-19 ran with the Teensy alive. Going back from B to A, the car rolled backwards 4 times (cause not found) |

### Stage 3 — failsafe matrix and override layers

See the Observed column of [06 §6.2](06-bench-test.md#62-failsafe-matrix-verification). In short:
rows 3 (RC loss, bench) and 5 (E-stop, bench) recorded; row 2 seen once as an incident; the
others, the laptop-off E-stop, row 5a and "default STOCK on power-up" not tested. The stock ECU
was destroyed on 2026-12-13, so STOCK leads nowhere ([report §4.3](../course/reports/vehicle2.md#43-ecu)).

### Stage 4 and 5

Logic rail under stall, stall currents: not measured. **E-stop under motion and the coast-down
distance: not done** ([07 §7.5](07-manual-drive.md#75-phase-2-e-stop-under-motion)).

## 3. Calibration ([06 Part B](06-bench-test.md#part-b-calibration))

| Artifact | Value | Source |
|---|---|---|
| Steering `c0`, `c_L`, `c_R`, `k` | 3503, 3709, 3223, **0.07403 °/count** (end angles 15.52° / −20.46° from 2026-11-28) | `config/calibration/steering.yaml`, `fb7cc82`; zero in Teensy EEPROM |
| `meters_per_tick` | in use **0.0178611** (0.643 m / 36, placeholder); measured **0.017884** (8.00 m × 3: 448 / 447 / 447 ticks, spread 0.22%) | `config/calibration/odom.yaml`; gates C-1 |
| LiDAR extrinsic | x 0.57, y 0, z 0.415 m, yaw 180° | `vehicle2.yaml`, `config/calibration/extrinsics.yaml` |
| IMU | `/imu/data` 119.8–127.1 Hz; extrinsic is the URDF estimate (not measured); axis signs not tested | `docs/03_validation/01_firmware/05_imu.md` |
| Camera | intrinsics and extrinsics not calibrated | — |

## 4. Where the raw data is

- Gate bags (`gate3_usb30_*`, `gate4_joy_*`, `gate7_rollout_*`, `gate7_straight_*`): the demo laptop, `~/gate_bags/`.
  Analysis outputs are committed under `docs/03_validation/07_acceptance_gates/data/`.
- Autonomous bags `mitt_v2_auto_20261220_203656` and `_205212` (about 77 MB each): the demo laptop and the S-track PC.
- Twin runs: `docs/03_validation/04_simulation/data/`, each with a `summary.yaml` that records its commit.
