# 6. Bench Test (Wheels-Off) & Calibration

**Goal:** validate the full command/feedback chain safely, then calibrate.

With the vehicle on a stand, exercise steering and throttle end-to-end and confirm every
failsafe in the matrix. Then calibrate: steering zero/center and counts→degrees,
encoder ticks→distance, camera intrinsics, and camera/LiDAR→base_link extrinsics.

- **Prerequisites:** Section 5 complete.
- **Specification:** [design/safety.md](../design/safety.md), [design/calibration.md](../design/calibration.md)
- **Expected outcome:** all failsafes pass wheels-off; calibration constants recorded.

> [!WARNING]
> **Draft — not yet validated on hardware**
>
> The procedures below come from
> [safety.md §6](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first) and
> [calibration.md](../design/calibration.md). **Every result cell is empty because no
> vehicle has been tested.** The record sheets are the deliverable of this step — fill them
> in and commit them.

> [!CAUTION]
> **This is the last step before the vehicle touches the ground**
>
> Everything the vehicle will do wrong at walking speed in step 7, it will do wrong here
> first — on a stand, where it is harmless. Do not shorten this step. **Failsafes first,
> calibration second**: there is no point calibrating a vehicle that cannot be stopped.

This step covers **Stages 3–4** of the bring-up protocol.

---

## Part A — Failsafe verification

## 6.1 Setup

- Vehicle on stands, **wheels off the ground**, verified by lifting each corner.
- Traction pack connected, E-stop within arm's reach of the operator.
- A second person present whose only job is the E-stop.
- Bench supply current limits still in place if you can keep them.

## 6.2 Failsafe matrix verification

Test **every row** of [safety.md §2](../design/safety.md#2-failsafe-matrix). Each row is a
specific way this vehicle can fail; each has a defined behavior; each is testable here.

| # | Loss scenario | How to induce | Expected immediate behavior | Expected steering behavior | Observed | Pass |
|---|---|---|---|---|---|---|
| 1 | **Command loss** | Kill the publisher (staleness > 500 ms) | Teensy → `ESTOP`: throttle → 0 | **Centered**, then motor de-energized | *Not tested (vehicle 2)* | ☐ |
| 2 | **USB link loss** | Unplug `/dev/mitt_dbw` | Teensy → `ESTOP` autonomously; laptop halts Nav2 | Centered, then de-energized | Seen once as an incident, not a test: a 5.56 s link gap in an autonomous run → `ESTOP`, the car stopped (2026-12-20 20:56). Nav2 halt not recorded | ☐ |
| 3 | **RC loss** | Power off the transmitter | Teensy → `ESTOP`: throttle → 0 | Centered, then de-energized | Bench: transmitter off → no frames, RC loss detected in 100 ms (2026-11-23). Not repeated on the integrated firmware | ☐ |
| 4 | **Battery sag / brownout** | Force a stall while watching the logic rail; or bench-drop the logic rail | Logic rail below threshold → MUX coil drops → **revert to STOCK**. *The driver's own low-voltage cutoff was listed here as a second layer. It is not one: the MDDS30's `SW7:SW8` monitor — set to `10`, SLA, for this [`Aroma 6-FM-4.5` pack](../design/vehicle.md#311-the-traction-pack-from-its-own-label) — **blinks the error LED and maintains motor power**. The manual: *"the power to the motor will be maintained and will not be cut out."* It warns; it does not cut.* | steering motor de-energizes with the coil → **freewheel** | *Not tested (vehicle 2)* | ☐ |
| 5 | **E-stop pressed** | Press it — **also repeat with the laptop powered off** | Traction power cut; MUX coil dropped → STOCK | steering motor loses power → **freewheel** | Bench: gate LOW → STOCK in the same ms as the first sense LOW; arm refused while pressed (2026-11-28). Press/release and re-arm twice, faults 0 (2026-12-20). **Laptop-off repeat not done.** STOCK has no stock ECU behind it | ☐ |
| 5a | **E-stop released mid-turn** *(added 2026-11-10)* | Command the steering well off center, press the E-stop **while it is turned**, wait 5 s, release | **Nothing moves on release.** Scope or logic-probe `RC1` and `RC2` while the button is down: **both 1.5 ms**. After re-arming, with the wheels held still at their setpoint and zero speed commanded, neither motor LED on the driver is lit — no creep, no error LED | does not jump on release; tracks normally after re-arm | *Not tested (vehicle 2)* | ☐ |
| 6 | **Driver signal loss** | Halt the Teensy (hold reset) while a motor is commanded | **R/C signal-loss timeout** stops both motors — on the MDDS30 that is `SW6=0`, after **100 ms** | steering motor stops | *Not tested (vehicle 2)* (Teensy never halted with a motor commanded) | ☐ |
| 7 | **Steering at limit / jam** | Command beyond the mechanical stop | Teensy clamps effort **toward center only**, sets stall bit | holds at limit, no further drive into the stop | Setpoint clamped 1.5° inside each lock; `AT_LIMIT` set about 14% of autonomous time. Commanding past the stop not run as a test | ☐ |
| 8 | **Teensy firmware hang** | **Not the reset button — that is row 6.** Flash the build with the deliberate-hang command ([§4.4](04-firmware.md#44-stage-1-steering-motor-on-the-bench-current-limited)), command a motor, trigger the hang | **Motor keeps running until the watchdog fires**, then stops (row 6) while the Teensy reboots to neutral. Record the time from hang to stop | freewheel or held per §6.3 | *Not tested (vehicle 2)* | ☐ |
| 9 | **Angle sensor fault** | **Do this row after the zero in §6.5**: without a zero the fault bit is always set. Steering motor leads disconnected, `kSteerSensorUsed = true`, armed to `MANUAL_RC`. Before each pull the bit must be clear and the angle must follow the wheel. Full steps: [04-firmware §4.3](04-firmware.md#43-stage-0-teensy-alone-no-motor-wired). Pull the potentiometer's 3.3 V, GND and **wiper** wires, one at a time, at three or more wheel positions. The wiper is the one in doubt: pin 18 then floats ([safety.md §2](../design/safety.md#2-failsafe-matrix)) | `MANUAL_RC` → `ESTOP`; encoder-fault bit sets **and stays set** while the wire is off | de-energized — **must not** drive to a garbage target | AS5600 not reading → zero refused, would not arm (2026-12-19). Unplugging the potentiometer not tested | ☐ |

> [!CAUTION]
> **Row 2 changed direction — verify it deliberately**
>
> Under the superseded design, unplugging USB left steering still tracking, because the
> setpoint arrived separately via PX4 servo PWM. **It no longer does.** The same link now
> carries the setpoint, so a dropout removes it and the vehicle goes to `ESTOP` — centered
> and de-energized.
>
> This is an accepted, analyzed regression
> ([failsafe row 2](../design/safety.md#2-failsafe-matrix)): a stale setpoint with a live
> actuator is more dangerous than a stop. But an operator who learned the old behavior will
> misread it. Show them on the bench.

> [!CAUTION]
> **Rows 6 and 8 are the ones that justify the whole architecture**
>
> A single MCU holds the loop, throttle, override, and arming. The claim that this is
> acceptable rests on layers *independent* of that MCU. **Test them by actually halting the
> Teensy**, not by reasoning about it. If row 6 fails — the driver latches its last
> command instead of timing out — stop and diagnose before going further. The timeout is
> **`SW6 = 0`**: with `SW6 = 1` the driver is designed to latch its last command, so a failure
> here means check that switch first, then the wiring.
>
> **Row 8 is not row 6 done twice.** Holding reset stops the pulses, which is row 6. A hang does
> **not** stop them — the timers keep emitting the last width — and only the watchdog turns a
> hang into row 6 ([safety.md §2](../design/safety.md#2-failsafe-matrix)). *This table induced
> both the same way until 2026-11-10, so the watchdog was never exercised.*
>
> **Row 5a is the one that looks like nothing.** A pass is a vehicle that does not move. Run it
> a second time with the signal MUX on SLAVE and the steering stick held over, to see what the
> failure looks like — wheels off — and why the sticks are centered before the latch is released.
> **That run leaves the driver mis-calibrated on purpose: press the E-stop, center the sticks and
> release it again before going on to row 6.** *5a is not a row of safety.md §2; it tests the
> recovery column of row 5.*

### 6.2.1 Override layer verification

Both layers, tested separately. Layer B is the **condition D3 was adopted on**
([safety.md §1.2](../design/safety.md#12-live-override-inside-dbw-mode-two-layers)).

| Layer | Test | Expected | Observed | Pass |
|---|---|---|---|---|
| **A — RC serial** | Take the sticks in `AUTONOMOUS` | Mode → `MANUAL_RC` within **≤ 200 ms**; sticks command an **angle**, loop still closed | RC driving in `MANUAL_RC` on the floor (2026-12-20); switch time from `AUTONOMOUS` not measured | ☐ |
| **B — hardware MUX** | **Hold the Teensy in reset**, flip the MUX channel | Transmitter drives the MDDS30 **directly**; steering responds with the Teensy dead | **Not done with the Teensy halted.** 2026-12-19 sweep with the Teensy alive; back to A the car rolled backwards 4 times | ☐ |
| B — feel | Compare A and B by hand | B commands raw **effort**, open-loop — a different feel. Record it | *Not recorded* | ☐ |

**Record:** Layer B behavior in the validation report, including the effort-vs-angle
difference. An operator should never meet that difference for the first time during an
incident.

## 6.3 Freewheel-on-power-loss test

The pinned test from [safety.md §4.4](../design/safety.md#44-test-procedure-freewheel-on-power-loss),
steps 1–2 (step 3 happens in [step 7](07-manual-drive.md) on the ground):

1. Wheels off the ground. Command a mid-range steering angle; confirm the Teensy holds it.
2. Press E-stop. Confirm all four:
    - [ ] traction dead
    - [ ] MUX shows STOCK
    - [ ] steering motor de-energized
    - [ ] column **turns freely by hand** with light force

**Record:** hand-steer force at the rim after E-stop = ________ N — *no reference: this is the first measurement of it. It becomes the one every later freewheel check compares against.*
(spring-scale check; expect a few N).

> [!NOTE]
> **Wiper-motor builds behave differently — and that is a re-analysis, not a variation**
>
> If you took the [wiper-motor fallback](../design/dbw.md#24-wiper-motor-fallback), the
> worm gear is largely non-back-drivable and the column will **hold** rather than freewheel.
> That invalidates the analysis in
> [safety.md §4.3](../design/safety.md#43-why-traction-cut-freewheel-steering-is-acceptable).
> Write down the actual behavior and re-derive whether it is acceptable **before** step 7.

## 6.4 Stage 3 and 4 checks

**Stage 3 — MUX + E-stop, wheels off:**

- [ ] Every failsafe-matrix row (§6.2) passes
- [ ] Freewheel test (§6.3) passes
- [ ] Default = STOCK confirmed on **every** power-up and **every** fault
- [ ] E-stop verified **with the laptop powered off** — 10/10 trials, cut within ≤ 200 ms
- [ ] Both override layers (§6.2.1) pass, Layer B with the Teensy halted

**Stage 4 — full integration on the chassis, wheels on stands:**

- [ ] Failsafe matrix repeated on the fully assembled vehicle
- [x] Steering mechanical limits measured — actual travel vs. the ±22.5° design target
- [x] Drive-encoder ticks increment correctly under powered rotation
- [x] Angle sensor monotonic across full travel — **no wrap** (FMEA row 2)
- [ ] **No logic-rail brownout under steering stall** — measure it, do not assume

> **Vehicle 2 (2026-12-21):** limits 15.52° / 20.46° (front right wheel); ticks increase forward under power; potentiometer has no
> wrap. The failsafe matrix, freewheel, STOCK default, laptop-off E-stop and Layer B with the Teensy halted were **not** run
> (§6.2 Observed column), and the logic rail under stall was not measured.

**Record sheet — Stage 4** · [how to read the Reference column](index.md#reference-and-yours)

| Measurement | Units | Reference | Yours | Why that reference |
|---|---|---|---|---|
| Measured full-left road-wheel angle | ° | ≈ 22.5 *(design limit)* | **15.52** front right wheel (outer), lines + trigonometry, 2026-11-28 | [vehicle.md](../design/vehicle.md) steering limit |
| Measured full-right road-wheel angle | ° | ≈ 22.5 *(design limit)* | **20.46** front right wheel (inner); the twin still takes one symmetric 15.52 | Asymmetry here is real and must reach the Ackermann config |
| Logic rail during steering stall | V | — *(not measured on #1)* | *Not measured* | |
| Logic rail sag vs. rest | V | **negligible** *(target)* | *Not measured* | A sag means the two-rail split is not isolating |
| Steering stall current | A | **< 5 A** *(limit)* | *Not measured* | Micro-Fit 3.0 is about 5 A a circuit, and this motor stalls at its end-stops as a matter of course — [02-mechanical §2.2](02-mechanical.md#22-teardown) |
| Drive stall current (paralleled) | A | **< 30 A** *(continuous)* | *Not measured* | MDDS30 rating: 30 A continuous, 80 A peak, derated to 30 A above 100 °C. *Read 32 A until 2026-11-09 — the Sabertooth 2x32, never fitted ([dbw.md §4.1](../design/dbw.md#41-part-substitution-cytron-mdds30-replaces-the-sabertooth-2x32-2026-09-29))* |
| Measured sensor-shaft travel, lock-to-lock | ° | **≤ 340°** *(limit)* | **≈ 36°** (potentiometer on the kingpin, 486 counts) | Must be well inside the potentiometer's own travel (about 303° on vehicle 2, calculated) |
| Drive-encoder PPR (measured, not inherited) | — | **36 counts/rev** *(computed)* | **36** effective: roll-out 0.017884 m/tick × 36 = 0.644 m vs 0.643 m rolled | 18 magnets → 9 electrical cycles → ×4 decoding |

---

## Part B — Calibration

Only begin once every failsafe passes. Each calibration produces a **stored artifact** the
runtime loads, plus a **verification step**. Store everything under `config/calibration/`,
stamped with date, operator, vehicle serial, and the firmware/software git commit
([calibration.md §7](../design/calibration.md#7-calibration-artifact-index)).

## 6.5 Steering: zero and counts→degrees

**Find mechanical center** ([calibration.md §1.1](../design/calibration.md#11-find-mechanical-center-zero)):

1. Wheels off the ground, steering motor **unpowered** (freewheel).
2. By hand, set the **front right wheel** parallel to the car body. *Not a straightedge across both
   front tires: on vehicle 2 that was about 6° wrong.*
3. Read the absolute-sensor raw counts. Record as `c0`.
4. With the E-stop **pressed**, store it via the Teensy's ROS 2 zeroing service. The Teensy persists `c0` in EEPROM, so
   center survives reboot — this boot-stable center is exactly what
   [ADR B](../design/dbw.md#5-adr-b-steering-angle-encoding) bought, and the direct fix for
   B-MROVER's arbitrary boot center (finding F4).
5. Lower the car and roll it a few meters straight. If it drifts to one side, correct the wheel and
   store the zero again.

**Counts→degrees scale** ([calibration.md §1.2](../design/calibration.md#12-countsdegrees-scale-two-point-multi-point)):

1. Full **left** lock — measure the actual road-wheel angle with a digital angle gauge →
   record `(θ_L, c_L)`.
2. Full **right** lock → record `(θ_R, c_R)`.
3. Take 3–5 intermediate points to check linearity (residual < ~0.5°).
4. Fit `θ(counts) = k · (counts − c0)` where `k = (θ_L − θ_R) / (c_L − c_R)`.
5. Store `c0` and `k` in `config/calibration/steering.yaml`.

**Record sheet — steering calibration** — *a worksheet, not a reference table: each row is one
sample, and the acceptance criterion below governs the fit, not any single row.*

| Point | Road-wheel angle θ (°) | Raw counts | Residual (°) |
|---|---|---|---|
| Full left | +15.52 *(2026-11-28 lines, not a gauge)* | 3709 | — |
| Intermediate 1 | *not taken* | — | *not computed* |
| Center | 0 | `c0` = **3503** (wheel parallel to the body) | — |
| Intermediate 2 | *not taken* | — | *not computed* |
| Full right | −20.46 *(same)* | 3223 | — |

`k` = *(compute)* °/count · linearity residual max = *(compute)* ° · artifact:
`config/calibration/steering.yaml`

> **Vehicle 2 (2026-12-20, potentiometer, firmware `1af2909`):** `k` = 35.98° / 486 = **0.07403 °/count**; residual not computed
> (no intermediate points). Sweep after re-zero: straight 0.00°, left +15.60° (expected +15.89°), right −20.09° (expected −20.09°).
> Setpoint ±0.3927 rad cannot reach ±22.5°: the firmware clamps 1.5° inside each lock (+13.75° / −19.23° commanded on the floor).
> `fb7cc82`, [validation report §3](validation-report.md#3-calibration-06-part-b).

**Setpoint normalization check** ([calibration.md §1.3](../design/calibration.md#13-setpoint-normalization-check)):
`DbwCommand.steering_angle = +0.3927` rad must produce a **measured** +22.5° at the wheels;
`−0.3927` → −22.5°; `0` → 0°. Log the commanded-vs-measured curve — it should be
linear through the origin. **Any offset means re-check `c0`.**

**Verification:** command a sweep 0 → +22.5 → −22.5 → 0. Measured road-wheel angle must match
within **±1°** and return to 0° at center. Store the sweep log.

## 6.6 Drive distance: ticks→meters

The roll-out calibration is authoritative because it **bypasses guessing the gear ratio**
([calibration.md §2.1](../design/calibration.md#21-effective-distance-per-tick)):

1. Measure the **loaded** rolling circumference directly — mark the tire, roll one full
   revolution on the floor, measure. More accurate than `πD` because of tire squish.
2. Drive or push the vehicle a **measured straight distance** `L` (e.g. 10.0 m by tape),
   recording the tick delta `Δticks` from the feedback frame.
3. `meters_per_tick = L / Δticks`. **Repeat 3× and average.**
4. Store in `config/calibration/odom.yaml`.

> [!NOTE]
> **Do not assume a 4× quadrature factor**
>
> Use the effective counts the **firmware actually reports**. The mrover firmware divides
> count by PPR before reporting (`code.ino:83,141`), so an assumed decode factor will put
> your odometry off by an integer multiple — a scale error large enough to look like a
> mechanical problem.

**Record sheet — odometry calibration** — *a worksheet: three runs of the same measurement.
Acceptance is on the mean and the verification drive below, not on any one run.*

| Run | Measured distance `L` (m) | `Δticks` | `meters_per_tick` |
|---|---|---|---|
| 1 | 8.00 | 448 | 0.0178571 |
| 2 | 8.00 | 447 | 0.0178971 |
| 3 | 8.00 | 447 | 0.0178971 |
| **Mean** | 8.00 | 447.3 | **0.017884** (spread 0.22%) |

Loaded rolling circumference = *(measure)* m · artifact: `config/calibration/odom.yaml`

> **Vehicle 2:** pushed by hand on a taped 8.00 m (no 10 m tape), E-stop released and SwC on KILL — with the E-stop pressed the
> encoder did not count (2026-12-20 23:49–23:56). Rolling circumference 0.643 m (2026-10-30). `odom.yaml` still holds 0.0178611
> (0.643 / 36, +0.13% off), not changed the night before the demo. **Verification, 20 m straight: 4.17 / 1.30 / 3.96%** (1 of 3 within 2%).

**Verification:** drive a fresh measured 20 m straight line; integrated odometry must match
within **~2%**. Then drive a known square loop — the closure error is the *fused* odometry
check (EKF), not a calibration check.

> [!NOTE]
> **What calibration can and cannot fix**
>
> `meters_per_tick` captures straight-line **scale**. It cannot capture per-turn
> differential slip or gearbox backlash, because only one motor shaft of a paralleled pair
> is instrumented ([ADR C](../design/dbw.md#8-adr-c-drive-distance-encoding)). That is why
> odometry is fused with the IMU in the EKF: **calibration bounds the scale error, the EKF
> bounds the drift.** Nobody should expect raw wheel odometry to close a loop.

## 6.7 Camera intrinsics

Use ROS 2 `camera_calibration` with a printed checkerboard of known square size (e.g. 8×6
inner corners, 25 mm squares) mounted rigidly flat
([calibration.md §3](../design/calibration.md#3-camera-intrinsics)).

```bash
ros2 run camera_calibration cameracalibrator \
  --size 8x6 --square 0.025 \
  --ros-args -r image:=/camera/image_raw -r camera:=/camera
```

Move the board across the **full** field of view and depth range — near/far, all corners,
tilts — until the X/Y/size/skew bars are full. Commit, then save as
`config/calibration/camera_front.yaml` in ROS `CameraInfo` format.

**Verification:** rectify a checkerboard image; straight board edges must appear straight.
Reprojection error < ~0.3 px as reported by the tool.

Record: reprojection error = *(measure)* px · squares = *(record)* · resolution = *(record)*

> [!TIP]
> **RealSense users: re-verify anyway**
>
> Factory intrinsics are available from the driver, but re-run the checkerboard for the
> exact lens and resolution you will actually stream.

## 6.8 Extrinsics: sensors → `base_link`

**Define `base_link` first** ([calibration.md §4.1](../design/calibration.md#41-base_link-definition)):
center of the **rear axle, on the ground plane, X forward, Z up, Y left** (REP-103/105). The
Ackermann parameters from step 2 are measured from this origin.

**Coarse, by measurement:** for each sensor, tape-and-level the translation (x, y, z) and
orientation (roll, pitch, yaw) from `base_link` to the sensor frame. This gets you to a few
cm and a few degrees.

**LiDAR refinement** ([calibration.md §4.3](../design/calibration.md#43-lidarbase_link-refinement)):

1. Park a known distance from a flat wall, perpendicular. The scan of the wall should be a
   straight line at the measured range, centered. Adjust yaw/x/y until it matches.
2. Confirm zero-heading points **forward (+X)** and that left/right are not mirrored.

**Camera↔LiDAR refinement** ([calibration.md §4.4](../design/calibration.md#44-cameralidar-cross-sensor-refinement)):
place a target visible to both at several known positions; verify a LiDAR return projects
onto the correct camera pixel through the intrinsics and both extrinsics chained via
`base_link`. Adjust until projection error is a few pixels / few cm.

**Record sheet — extrinsics** (artifact: `config/calibration/extrinsics.yaml` or URDF joints)
— *no reference column: the mast is deliberately left for each team to lay out, so every pose
here is yours. Acceptance is the projection check below.*

| Sensor | x (m) | y (m) | z (m) | roll (°) | pitch (°) | yaw (°) |
|---|---|---|---|---|---|---|
| `camera_link` | *not measured* | *not measured* | *not measured* | *not measured* | *not measured* | *not measured* |
| `laser`/`lidar_link` | 0.57 | 0 | 0.415 | *not measured* | *not measured* | 180 |
| `imu_link` | *URDF estimate* | *URDF estimate* | *URDF estimate* | *not measured* | *not measured* | *not measured* |
| `gnss_link` (optional) | — | — | — | — | — | — |

**Verification:** overlay projected LiDAR points on a camera image of a known scene; points
must land on the corresponding structure.

> **Vehicle 2:** LiDAR x refined with a box face 1.13 m ahead of the rear axle (read 1.179 m at x 0.62, 1.129 m at 0.57); yaw 180°
> checked with a hand in front; z is the scan plane, 0.415 m (2026-12-20). IMU on the rear axle centre per the team, URDF
> (0.187, 0, 0.162) not changed. Camera not used. The LiDAR–camera projection check was not done. `config/calibration/extrinsics.yaml`.

> [!CAUTION]
> **Extrinsics are only valid while the mast holds its geometry**
>
> Re-run this section after **any** mechanical change — a re-mounted sensor, a bumped mast,
> new tires (which change `base_link` height). A silently invalidated extrinsic looks like a
> SLAM problem in step 8.

## 6.9 IMU and time sync

**IMU** ([calibration.md §5](../design/calibration.md#5-imu-calibration)) — a standalone
BNO085-class module on the Teensy's second I²C bus, calibrated in-repo. There is no ground-station tool.

1. Drive the vendor calibration sequence (slow figure-8 for the magnetometer, rest for the
   gyro, static orientations for the accel) until the **calibration-status byte** reads fully
   calibrated. **Log that byte** — a partially-calibrated IMU is a silent yaw-drift source.
2. Level: with the vehicle stationary and level, roll/pitch ≈ 0 and stable over 60 s. Record
   any residual as a static offset.
3. Rotate the vehicle a known 90°; confirm yaw changes ~90° **in the correct sign**.
4. Publish the IMU→`base_link` rotation as a **static transform in the URDF**, not a driver
   parameter. A wrong rotation corrupts yaw silently — the highest-risk step here. Photograph
   the physical mounting alongside the values.

**Time sync** ([calibration.md §6](../design/calibration.md#6-time-synchronization)) — much
simpler than it was, because there is only one clock domain now:

- Single authoritative clock = **the laptop**. Every sensor is physically connected to it, so
  they are already laptop-referenced.
- The Teensy uses **micro-ROS session time sync**, replacing the MAVLink `TIMESYNC` offset
  estimation the two-clock design required. **Verify the sync is actually established** at
  startup rather than assuming it; log the reported offset once per session.
- Record the mean USB round-trip latency once via a loopback test; subtract as a fixed offset
  if it is significant relative to a control period.
- `use_sim_time=false` on the vehicle — but **true in simulation**, the one place the twin and
  the vehicle legitimately differ.

**Verification:** wiggle a feature seen by both LiDAR and camera while driving; the events
should align within one sensor period. Confirm `robot_localization` is not rejecting
measurements as out-of-sequence.

Record: mean USB round-trip latency = *(measure)* ms · micro-ROS session offset = *(record)* ·
IMU calibration-status byte = *(record)*

## 6.10 Calibration artifact index

| Subsystem | Procedure | Artifact | Done |
|---|---|---|---|
| Steering zero + scale | §6.5 | `config/calibration/steering.yaml` (`c0`, `k`) | ☐ |
| Drive odometry | §6.6 | `config/calibration/odom.yaml` (`meters_per_tick`) | ☐ |
| Camera intrinsics | §6.7 | `config/calibration/camera_front.yaml` | ☐ |
| Extrinsics | §6.8 | `config/calibration/extrinsics.yaml` or URDF joints | ☐ |
| IMU | §6.9 | `config/calibration/imu.yaml` (offsets, mounting transform, part number) | ☐ |
| Time sync | §6.9 | loopback-latency note; micro-ROS session offset | ☐ |
| Sensor-shaft travel (wrap check) | §6.4 | recorded in `steering.yaml` alongside `c0`, `k` | ☐ |
| As-built BOM | [step 1](01-bom-sourcing.md) | `config/calibration/bom_asbuilt.md` | ☐ |

Every artifact carries date, operator, vehicle serial, and firmware/software git commit.
**Re-run the relevant section after any mechanical change** — new tires, re-mounted sensor,
re-flashed firmware.

## 6.11 Gate to step 7

- [ ] Every row of the §6.2 failsafe table verified wheels-off, 5a included
- [ ] Freewheel-on-E-stop confirmed (or hold-behavior re-analyzed for a wiper-motor build)
- [ ] Default = STOCK on every power-up and every fault
- [x] Steering mechanical limits measured against the ±22.5° target
- [ ] No logic-rail brownout under steering stall
- [ ] Drive stall current confirmed **< 30 A/channel continuous**
- [ ] Steering sweep verifies within ±1° and returns to 0° at center
- [ ] Odometry verifies within ~2% over a fresh 20 m straight line
- [ ] Camera reprojection error < ~0.3 px
- [ ] LiDAR points project onto the correct camera structure
- [ ] IMU verified; yaw changes correctly through a known 90°
- [ ] All seven calibration artifacts committed with full stamps

> **Vehicle 2 (2026-12-21):** steering limits measured (15.52° / 20.46°). Odometry over 20 m: 4.17 / 1.30 / 3.96% — **not within 2%**.
> Steering sweep checked against the end angles, not a gauge. No camera calibration, no LiDAR–camera projection, no 90° yaw test.
> Committed under `config/calibration/`: `steering.yaml`, `odom.yaml` (placeholder value), `extrinsics.yaml`, `imu.yaml`,
> `time_sync.yaml`. Failsafe rows: §6.2. [Validation report](validation-report.md).

---

**Previous:** [5. Software install](05-software.md) · **Next:** [7. Manual drive](07-manual-drive.md)
