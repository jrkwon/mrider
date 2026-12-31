# 4. Firmware Bring-up: Teensy DBW Controller

**Goal:** flash and validate the single controller that closes every DBW loop, in stages, with
the motor disconnected until the software is trustworthy.

- **Prerequisites:** Section 3 complete; motor driver DIP switches set for independent R/C (PWM)
  mode, per the [Order Log](../order-log.md) entry for the board fitted; **the Teensy's
  `VUSB`–`VIN` pads cut** (below);
  isolated logic rail built and verified.
- **Specification:** [design/dbw.md](../design/dbw.md) · [design/safety.md](../design/safety.md)

> [!IMPORTANT]
> **`firmware/mitt_dbw` is vehicle 2's firmware**
>
> It was merged on 2026-12-30 and builds for vehicle 2 only. The stages on this page were not passed
> in order. Read [Vehicle 2: status and limits](vehicle2.md) before you flash it.

> [!CAUTION]
> **Cut `VUSB`–`VIN` on every Teensy before it ever sees external power with USB attached**
>
> The two pads are **joined from the factory**, so powering `VIN` from the logic rail while the
> laptop USB is plugged in shorts two supplies together and **back-feeds the laptop's USB port**.
> PJRC puts a cut-apart pad pair on the underside for this.
>
> MRider needs the cut on all three boards: the Teensy is on the logic rail *and* holds a
> permanent USB link, because that link carries command **and** feedback
> ([failsafe row 2](../design/safety.md#2-failsafe-matrix)). Do it before Stage 0 — the first
> moment both supplies are present — and the laptop at risk is a student's own.
>
> **Where the pads are, and how to be sure you cut the right thing.** On the **underside**, near the
> USB end, **right beside the `5V` pin** — which is the top-left corner when the board is face down
> with the USB at the top, because the columns mirror. Two small pads bridged by a **short, thin
> trace**.
>
> **Expect to have trouble seeing it, and do not take that as a sign you are in the wrong place.**
> PJRC's own page still carries a `TODO` where the photograph of these pads should be, and the
> trace is fine enough that a loupe helps. **Identify it electrically instead** —
>
> | probe from | to | before the cut |
> |---|---|---|
> | `5V` pin | USB connector's 5 V | **beeps** — this is the path you are breaking |
> | `5V` pin | one pad of the pair | beeps → that is the **`VIN`** side |
> | USB 5 V | the other pad | beeps → that is the **`VUSB`** side |
> | pad | pad | beeps → the trace between them is the cut |
>
> **If a candidate pair does not satisfy all four, it is not the pair. Stop and look again.**
>
> Then —
>
> | | |
> |---|---|
> | **Cut** | A sharp craft knife, two or three light passes across the trace between the pads. Do not dig; the goal is to part a trace, not to carve the board. |
> | **After** | The same continuity check. **It must now be open.** Then check `VIN` to `GND` is not shorted. |
>
> **After the cut, USB alone will not power the board — and that is going to surprise someone.**
> PJRC's wording is that cutting "will isolate the USB power from the rest of the circuit board", so
> a Teensy on a bench with nothing but a laptop cable is **dead, not broken**. On this project the
> logic rail has to be up before the board does anything, including being programmed. **Label each
> board** once cut, because an unlabeled cut Teensy that does not enumerate looks exactly like a
> failed one, and there are thirteen students and no spare.
>
> **It is reversible** — PJRC: "the pads can be soldered together" — so a board that ends up on a
> bench permanently can be put back. Record it in the Order Log if you do.

- **Expected outcome:** the Teensy holds a commanded steering angle against a hand
  disturbance, publishes `DbwStatus` at ≥ 50 Hz with zero USB dropouts over 30 minutes, and
  both override layers are demonstrated.

> [!WARNING]
> **Draft — not yet validated on hardware**
>
> This procedure is derived from the design documents. No MRider build has been brought up
> yet, so timings, pin assignments, and library behavior are **unconfirmed**. Treat every
> number as a target to verify, not a measurement.

> [!NOTE]
> **Architecture change**
>
> This step previously covered two controllers — an Arduino Nano smart-servo *and* a Pixhawk
> running PX4. [Decision D3](../design/adr-dbw-architecture-review.md#46-decision-adopted-2026-08-07)
> replaced both with a single Teensy 4.1 running micro-ROS. If you are following an older
> printout, discard it: there is no PX4, no MAVLink, no servo-PWM capture, and no I²C
> register map in this build.

---

## 4.1 The datapath you are building

One command path, one feedback path, one transport, one clock.

```
laptop  /mitt/dbw/command  (DbwCommand: steering_angle rad, speed m/s)
              │
              │  micro-ROS over USB serial  (micro_ros_agent runs on the laptop)
              ▼
      Teensy 4.1  ── position loop >=200 Hz vs. absolute load-side angle sensor
              │  ── throttle ramp / cap / direction interlock
              │  ── RC serial decode, safety supervisor, watchdog
              ▼
      Teensy PWM ──▶ RC signal MUX ──▶ motor driver, R/C mode (RC1, RC2)
              ├── motor Left  → steering gearmotor
              └── motor Right → paralleled rear traction motors

      Teensy  ──▶ /mitt/dbw/status  (measured angle, setpoint, speed, ticks, mode, faults)
```

### The pin assignment — the one table that must be frozen before an iron is hot

**On a breadboard you move a wire; on perfboard you desolder.** So this table, not a figure, is
where the assignment lives, and **both** the bench layout
([§3.5.3](03-electrical.md#353-build-the-circuit-twice-and-not-for-the-reason-it-sounds-like)) and the soldered
signal board ([§3.5.4](03-electrical.md#354-transferring-to-perfboard-three-boards-become-one))
use the **same numbers**. *If they differed, the bench would prove nothing about the board.*

| Signal | Pin | Fixed or chosen | What has to be true |
|---|---|---|---|
| Drive encoder **A** (Hall latch A OUT) | **0** | chosen | A QDC channel. `QuadEncoder(ch, 0, 1, 0)` is the library's own example, so the pair is known good. **Crossbar: pin 0 excludes pins 5 and 37** |
| Drive encoder **B** (Hall latch B OUT) | **1** | chosen | Same channel. **Crossbar: pin 1 excludes pin 36** |
| Steering potentiometer **wiper** | **18** | chosen | Analog input **A4**. No pull-up on this line, and **`Wire` must never be started**: it would drive this pin. *(SDA for the AS5600 until 2026-12-31. Pin 19, its SCL, is now unused)* |
| **E-stop sense** in | **20** | chosen | Plain digital in, fed by the relay board's divider. **Taking it forecloses Serial5, whose TX is pin 20** |
| **Relay gate** out | **21** | chosen | Any digital out. Goes to a terminal, not a header |
| **i-BUS** RX | **15** | chosen | Serial3 RX. **Must be a hardware serial RX, and it cannot be Serial1** — see below |
| **PWM** out to the signal MUX — **steering** | **2** | chosen | PWM-capable. To the MUX's master input for the channel that reaches `RC1` |
| **PWM** out to the signal MUX — **drive** | **3** | chosen | PWM-capable. Master input for the channel that reaches `RC2` |
| IMU **SDA1** (BNO085) | **17** | **fixed by hardware** | `Wire1` on a Teensy 4.1, **not `Wire`**, whose SDA pin carries the steering potentiometer ([sensors.md §3](../design/sensors.md#3-imu)). **Taking 16 and 17 forecloses Serial4** |
| IMU **SCL1** | **16** | **fixed by hardware** | Same |

*The last four rows read "not assigned" until 2026-11-10, while the signal-board figure in
[§3.5.4](03-electrical.md#354-transferring-to-perfboard-three-boards-become-one) had already
placed them on these pins. The figure was not wrong; this table, which it names as its source,
had not caught up. Check 24 in `scripts/check_docs.sh` now compares the two.*

> [!WARNING]
> **Taking pins 0 and 1 for the encoder forecloses Serial1, and i-BUS needs a hardware serial port**
>
> Pin 0 is **Serial1 RX**. [§3.5](03-electrical.md#35-signal-wiring) puts the
> drive encoder's A channel there, and [dbw.md §10.2](../design/dbw.md#102-firmware-blocks)
> requires *"i-BUS on a hardware serial port."* **Both cannot have Serial1.**
>
> *This is a decision, not a fault — the Teensy 4.1 has eight hardware serial ports — but it has
> to be made and written down rather than discovered when the encoder stops counting the first
> time the receiver is plugged in.* **Serial3 (RX = pin 15) is clear of everything in this
> table; Serial5 is not, because its TX is the E-stop sense pin.**
>
> **Confirm at the bench before soldering.** The i-BUS idle level is already metered: the
> FS-iA6B idles at 3.3 V (bench, 2026-12), so it lands on pin 15 through a wire link. A
> different receiver is metered again first — the Teensy 4.1 is not 5 V tolerant
> ([§3.5](03-electrical.md#35-signal-wiring)).

---

**Why this matters for debugging.** Command and feedback share one link and one clock, so
`ros2 topic echo /mitt/dbw/status` shows both sides of the loop and `ros2 bag` captures a
complete record. The superseded design split them across four boards and two transports,
which is what made latency and dropout faults nearly impossible to localize.

---

## 4.2 Toolchain setup

```bash
# PlatformIO (firmware)
pip install --user platformio
pio --version

# micro-ROS agent — NOT available in the Humble apt repos, build from source
mkdir -p ~/uros_ws/src && cd ~/uros_ws
git clone -b humble https://github.com/micro-ROS/micro_ros_setup.git src/micro_ros_setup
rosdep install --from-paths src --ignore-src -y
colcon build && source install/local_setup.bash
ros2 run micro_ros_setup create_agent_ws.sh
ros2 run micro_ros_setup build_agent.sh && source install/local_setup.bash
```

> [!CAUTION]
> **Verify this before writing any firmware**
>
> - [ ] A **`micro_ros_arduino` release exists for Humble** with Teensy 4.1 support.
> - [ ] The transport is **USB serial** — the official package does not ship native
>       Ethernet. Accept that, or scope a custom transport deliberately.
>
> **If no Humble release exists**, fall back to a framed **binary** protocol with CRC and
> sequence numbers over the same USB link — never unframed ASCII
> ([dbw.md §9](../design/dbw.md#9-teensy-41-firmware-platform-and-version-pinning)). The
> architecture does not depend on micro-ROS; only the typed-message convenience does.

Record every version you flashed — this is now the platform's reproducibility claim, since
there is no upstream autopilot provenance to lean on
([software.md §6.3](../design/software.md#63-version-pinning)):

```bash
pio pkg list                     # platform + framework versions
# record micro_ros_arduino release tag, Teensyduino version, agent commit
```

---

## 4.3 Stage 0 — Teensy alone, no motor wired

Corresponds to [safety.md Stage 0](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first).
**Nothing is connected to the motor driver yet.**

Wire only: steering potentiometer (3.3 V, GND, wiper to pin 18), drive encoder, **E-stop sense**, USB to laptop.

> [!IMPORTANT]
> **The E-stop sense input, and what the firmware must do with it**
>
> [dbw.md §10.3](../design/dbw.md#103-safety-state-machine) has `E-stop` as a transition **into**
> `ESTOP` and `E-stop released + RC arm` as the only way **out**. Both need this input; it was
> specified in the state machine and missing from the harness until 2026-10-28.
>
> **Read it as a plain digital input — high means the authority chain is energized.** Wiring and the
> divider are in [§3.5](03-electrical.md#351-hardware-rc-signal-mux-wire-this-it-is-not-optional).
>
> **Four behaviors, and the second is the one that matters:**
>
> 1. **Low → enter `ESTOP`.** *Level, not edge: the rules below apply whenever the line is low,
>    including when `ESTOP` was already entered for some other reason.*
> 2. **Low → stop running the position loop and emit exactly 1.5 ms on both lines.** *Corrected
>    2026-11-10. This used to say "center steering" and "freeze the integrator", which leaves the
>    proportional term alive:* the motor is unpowered, the wheels stay where they were, and the
>    loop goes on emitting `Kp · error` for as long as the button is down. **Releasing the button
>    powers the driver up, and with `SW6 = 0` the driver takes the pulse it sees at that moment as
>    "stop"** ([§3.5](03-electrical.md#35-signal-wiring)). Press the E-stop mid-turn and every
>    command afterwards is offset by that turn — or the driver refuses to start, error LED two
>    blinks. The manual describes both; which one a given off-center pulse produces has not been
>    observed on this board as of 2026-11-10, and neither is acceptable. *"Center steering" on entry to `ESTOP` is right for every other cause, where the
>    motor still has power. Here there is nothing to center with.*
> 3. **High again → keep emitting 1.5 ms for a hold-off, and zero the loop state before it runs
>    again.** The driver needs time to boot and calibrate. **Start at 1 s and shorten it only
>    against a measurement** — the manual gives no boot time, and this repository has not timed
>    one as of 2026-11-10. **An arm request during the hold-off is ignored, not queued.**
> 4. **High again → stay in `ESTOP` until an RC arm.** Releasing the button must not be a *go*
>    command. The hardware has already restored traction and authority; **the question "should we
>    drive again?" is policy, and policy is firmware.**
>
> **Publish it in `/mitt/dbw/status`.** Thirteen students debugging three vehicles will otherwise
> spend twenty minutes on what a flag answers in five seconds — and a behavior-cloning dataset
> captured through an E-stop event is garbage that nothing else marks.
>
> **It is never the thing that stops the vehicle.** The NC contacts and the coils do that, with the
> Teensy dead. *A sensed input that gets relied on is how a hardware interlock quietly becomes a
> software one.*

### Verify the angle sensor first, in isolation

```bash
cd firmware/bench
pio run -e pot_check -t upload -t monitor    # raw counts, voltage and noise, 10 lines a second
# Turn the steering by hand through its FULL mechanical travel.
```

> [!CAUTION]
> **The travel check is not optional**
>
> The potentiometer is **single-turn**. Turn the steering lock to lock and confirm the reading is
> **monotonic with no jump**, and stays **between 40 and 4055** at both locks. Reaching an end of
> the track is FMEA row 2, severity 5: a garbage angle feeding a position loop that drives a motor.
> If it does, turn the potentiometer body in its mount and measure again. Do not proceed.

> [!WARNING]
> **Pull each wire before you trust the fault check** *(open as of 2026-12-31)*
>
> A wiper wire that is off leaves pin 18 floating, and nobody has tested what it reads then
> ([safety.md §2, row 9](../design/safety.md#2-failsafe-matrix)). Test it like this:
>
> 1. **Do it after your constants are in and the zero is stored.** Without a zero the encoder fault is
>    always set, so the test would pass and prove nothing.
> 2. Steering motor leads disconnected. Before **each** pull, check in `/mitt/dbw/status` that the encoder
>    fault is **clear** and that `steering_angle` follows the wheel.
> 3. Take off 3.3 V, GND and the wiper, one at a time, at several wheel positions. The encoder fault
>    must set **and stay set** for as long as the wire is off. Watch for at least 5 s and turn the
>    wheel meanwhile: the firmware clears the fault after 0.2 s of steady readings, so a fault that
>    only flashes is a **fail**. Write down `steering_angle` while the wire is off.
> 4. Reconnect. If the fault does not clear, it has latched: put the wheels back where they were and
>    reboot the Teensy before the next pull.
>
> **If a pulled wiper can look like an angle, do not close the steering loop.** The change to
> `ESTOP` is a separate check: a lost angle causes it only with `kSteerSensorUsed = true`. Make it
> with both effort ceilings at 0 and the steering motor leads still disconnected: release the E-stop,
> arm to `MANUAL_RC`, then pull the wire. The mode must change **from `MANUAL_RC`** to `ESTOP`. It
> also reads `ESTOP` at boot and before arming, which proves nothing.

### What each vehicle measures

The firmware has one block of constants per vehicle, in
[`vehicle_config.h`](https://github.com/jrkwon/mrider/blob/main/firmware/mitt_dbw/include/config/vehicle_config.h).
**Only vehicle 2 has one.** For any other number the build stops with an `#error`, and that is on
purpose: a borrowed constant gives a steering angle that looks right and is wrong. Copy the
template under *A NEW VEHICLE* in that file, replace every `MEASURE`, and add an environment to
`platformio.ini`. **Never copy a number from vehicle 2.**

| Measure on your vehicle | How | Goes into |
|---|---|---|
| Raw counts at full left and full right lock | `pot_check` with `firmware/bench/tools/steer_pot_calib.py`, wheel held against each lock | `kSteerRawLeft`, `kSteerRawRight` |
| Front right wheel angle at each lock | Digital angle gauge, [calibration.md §1.2](../design/calibration.md#12-countsdegrees-scale-two-point-multi-point). Pass both to the tool as `--theta-left` and `--theta-right`; its defaults are vehicle 2's | `kThetaLeftDeg`, `kThetaRightDeg`. The scale is computed from them |
| Which way the wheels turn for a steering pulse **longer than 1500 µs** | Through Layer B (transmitter straight to the driver), wheels off the floor. See the note on direction below | `kSteerPulseSign`: `+1` if the longer pulse turns the wheels left, `-1` if right. Vehicle 2 is `-1` |
| Meters per encoder tick, and its sign rolling forward | Roll-out, [calibration.md §2](../design/calibration.md#2-drive-distance-encoder-ticksmeters) | `kMetersPerTick`, `kDriveTicksSign` |
| The zero, wheels straight | [calibration.md §1.1](../design/calibration.md#11-find-mechanical-center-zero), E-stop pressed, then the `/mitt/dbw/zero_steering` service | The Teensy's EEPROM. **Not in the code** |
| That the angle can be trusted | The zero is stored, the encoder fault stays clear while the wheels turn lock to lock, and the pulled-wire test above passes | `kSteerSensorUsed`: start with `false`, then `true` |

The calibration tool prints its result under vehicle 2's constant names (`kSteerPotRawLeft` and so
on). Take only the numbers and put them under the names in this table.

> [!WARNING]
> **Steering direction: two rules disagree, and this is open** *(2026-12-31)*
>
> The design rule is that a positive effort is a longer pulse and turns the wheels **left**, and that
> a reversed motor is fixed in the wiring. But CH1 to the **right** is also a longer pulse, and
> Layer B passes it straight to the driver. With a longer pulse meaning left, the stick steers
> backwards in Layer B. Vehicle 2 kept the stick correct and set `kSteerPulseSign = -1`; the reason is
> in `vehicle_config.h`. This follows from the code and from vehicle 2; no other vehicle has tested it.
>
> **Before driving, CH1 right must turn the wheels right both through Layer B and through the
> Teensy.** With the current code only `-1` passes both, with the motor wired so that a longer pulse
> turns the wheels right. Reversing CH1 in the transmitter does not help: it flips both layers.
>
> Do not rely on `pwm_effort_check_pot` for this. On vehicle 2 the motor driver did not follow that
> sketch even at effort 0.30; `tune_bench` and the main firmware set the pins differently and moved
> the motors. The sketch also has vehicle 2's sign compiled in, so its printed verdict can be wrong
> for another vehicle. Judge by looking at the wheels.

Record all of them, with the date and how you measured, in `config/calibration/steering.yaml` on
your vehicle's branch. That file is a record: the firmware does not read it.

> [!CAUTION]
> **The loop gains and effort ceilings are vehicle 2's as well**
>
> `mitt_config.h` holds gains, friction values and the two effort ceilings that were tuned on
> vehicle 2, and every vehicle's build uses them. For the first bench build of another vehicle, set
> `kSteerEffortCeiling` and `kDriveEffortCeiling` to 0 **on your vehicle's branch** (the file is
> shared, so do not merge that to `main`), which keeps both loops off, and raise them in the order §4.4 and [safety.md §6](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first)
> give. `tune_bench` also has vehicle 2's constants typed into its source.

### Bring up micro-ROS

**Set the ROS domain in the firmware, per vehicle.** Vehicle *N* uses domain **10 + *N*** — 11, 12
or 13 ([software.md §3.4](../design/software.md#34-ros-domain-one-per-vehicle)). A micro-ROS
client names its own domain when it initializes (`rcl_init_options_set_domain_id`); the agent's
shell does not set it. Make the vehicle number a build flag, so the three boards differ in one
PlatformIO environment line and nothing else:

```ini
; platformio.ini - one environment per vehicle
build_flags = -D MITT_VEHICLE=2     ; firmware asks for domain 10 + MITT_VEHICLE
```

Leave it out and the board comes up in domain 0, the twin's, and a laptop set up for the vehicle
sees an empty graph with no error.

```bash
# Every terminal, with the number on the vehicle:
MITT_VEHICLE=2 source ros2_ws/setup_env.sh

# Terminal 1 — agent
ros2 run micro_ros_agent micro_ros_agent serial --dev /dev/ttyACM0 -b 115200

# Terminal 2 — confirm the vehicle appears
ros2 topic list | grep mitt
ros2 topic echo /mitt/dbw/status --once
ros2 topic hz /mitt/dbw/status          # target: >= 50 Hz
```

### Bring up the IMU

The BNO085 is on the Teensy, not on the laptop ([sensors.md §3](../design/sensors.md#3-imu),
decided 2026-11-16): **`Wire1`, SDA1 = pin 17, SCL1 = pin 16**, 3.3 V and GND from the signal
board's `IMUP` terminal, signals on `IMUS`.

Before any code, with the board unpowered: **measure SDA1 to 3.3 V and SCL1 to 3.3 V.** A few kΩ
means the breakout carries its own pull-ups, which `Wire1` needs and the signal board does not
provide. An open circuit means it does not — add 4.7 kΩ from each line to 3.3 V at the breakout.
Then **take the potentiometer's wiper off its terminal** and run the `imu_check` bench sketch: one
address answers on `Wire1`, `0x4A` or `0x4B`. The sketch also scans `Wire`, which would drive pin 18
against the wiper. It expects the old AS5600 there, so its complaint about a missing `0x36` is
normal now. Put the wiper back afterwards.

What the firmware has to do, and the one rule it may not break:

| | |
|---|---|
| Publish | `sensor_msgs/Imu` on `/imu/data`, `frame_id: imu_link`, **≥ 100 Hz**, orientation + angular velocity + linear acceleration |
| Stamp | micro-ROS session time — the same clock as `DbwStatus.stamp` |
| On a fault | **stop publishing.** A stale sample republished looks healthy to the EKF; silence does not |
| **The rule** | **An IMU read never delays the steering loop.** Bound every `Wire1` transaction in time, and do it outside the loop's deadline. A BNO085 that stops answering must cost the vehicle its heading estimate, not its steering ([FMEA row 13](../design/safety.md#7-fmea-lightweight)) |

```bash
ros2 topic hz /imu/data              # target: >= 100 Hz
ros2 topic echo /imu/data --once     # frame_id: imu_link, a unit quaternion
ros2 topic hz /mitt/dbw/status       # must not have dropped when the IMU came up
```

**Then pull the IMU's SDA1 lead with the steering loop holding an angle.** `/imu/data` stops; the
loop rate and the held angle do not move. That is the test of the rule, and it belongs to Stage 1.

### The 30-minute stability run

```bash
ros2 topic hz /mitt/dbw/status > /tmp/dbw_hz.log 2>&1 &
sleep 1800 && kill %1
```

> [!WARNING]
> **USB dropouts are a blocking defect, not a nuisance**
>
> Under this architecture the USB link carries the **steering setpoint** as well as
> feedback, so a dropout removes the setpoint and drops the vehicle to `ESTOP`
> ([failsafe row 2](../design/safety.md#2-failsafe-matrix)). That is the safe behavior, but
> a link that drops repeatedly is a vehicle that stops repeatedly.
>
> **Target: zero dropped sessions over 30 minutes.** If you see any, fix the cable, the
> port, or the transport before wiring a motor.

**Stage 0 gate**

- [x] Potentiometer monotonic across full travel, both locks clear of its ends
- [ ] `counts → radians` conversion verified against a digital angle gauge
- [ ] After zeroing, the encoder fault is clear before each pull, and sets and stays set with **each** of the potentiometer's three wires pulled in turn, at several wheel positions; with `kSteerSensorUsed = true`, mode changes from `MANUAL_RC` to `ESTOP`
- [ ] `/mitt/dbw/status` ≥ 50 Hz, zero dropouts over 30 min
- [x] Encoder counts change in the correct sign for forward rotation

> **Vehicle 2:** potentiometer 0..4093 without wrap (`9f42e42`), sweep with `FAULT_ENCODER` 0; encoder +108 ticks over 1.92 m forward
> (`eafda41`); status **208.3 Hz** but **28 dropouts > 0.25 s in 30.3 min**; no angle-gauge check; unplugged-sensor test not run on the
> potentiometer. [Validation report §2](validation-report.md#2-bring-up-stages-safetymd-6).

---

## 4.4 Stage 1 — steering motor on the bench, current-limited

Corresponds to [safety.md Stage 1](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first).

**Use a bench supply with an adjustable current limit.** This is what turns a runaway position
loop into a harmless buzz. Set it low — just enough to move the motor unloaded.

Wire the motor driver: Teensy PWM → RC signal MUX → `RC1`, and motor Left → steering motor.

### Measure the actuation frame rate, and verify the signal-loss timeout

This is a required check, not an assumption. **The driver's signal-loss timeout is a DIP switch,
not a property of R/C mode** — `SW6 = 0` stops the motor after 100 ms of lost pulses and `SW6 = 1`
disables it entirely ([§3.4](03-electrical.md#34-wire-the-e-stop-and-mux-first)). *This page said
"inherent" until 2026-11-05.* And the frame rate you actually achieve is a separate question
again, which is what this check measures.

```bash
# With the motor commanded to a steady effort, press the Teensy's reset button
# and confirm the motor STOPS rather than latching at its last command.
```

*Until 2026-11-10 that comment read "unplug USB / press reset". On this build unplugging USB halts
nothing: the Teensy is powered from the logic rail, so it keeps running, sees its commands go
stale and emits **neutral** — which is a different mechanism from the one under test.*

**Then test the hang, which the reset does not.** A reset stops the pulses. A hang does not: the
pulse timer runs on without the loop, and the driver goes on receiving the last width
([safety.md §2](../design/safety.md#2-failsafe-matrix)). So:

```bash
# Build a variant that, on a serial command, enters `while (true) {}` inside the control loop.
# Command a steady effort, send it, and time the motor stopping.
#   - Stops within the watchdog period + 100 ms  -> the watchdog is armed and fed from the loop.
#   - Keeps running                               -> it is not armed, or an interrupt is feeding it.
```

Record the watchdog period you chose beside the result. **A hang test that was never run is the
same as no watchdog**, and this is the only automatic recovery the single-MCU design has.

> [!CAUTION]
> **If the timeout cannot be established, stop**
>
> Revert to independent R/C (PWM) mode and accept the ~50 Hz actuation ceiling
> ([dbw.md §4](../design/dbw.md#4-adr-motor-driver-control-mode-independent-rc-teensy-as-both-masters)).
> [Failsafe row 6](../design/safety.md#2-failsafe-matrix) and FMEA row 9 both depend on this
> behavior — it is one of the layers that makes a single-MCU architecture defensible.

### Tune and measure the position loop

Start with P only, add D, add I last and sparingly. Measure against the
[numeric contract](../design/dbw.md#12-numeric-interface-contract):

| Measurement | Target | How |
|---|---|---|
| Steady-state error | ≤ **1.0°** | Command a series of angles across ±20°, log measured vs. commanded |
| RMS error over sweep | ≤ **1.5°** | Slow triangle sweep, compute RMS |
| Step response (10°) | 90% in ≤ **400 ms**, overshoot ≤ **15%** | Log at ≥ 200 Hz, plot |
| Backlash / hysteresis band | *record the number* | Approach the same angle from both directions |
| Drift over 30 min | ≤ **0.5°** | Hold one angle, log; should be ≈ 0 by construction |
| Disturbance rejection | returns to setpoint | Push the output arm by hand, release |

> [!NOTE]
> **Pre-registered E4 decision point — this is the deadline**
>
> **If the loop cannot hold ≤ 1° steady-state with no sustained oscillation, adopt the E4
> fallback** — a dedicated closed-loop motion controller (Kangaroo x2 class) — rather than
> continuing to tune
> ([dbw.md §3](../design/dbw.md#3-adr-e-steering-control-loop-location-the-key-dbw-decision)).
>
> Firmware tuning is unbounded work. This bounds it. Take the decision on the numbers, not
> on how close it feels.

Also verify the interlocks:

- **Mechanical limit clamp** — drive toward a limit, confirm effort clamps *toward center
  only* and the at-limit fault bit sets.
- **Stall detection** — hold the output arm, confirm the stall bit sets and effort backs off.
- **Setpoint staleness** — kill the publisher, confirm `ESTOP` within 500 ms, steering
  centered then de-energized.
- **Freewheel on power cut** — [safety.md §4.4](../design/safety.md#44-test-procedure-freewheel-on-power-loss)
  steps 1–2.

**Stage 1 gate**

- [ ] All six measurements recorded in `docs/build/validation-report.md`
- [ ] Driver **R/C signal-loss timeout** verified to stop the motor — test it by stopping the
      **pulse train** (halt the Teensy), not by closing a serial port
- [ ] Limit clamp, stall detect, staleness watchdog, freewheel all demonstrated
- [x] E4 decision taken explicitly — adopted or not needed, recorded either way

> **Vehicle 2:** measured on the vehicle with the wheels off, not on a bench motor: steady-state ≤ 0.64°, so **E4 not needed**
> (`6f167bb`). RMS sweep, 10° step, backlash, 30 min drift and disturbance rejection were not measured; the signal-loss timeout was
> not tested with the Teensy halted. The six rows: [validation report §2](validation-report.md#2-bring-up-stages-safetymd-6).

---

## 4.5 Stage 2 — both channels and both override layers

Corresponds to [safety.md Stage 2](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first).
Add the drive motor on the bench, wheels off.

### Layer A — RC serial closed-loop override

Bind the RC set, wire the receiver's i-BUS output to a Teensy hardware serial port (115200 8N1, **not** inverted — SBUS would need inversion, i-BUS does not). Verify:

- Moving the mode switch puts the vehicle in `MANUAL_RC` (visible in `DbwStatus.mode`)
- The sticks command an **angle** — the position loop is still closed behind them
- Override engages within **≤ 200 ms** from any state
- RC frame loss → `ESTOP`

### Layer B — hardware RC signal MUX

> [!CAUTION]
> **This is the condition on which the whole architecture was adopted**
>
> D3 concentrates the steering loop, throttle, override, and arming on one MCU. The
> justification for accepting that is that override is a **wiring property**, not a firmware
> property. **That claim must be demonstrated here, not assumed.**

**Test it with the Teensy deliberately halted.** Hold the Teensy in reset (or unplug it
entirely), then:

- [ ] Flip the MUX channel and confirm the RC transmitter drives the MDDS30 **directly**
- [ ] Confirm steering responds to the sticks with the Teensy dead
- [ ] Confirm the traction channel behaves as designed in this state

Note what changes: through Layer B the override commands raw **effort**, open-loop — not an
angle. Feel the difference on the bench before you need it on the ground. It is acceptable
for an emergency mode, and it is exactly what B-MROVER does in normal operation — but it is a
different control feel and you should not discover that during an incident.

**Stage 2 gate**

- [x] Both driver channels driven correctly from the single controller
- [ ] Layer A: angle-commanding override, ≤ 200 ms, mode visible in `DbwStatus`
- [ ] **Layer B: demonstrated with the Teensy halted**
- [ ] Behavior of Layer B recorded in the validation report, including the effort-vs-angle note

> **Vehicle 2:** Layer A used for RC driving on the floor (2026-12-20); the switch time was not measured. **Layer B was not
> demonstrated with the Teensy halted**; a 2026-12-19 sweep ran with it alive, and going back to Layer A the car rolled backwards
> 4 times. [Validation report §2](validation-report.md#2-bring-up-stages-safetymd-6).

---

## 4.6 Gate to step 5

- [ ] Stage 0, 1, and 2 gates all passed and recorded
- [x] Toolchain versions pinned and written down (§4.2)
- [ ] Measured steering numbers meet the [numeric contract](../design/dbw.md#12-numeric-interface-contract)
- [ ] No motor has yet been driven with the vehicle on the ground — that is step 7, after the
      failsafe matrix has been run wheels-off in [step 6](06-bench-test.md)

> **Vehicle 2 (2026-12-21):** not passed in order. Stages 0–2 are open (above), the steering numbers meet the ≤ 1° steady-state
> row only, and the vehicle was driven on the ground on 2026-12-20 before the failsafe matrix. Toolchain: `teensy@6.0.0`,
> `micro_ros_arduino v2.0.8-humble`. Firmware on the vehicle `96db352`. [Validation report](validation-report.md).

---

**Next:** [5. Software & ROS 2 setup](05-software.md)
