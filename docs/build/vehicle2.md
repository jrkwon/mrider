# Vehicle 2: What Was Integrated, and Its Limits

Team 2 of the Fall 2026 course built a working drive-by-wire vehicle and demonstrated it on
2026-12-21. Their firmware and launch setup were merged from
[their fork](https://github.com/YouigkiKim/mrider_space0) on 2026-12-30. This page says what that
code is good for and what was not tested. The team's own numbers are in the
[validation report](validation-report.md).

> [!CAUTION]
> **For vehicle 2 only, and not through the safety bring-up**
>
> - **Vehicle 2 only.** The constants, the steering zero and the calibration files belong to one car.
> - **The failsafe matrix and the staged bring-up were not completed.** Do not read "it drove" as
>   "it is safe to drive".
> - **There is no stock mode to fall back to.** The stock ECU of vehicle 2 was destroyed.
> - **Nav2 starts at 0.6 m/s, not 0.25 m/s.** Only the `limits` role of `mitt_real.sh` lowers it. Do
>   not switch to AUTO before that role prints `Ready`.
> - **One person holds the transmitter** and watches the car whenever it can move. Stop it with SwC to
>   KILL, or with the E-stop.

## Vehicle 2 only

| Part | What ties it to vehicle 2 |
|---|---|
| `firmware/mitt_dbw` | `include/config/vehicle_config.h` has values for `MITT_VEHICLE=2` only. Any other number stops the build with an `#error` |
| `config/calibration/` | `odom.yaml` says `vehicle: 2`. `real.launch.py` refuses to start for a vehicle the file does not name |
| `ros2_ws/tools/real_car/` | The scripts default to vehicle 2 and to its basement map, `maps/demo_20261220.yaml` |
| Steering zero `c0` | The value in use is in the EEPROM of that car's Teensy. `steering.yaml` only records it. A new Teensy must be zeroed again |

Three changes reach every vehicle:

- `twist_mux.launch.py` runs `zero_sign_filter.py` between `twist_mux` and the controller, in the
  twin too.
- `real.launch.py` refuses to start without an `odom.yaml` that names the vehicle.
- `real.launch.py` refuses to start with `ROS_LOCALHOST_ONLY=1`.

## What was not completed

From the [validation report, §2](validation-report.md#2-bring-up-stages-safetymd-6):

> **No stage was passed in order.** The integrated firmware arrived on 2026-12-17–20 and the
> vehicle went to floor driving and Nav2 on 2026-12-20 with the rows below still open.

On the failsafe matrix, the same section:

> rows 3 (RC loss, bench) and 5 (E-stop, bench) recorded; row 2 seen once as an incident; the
> others, the laptop-off E-stop, row 5a and "default STOCK on power-up" not tested.

On the hardware override (Layer B) with the Teensy halted:

> **Not done.** A Layer B sweep on 2026-12-19 ran with the Teensy alive. Going back from B to A, the
> car rolled backwards 4 times (cause not found)

So command loss, brownout, driver signal loss with the Teensy halted, and a firmware hang were never
tested on this vehicle. On the E-stop with the car moving, the validation report says:

> **E-stop under motion and the coast-down distance: not done**

The [team's final report](../course/reports/vehicle2.md) says the same in Korean: "failsafe matrix
전체 시연과 Teensy를 멈춘 Layer B 정식 시험은 하지 못했다" (the full failsafe matrix demonstration
and the formal Layer B test with the Teensy halted could not be done). The row-by-row record is in
[step 6, §6.2](06-bench-test.md#62-failsafe-matrix-verification).

## The stock ECU is gone

The ECU was destroyed on 2026-12-13, when the pack was wired straight in instead of through the
converter during charging, and it could not be replaced
([report §4.1 and §4.3](../course/reports/vehicle2.md#4-failure-analysis)). The design documents say
that losing logic power or pressing the E-stop returns the car to its factory controller. On
vehicle 2 the relays still drop to STOCK, but STOCK leads nowhere: the motors are left unpowered,
the car coasts with its steering free, and the parent remote does not drive it.

## Hazards the team recorded

- **A software `ESTOP` does not drop the relays.** After a steering-angle fault or a lost laptop
  link, the firmware commands neutral and leaves the motors connected to the driver. The E-stop, SwC
  in KILL and loss of the RC signal do drop them. This differs from
  [safety.md §6](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first), and the team chose it
  ([design, §12 X4, Korean](../01_development/01_firmware/04_integrated_firmware_design.md)).
- **Leave Layer B through KILL.** This is the team's workaround for the rollbacks above: SwC to KILL,
  then SwA up, then SwC to the middle to arm again
  ([bench record, Korean](../03_validation/01_firmware/02_steering_bench.md)).
- **The drive encoder misses ticks**, about 8 of 36 per wheel turn, and was not repaired. The team
  relaxed the firmware's motion checks to live with it, so "a dead encoder now takes up to 4 s to stop
  the car" (`mitt_config.h`).
- **The steering potentiometer can shift.** Its mount is temporary. After anyone touches it, measure
  both locks and the zero again. An angle fault ended the last AUTO run on demonstration day; its
  cause is not known. Pulling the sensor wire was not tested, and a loose wiper may not raise a fault
  ([safety.md §2, row 9](../design/safety.md#2-failsafe-matrix)). Since 2026-12-31 this sensor is the
  project's design ([dbw.md §6.1](../design/dbw.md#61-decision-2026-12-31-a-potentiometer-on-the-kingpin)); this
  mount is not.
- **The Teensy lost power for about 20 s** on 2026-12-20, cause unknown. The firmware does not watch
  the battery voltage.
- **The laptop can stop the car.** Backward steps of the laptop clock caused two `ESTOP`s on
  demonstration day, and a Wi-Fi change disconnected the USB devices
  ([troubleshooting, Korean](../01_development/06_ros_stack/02_link_and_clock_troubleshooting.md)).

## The speed cap

Apart from its first 12 s in AUTO, the demonstration ran Nav2 at 0.25 m/s. That value is set at run time, by the `limits` role of
`ros2_ws/tools/real_car/mitt_real.sh` with `ros2 param set`. `nav2_params.yaml` still says 0.6 m/s.

- **The car has run without it more than once.** On 2026-12-20 at 15:25 one `ros2 param set` hung and
  the smoother stayed at 0.6 m/s (`mitt_real.sh`). In autonomous run 2 that evening the forward cap was
  not applied, and Nav2 commanded up to 0.60 m/s
  ([bag record](../03_validation/04_simulation/08_bag_vs_twin.md)). On 2026-12-21 the first AUTO
  segment ran at 0.6 m/s until the team lowered it
  ([demo runs](../03_validation/06_ros_stack/02_demo_runs_20261221.md)).
- **Commit `049b412` improves it.** It was committed at 23:31 on 2026-12-21, after those runs. The
  script now reads each value back, prints
  `Ready` only when all of them match, otherwise prints `DO NOT drive in AUTO`, and checks the
  forward cap again about every 5 s. The commit records a syntax check and one correct read-back on
  the vehicle. It records no test of a rejected or lost cap. The team's development record lists the
  problem as solved.
- **What remains.** `Ready` is only a message: nothing stops AUTO before it. Starting `nav2.launch.py`, or `real_stack.launch.py` with `nav2:=true`, without the `limits` role
  leaves 0.6 m/s. Below Nav2, the firmware and `mitt_hardware` limit the forward speed command to
  1.0 m/s. A comment in `mitt_real.sh` says the drive effort ceiling tops out near 0.3 m/s, but the
  top speed was not measured, so do not count on it.

**Before AUTO:** wait for `Ready` in the `limits` pane, then check it yourself:

```bash
ros2 param get /velocity_smoother max_velocity     # expect [0.25, 0.0, 1.0]
```

## Constants still marked as placeholders

The firmware build prints a warning that starts "vehicle 2 constants are PLACEHOLDERS". The code
and the documents do not agree on all of them, and this merge does not settle it:

| Constant | In the code and calibration files | In the team's documents |
|---|---|---|
| Steering end angles, 15.52° / −20.46°, and the scale `k` made from them | Placeholder; to be measured with an angle gauge (`vehicle_config.h`, `steering.yaml`) | Accepted as final on 2026-12-21, still without an angle gauge ([steering pot record](../01_development/01_firmware/07_steer_pot_development.md)) |
| `meters_per_tick` | 0.0178611, "PLACEHOLDER, not a rollout" (`odom.yaml`) | Measured as 0.017884 on 2026-12-20 and not put into use ([validation report §3](validation-report.md#3-calibration-06-part-b)) |
| Drive encoder sign, +1 | "NOT VERIFIED" (`odom.yaml`), to be measured (`vehicle_config.h`); but `mitt_config.h` records the same check as the documents | Verified: +108 ticks over 1.92 m pushed forward ([validation report §2](validation-report.md#2-bring-up-stages-safetymd-6)) |
| Potentiometer mount | "only taped", "no floor driving" (`vehicle_config.h`) | Fixed again on 2026-12-20 but still temporary, then driven on the floor; the record calls the code comment out of date |

## Other places where the records disagree

- **USB dropouts.** The final report, [step 4](04-firmware.md) and [step 5](05-software.md) say 28
  dropouts in 30 minutes. The [validation report](validation-report.md#1-acceptance-gates) corrects
  this to 0: the laptop clock had jumped. The 5.56 s link loss in run 2 was real.
- **`ROS_LOCALHOST_ONLY`.** `setup_env.sh` sets 1 and says it stays 1 on the vehicle.
  `real.launch.py` refuses 1, because the micro-ROS agent ignores it. On the vehicle, run
  `export ROS_LOCALHOST_ONLY=0` after sourcing `setup_env.sh`, in every terminal. **This opens the
  car's topics to the local network.** Only the ROS domain, 12, then separates it from other
  computers.
- **Firmware environment name.** The final report's reproduction steps say `-e mitt_dbw`. The
  environment is `mitt_dbw_v2`.

## Where to go next

| To do this | Read |
|---|---|
| Build and flash the firmware | [`firmware/README.md`](https://github.com/jrkwon/mrider/blob/main/firmware/README.md), [setup guide (Korean)](../02_guide/01_firmware/04_setup_guide.md) |
| Start the car | [Bring-up guide (Korean)](../02_guide/06_ros_stack/01_real_car_bringup_guide.md), [demo guide (Korean)](../02_guide/06_ros_stack/02_demo_run_guide.md) |
| Understand the steering potentiometer | [dbw.md §6](../design/dbw.md#6-adr-angle-sensor-technology-magnetic-encoder-vs-potentiometer), [guide (Korean)](../02_guide/01_firmware/05_steer_pot_guide.md) |
| Adapt the firmware to another vehicle | [Measure its constants](04-firmware.md#what-each-vehicle-measures) and add a branch to `vehicle_config.h`, then pass [safety.md §6](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first) in order |
