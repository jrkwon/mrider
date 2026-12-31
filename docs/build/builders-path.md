# Builder's Path

**One page, in order, for someone building an MRider outside the Fall 2026 course.** It covers
the full design (E-stop, relay MUX, RC override, isolated logic battery), not the
[Light variant](../design/adr-light.md).

The eight build pages explain *why* each choice was made, and they are long. This page is the
route through them: what to buy, what to measure, what to print, what to solder, and in which
order. Every step links to the section that has the detail.

> [!WARNING]
> **Read this before you spend money (status as of 2026-11-29)**
>
> - **Nobody has finished this build.** Three vehicles were bought and torn down, and the parts
>   are on hand. The procedures in steps 2 to 8 are a draft that has not been run end to end.
> - **You can follow this page to the end of phase 8** from what is on `main`: a vehicle with
>   every sensor, board and harness fitted, that still drives on its stock controller.
> - **Phases 9 and 10 have code for vehicle 2 only** *(merged 2026-12-30)*: the firmware and
>   `mitt_hardware`. Its failsafe matrix was not completed. Read
>   [Vehicle 2: status and limits](vehicle2.md) first.
> - **Several printed parts have no model yet.** See [Parts you make](#parts-you-make).

---

## The route

| Phase | What you do | Detail | You are done when |
|---|---|---|---|
| 0 | Run the digital twin. No hardware needed, so do it while parts ship | [Running the Digital Twin](../run-the-twin.md) | Nav2 drives the simulated vehicle to a goal |
| 1 | Buy the vehicle and check it on arrival | [Phase 1](#phase-1-the-vehicle) | The five checks pass |
| 2 | Order every part that needs no measurement | [Phase 2](#phase-2-order-now) | Orders placed |
| 3 | Tear down and measure | [Phase 3](#phase-3-tear-down-and-measure) | The measurement table is full |
| 4 | Order and print what the measurements decide | [Phase 4](#phase-4-order-and-print-what-the-measurements-decide) | Fit gauge fits the hub |
| 5 | Prove the sensors on a breadboard | [Phase 5](#phase-5-sensors-on-the-bench) | Three bench sketches pass |
| 6 | Build the two boards | [Phase 6](#phase-6-the-two-boards) | Both boards pass their meter checks |
| 7 | Fit the mechanical parts | [Phase 7](#phase-7-mechanical) | Vehicle reassembles and still drives stock |
| 8 | Wire the vehicle | [Phase 8](#phase-8-wiring) | Relay MUX test passes; stock remote still drives |
| 9 | Firmware, Stages 0 to 2 | [Phase 9](#phase-9-firmware) | RC override works with the Teensy held in reset |
| 10 | ROS 2 on the laptop | [Phase 10](#phase-10-ros-2) | `real.launch.py` brings up both controllers |
| 11 | Failsafe tests and calibration, wheels off | [Phase 11](#phase-11-bench-test-and-calibration) | Every failsafe row passes |
| 12 | Manual drive on the floor | [Phase 12](#phase-12-manual-drive) | E-stop works under motion |
| 13 | Mapping and Nav2 | [Phase 13](#phase-13-autonomy) | The vehicle reaches a Nav2 goal |

**No phase from 9 onward starts until the one before it has passed.** That is the staged
bring-up in [safety.md §6](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first):
bench before vehicle, wheels off before wheels on, walking pace before anything faster.

---

## Phase 1 — the vehicle

Everything else is sized from this one purchase, so buy it first and alone.

**What was bought:** a 12 V single-seat ride-on sold as a "Land Rover Defender" with a parent
remote, 98 × 56 × 47 cm, about 11 kg, from Coupang product 9597329401 (₩229,000). The listing
names no maker.

**What is inside it** (vehicle #1): stock controller `JR1630RX-12V`, two `RS 390` rear motors on
sealed gearboxes with a six-lobe plastic output hub, a 12 V 4.5 Ah sealed lead-acid pack, a
10 A self-resetting protector, and a steering gearmotor.

A different ride-on can work, and it changes the parts in phase 4. Check these on arrival,
before ordering anything that depends on them:

| Check | Why it matters |
|---|---|
| 12 V system, two rear motors, single seat | A two-seater on a higher-voltage system is outside the design |
| A steering gearmotor is already fitted | The design reuses it. Without one you must add an actuator, which this page does not cover |
| Pack, drive motors and controller join on connectors | The three taps are then unplugs, and the vehicle can go back to stock |
| The drive hub stands about 10 mm clear of the gearbox, with at least 8 mm to the wheel | Room for the encoder magnet ring |
| The front right kingpin turns on the steering axis, with clear space above it | Room for the steering angle sensor |

Detail: [vehicle.md](../design/vehicle.md) and [step 2 §2.1](02-mechanical.md#21-before-you-take-anything-apart).

---

## Phase 2 — order now

These parts depend on no measurement. Quantities are for **one** vehicle. Prices are what the
project paid in Korea in fall 2026, VAT included, and are there for scale only. The `#` is the
line number used in the [BOM](../design/bom.md) and the [Order Log](../order-log.md).

### Control and drive

| # | Part | Qty | Paid | Must be |
|---|---|---|---|---|
| 2 | Teensy 4.1 | 1 | ₩74,250 | A Teensy 4.1. No ESP32 or AVR substitute |
| 3 | Cytron SmartDriveDuo-30 (MDDS30) | 1 | ₩143,440 | Two channels, R/C pulse input, stops on signal loss. Never a bare H-bridge |
| 6a | TI DRV5013 Hall **latch**, TO-92 (`DRV5013BCELPEM`) | 2 | ₩860 each | A bipolar latch. Switches such as A3144 are wrong |
| 6b | Ø5 × 2 mm neodymium disc, **axially** magnetized | 18 | ₩100 each | Axial, not diametric |
| 15 | Logitech F710-class gamepad | 1 | ₩66,680 | Has a deadman-capable shoulder button |

### Safety and authority

| # | Part | Qty | Paid | Must be |
|---|---|---|---|---|
| 7 | 5-pin SPDT automotive relay with socket, 12 V coil | 4 | ₩57,300 for the set | Rated well above 30 A DC |
| 7 | IRLZ44N MOSFET, 1N4007 diodes, resistor kit | 1 + 4 | (in the set) | Logic-level MOSFET. An IRF520 will not switch at 3.3 V |
| 8a | 4-pin SPST-NO automotive relay, 40 A, 12 V coil | 1 | ₩11,000 | Continuous-duty coil |
| 8b | Ø22 E-stop button, push-lock turn-reset, two NC contact blocks | 1 | ₩11,924 | Two separate NC blocks. It switches coil current only |
| 9 | Pololu 4-channel RC servo multiplexer (#2806) | 1 | ₩31,680 | A hardware MUX. Not optional |
| 10 | FlySky FS-i6 transmitter with **FS-iA6B** receiver | 1 | ₩139,160 | The iA6B, which has an i-BUS port. Check local radio rules |

### Power

| # | Part | Qty | Paid | Must be |
|---|---|---|---|---|
| 11a | LiFePO₄ logic battery, 12.8 V 6 Ah, with its 14.6 V charger | 1 | ₩66,000 | Has a BMS. Never a bare LiPo |
| 11b | 5 V 3 A UBEC (fixed output buck) | 2 | ₩11,760 each | Input range covers 14.6 V. One feeds the Teensy only, the other the receiver and MUX |
| 11c | 1000 µF 25 V electrolytic | 2 | — | 25 V, not 16 V |
| 12 | 25 A and 5 A regular ATO fuses with inline holders | 1 + 1 | — | Regular ATO, not Mini |
| 12 | XT60 pair | 1 | — | |
| 12 | AWG 14 silicone wire, red and black | 3 m each | — | Copper, not copper-clad aluminum |
| 12 | AWG 20 and AWG 22 hookup wire | — | — | Signal wire is never red or black |
| 12d | 4-way barrier terminal block, 30 A, M4 | 1 | ₩2,420 | |

### Board parts

| # | Part | Qty |
|---|---|---|
| 12b | Perfboard 80 × 80 mm and 50 × 80 mm, 2.54 mm pitch (or the PCBs, see [Board Specification](boards.md)) | 1 each |
| 12b | Pluggable 2-pin terminal block, 5.08 mm | 14 |
| 12b | 1 × 40 female header and 1 × 40 male header, 2.54 mm | 2 + 1 |
| 12b | 1 nF and 100 nF ceramic capacitors | 2 + 2 |
| 12b | Solderless breadboards and jumpers, for phase 5 only | 3 |

### Perception

| # | Part | Qty | Paid |
|---|---|---|---|
| 16 | 2D LiDAR: SLAMTEC RPLIDAR A1M8-R6 (360°, 12 m) | 1 | ₩129,800 *(listed, not bought: see below)* |
| 17 | USB camera, UVC, 1080p, 120° fixed focus, MJPEG at 30 fps | 1 | ₩24,800 |
| 18 | BNO085 IMU breakout | 1 | ₩45,980 |

The perception parts are not needed until phase 10. Order them later if money is tight.

**The LiDAR is a purchase for you.** The course did not buy one, because the lab already held
three, so the [Order Log](../order-log.md) has no price for it. Prices below were read from the
vendor pages on 2026-11-29 and are listings, not receipts.

| Option | Listed price | What it costs you besides money |
|---|---|---|
| **RPLIDAR A1M8-R6** — recommended | ₩129,800 VAT included (₩118,000 before VAT), [DeviceMart 1149202](https://www.devicemart.co.kr/goods/view?no=1149202) | Nothing. `real.launch.py`, the twin's sensor model and the SLAM range limit are all written for this part: `ros-humble-rplidar-ros` from apt, 115200 baud |
| RPLIDAR C1 (360°, 12 m, IP54) | ₩90,000 on [DeviceMart's SLAMTEC page](https://www.devicemart.co.kr/goods/brand?code=1165); whether that includes VAT was not confirmed | It talks at 460800 baud, and `real.launch.py` sets 115200 in the file. You would start the LiDAR yourself with `lidar:=false`. Whether the apt driver release supports the C1 was not confirmed as of 2026-11-29 |
| LDROBOT LD19 (360°, 12 m) | ₩118,000 before VAT, [VCTEC](https://vctec.co.kr/product/ld19-360%EB%8F%84-%EB%A0%88%EC%9D%B4%EC%A0%80-%EC%8A%A4%EC%BA%94-%EA%B1%B0%EB%A6%AC-%EC%B8%A1%EC%A0%95-%EB%9D%BC%EC%9D%B4%EB%8B%A4-%EC%84%BC%EC%84%9C-%ED%82%A4%ED%8A%B8-12m-ld19-dtof-lidar-ld19-360-degree-l/21311/), shown sold out | A different driver, built from source, and `lidar:=false` as above. No saving over the A1M8 |

Any 360° scanner with about 12 m of range and 10 Hz fits the design. Whatever you choose must
publish `sensor_msgs/LaserScan` on `/scan` with frame `laser_link`, because the twin does and the
SLAM and Nav2 configuration expect it. The A1M8 is recommended only because it needs no change
anywhere else.

### Print stock and structure

| # | Part | Qty |
|---|---|---|
| 14 | PETG filament (not PLA), one roll yellow for the E-stop plate | 1 kg |
| 14 | M3 heat-set inserts | ~20 |
| 6d | M3 × 8 grub screws, flat point | 3 |
| 6d | Thin cyanoacrylate and isopropyl alcohol for the magnets; blue threadlocker for the M5 mast bolts | — |
| 14b | 2020 T-slot extrusion, 700 mm and 600 mm | 1 each |
| 14b | 2020 corner brackets, M5 T-nuts, M5 × 10 and M5 × 20 bolts | 8 + ~30 |
| 14b | 12 mm birch plywood, at least 320 × 215 mm | 1 |

**Slow items.** In Korea the E-stop button took 19 days and the gamepad 21. The Pololu MUX was
rationed at its source. Order these three on day one.

**Where the project bought them, and why some parts are not interchangeable:**
[step 1](01-bom-sourcing.md) and the [Order Log](../order-log.md). The Order Log names the vendor
and the listing for every line, all of them in Korea, so a builder there can order the same parts.
Elsewhere, pick a local part that meets the *Must be* column.

### Tools

Soldering iron, multimeter with continuity and a 20 A range, bench supply with an adjustable
current limit, ratcheting crimper, calipers, digital angle gauge, hacksaw and miter box, jigsaw,
drill, M3 tap with a 2.5 mm drill, a 3D printer, and
[OpenSCAD](https://openscad.org/) for the two models.

---

## Phase 3 — tear down and measure

Disconnect the battery first, at the pack's own keyed connector. Never cut or splice the pack's
leads. Photograph every connector before you unplug it.
Procedure: [step 2 §2.2](02-mechanical.md#22-teardown).

Fill this table. The reference column is vehicle #1. Your vehicle may differ, and each row says
what the number decides.

| Measure | Vehicle #1 | Yours | Decides |
|---|---|---|---|
| Steering motor connector: type, pitch, wire colors | 2-pin pin-and-socket, 3.0 mm pitch; brown −, blue + | | The steering tap connector (phase 4) |
| Drive motor connector: type, blade size | 2-pin, 6.3 × 0.8 mm blades keyed 90° | | The drive tap terminals |
| Battery connector | Same 6.3 mm blade family as the drive connector | | The power tap terminals |
| Which polarity steers left | — (not recorded on #1) | | Wiring of relays K1 and K2 |
| Top of the front right kingpin: shape and size | M8 hex head, 13.3 mm across flats | | The coupler for the steering potentiometer |
| Clear height above it, and where a bracket can bolt to the chassis | 100 mm clear; bracket points not recorded | | The bracket for the steering potentiometer |
| Steering travel at the kingpin, lock to lock | — (not measured on #1; about 36° on vehicle 2) | | The potentiometer's travel must be well above it |
| Drive hub, across two opposite crests, at three places, take the largest | 62.82 mm | | `HUB_D` in the carrier model |
| Gearbox nose diameter and bare length | — (not measured on #1) | | The Hall sensor bracket |
| Battery bay opening | 370 × 210 mm, 130 mm deep | | The lid |
| Seat screw spacing | 300 mm | | The mast base |
| Wheelbase, track width, wheel radius | 0.533 m, 0.435 m, 0.101 m | | The robot model (phase 10) |

The printable version of this table, with every blank on one sheet, is the
[measurement sheet](index.md#one-sheet-to-carry-with-you).

---

## Phase 4 — order and print what the measurements decide

| From phase 3 | Now do |
|---|---|
| Steering connector | Buy the mating pair. Vehicle #1: Molex Micro-Fit 3.0 `43645-0200` and `43640-0200` with crimps `43030-0001` and `43031-0001` |
| Drive and battery connectors | Buy uninsulated 6.3 mm (`.250`) receptacles and tabs for AWG 14, four of each |
| Hub diameter | Set `HUB_D` in `cad/drive_encoder_carrier.scad`, print `PART="gauge"`, and fit it to the hub. Adjust and reprint the gauge until it slides on by hand. Only then print `PART="ring"` |
| Steering travel | Buy the steering potentiometer (#5): **single-turn, linear, three wires, runs from 3.3 V**, travel well above your lock-to-lock travel. Buy a spare. The exact part vehicle 2 used is not recorded *(as of 2026-12-31)*. [What to look for](01-bom-sourcing.md#13-two-parts-you-must-not-order-blind) |
| Kingpin and the potentiometer in hand | **Design** and print its bracket and coupler (#13). There is no model; the requirements are in [step 2 §2.5](02-mechanical.md#25-mount-the-absolute-angle-sensor) |
| Bay opening | Cut the plywood lid. Vehicle #1: 320 × 215 mm |

Print settings for the encoder models: PETG, 0.2 mm layers, 4 perimeters, 40% infill, no supports.

---

## Phase 5 — sensors on the bench

Prove each sensor on a breadboard before anything is soldered. A fault found here costs a jumper
wire. Procedure: [step 3 §3.5.3](03-electrical.md#353-build-the-circuit-twice-and-not-for-the-reason-it-sounds-like).

1. **Cut the `VUSB`–`VIN` trace on the Teensy** and label the board. After the cut, USB programs
   the Teensy but does not power it, so the laptop and the logic battery can never back-feed each
   other.
2. Put 3.3 V on the breadboard rail from the Teensy's 3V3 pin. Meter it.
3. Wire both Hall latches. Each output must snap between 0 and 3.3 V as a magnet pole passes,
   and stay there.
4. Wire the steering potentiometer: 3.3 V, GND, and its wiper to **pin 18**. No pull-up resistor.
5. Install [PlatformIO](https://platformio.org/) and run the two sketches in
   [`firmware/bench`](https://github.com/jrkwon/mrider/tree/main/firmware/bench):

```bash
pip install --user platformio
cd firmware/bench
pio run -e pot_check  -t upload -t monitor   # about 0 to 4095 end to end, no jump
pio run -e quad_count -t upload -t monitor   # 36 counts per turn, sign follows direction
```

6. With `pot_check` running, **pull the wiper wire off and write down what it reads**, at several
   positions. A steady value in the middle of the range means the firmware cannot tell a broken wire
   from an angle. Nobody has tested this *(as of 2026-12-31)*; settle it before phase 9 closes the
   steering loop ([safety.md §2, row 9](../design/safety.md#2-failsafe-matrix)).

**Do not flash `i2c_scan`, `as5600_check`, `imu_check` or `pwm_effort_check` with the potentiometer
connected.** They drive pin 18.

---

## Phase 6 — the two boards

There are two boards, one per enclosure. Neither carries motor current.

| Board | Lives in | Holds |
|---|---|---|
| **Relay-driver board** | Power box | One MOSFET that switches all four relay coils, four flyback diodes, the E-stop sense divider |
| **Signal board** | Logic box | The Teensy in sockets, pull-ups, two filter capacitors, and a terminal for every cable |

The [Board Specification](boards.md) has the parts, the netlist and the connector pinout for
both. Build them on perfboard from the placement drawings, or lay out a PCB from the netlist.

Build the relay-driver board first, and meter it at each stage:

1. Ground bus and the 10 kΩ pulldown only. Gate pad to ground reads 10 kΩ.
2. MOSFET, 100 Ω and the four diodes. Every diode band faces the +12 V bus.
3. Terminals and coils. Put 3.3 V from a bench supply on the gate: four relays click.
4. The sense divider last. With 12 V on the board its output reads about 2.6 V. Confirm this
   **before** the wire goes anywhere near the Teensy, which is damaged above 3.3 V.

Then the signal board: sockets first with the Teensy holding them square, then the three bus
wires, then the passives, then the terminals. With the Teensy removed, 3.3 V to ground and 5 V to
ground must both read open.

Perfboard procedure: [step 3 §3.5.4](03-electrical.md#354-transferring-to-perfboard-three-boards-become-one).

---

## Phase 7 — mechanical

Work on the vehicle with the battery disconnected. Procedure: [step 2](02-mechanical.md).

The steering motor is the one the vehicle came with, so nothing is mounted for it
([§2.4](02-mechanical.md#24-the-steering-actuator-is-the-one-already-fitted)).

1. **Drive encoder ring.** Press 18 magnets into the printed carrier, alternating poles, starting
   at the index groove. One drop of thin cyanoacrylate each. Tap the three M3 holes, slide the
   ring onto the hub, and tighten the grub screws in rotation so that they seat on lobe crests. Turn the wheel one revolution: the
   gap to the gearbox must not visibly change. [§2.6](02-mechanical.md#26-mount-the-drive-shaft-encoder)
2. **Hall sensor bracket.** Hold both latches 6.80 mm apart, facing the ring, on the fixed gearbox
   nose. Solder a 100 nF capacitor across each latch's supply pins at the sensor. *This bracket
   has no model yet.*
3. **Steering potentiometer.** Fix its body to the chassis with the bracket, on the axis of the
   **front right** kingpin, and join its shaft to the top of the kingpin with the coupler. Straight
   ahead should read near 2048, and both locks between 40 and 4055. *The bracket and the coupler
   have no model yet, and vehicle 2's are temporary.*
   [§2.5](02-mechanical.md#25-mount-the-absolute-angle-sensor)
4. **Wires.** Strain-relieve the potentiometer's three wires so that a pull never reaches the
   joints. A wiper wire that comes off may not raise a fault.
5. **Lid.** Cut the plywood to the bay opening with a vent opening over the stock controller.
   [§2.7.3](02-mechanical.md#273-the-lid)
6. **Mast.** Cut the extrusion: post 500 mm and boom 150 mm from the 700, rail 165 mm and two
   stubs of 125 mm from the 600. Assemble on the lid. [§2.7.2](02-mechanical.md#272-the-layout-and-the-cut-plan)
7. **Sensors and boxes.** Mount the LiDAR, camera and IMU on the mast, and the power box and
   logic box on the lid. *The mounts and both enclosures have no model yet.*
8. **Reversibility check.** Reassemble. The vehicle must still drive on its stock remote.
   [§2.8](02-mechanical.md#28-confirm-reversibility)

---

## Phase 8 — wiring

Procedure: [step 3](03-electrical.md). The whole vehicle on one drawing:
[system overview](index.md#the-whole-vehicle-on-one-page).

**Two rails that never share a positive.** The stock pack drives the motors. The LiFePO₄ pack
drives the logic. They meet at one ground point, at the motor driver.

**The stock pack stays chargeable in place.** It is charged through the vehicle's external charge
port with the vehicle's own charger, and that must still work with everything below installed. So
**nothing is spliced onto the pack's leads**: every traction load hangs off the barrier block, and
the charge port and the plug's approach stay clear.
Rules and open questions: [vehicle.md §3.1.2](../design/vehicle.md#312-charging-the-traction-pack-and-keeping-it-chargeable).

Wire in this order:

1. **Traction adapter lead**, built on the bench as one piece:
   pack `+` → 25 A fuse → XT60 → contactor (pin 30 to 87) → barrier block.
   Pack `−` → XT60 → barrier block, with no fuse and no switch.
   From the barrier block, one pair goes to the stock controller and one to the driver's `B+`/`B−`.
2. **E-stop.** Logic 12 V → NC block 1 → contactor coil. Logic 12 V → NC block 2 → the
   relay-driver board's `PWR` terminal. Pressing the button drops the contactor and all four
   relays together. [§3.4](03-electrical.md#34-wire-the-e-stop-and-mux-first)
3. **Relay MUX.** Wire by the numbers molded on each relay:

    | Relay | 30 (common) | 87a (rest = STOCK) | 87 (energized = DBW) |
    |---|---|---|---|
    | K1 | Steering motor A | Stock controller steering A | Driver M1 A |
    | K2 | Steering motor B | Stock controller steering B | Driver M1 B |
    | K3 | Drive motors A | Stock controller drive A | Driver M2 A |
    | K4 | Drive motors B | Stock controller drive B | Driver M2 B |

    With no power on any coil, the stock controller is connected to the motors. That is the
    default the whole safety case rests on.
4. **Logic rail.** LiFePO₄ `+` → 5 A fuse → UBEC A (Teensy only), UBEC B (receiver and signal
   MUX), and 12 V to the coils. One 1000 µF capacitor across each UBEC input.
5. **Signal chain.** Teensy PWM → Pololu MUX master inputs. Receiver CH1 and CH2 → MUX slave
   inputs. Receiver CH5 → MUX select. MUX outputs → driver `RC1` (steering) and `RC2` (drive),
   signal and ground only. [§3.5.1](03-electrical.md#351-hardware-rc-signal-mux-wire-this-it-is-not-optional)
6. **Driver DIP switches:** SW1-2 = 00, SW3-4 = 11, SW5 = 0, SW6 = 0, SW7-8 = 10. SW6 = 0 is the
   one that stops the motors when the signal is lost.
7. **Sensor cables.** Four wires to the Hall bracket and three to the steering potentiometer, each
   about 1 m, kept away from the motor leads. The wiper goes to the terminal that reaches pin 18.

Then test, in this order:

| Test | Pass | Detail |
|---|---|---|
| Continuity, battery disconnected | Traction `+` to logic `+` reads open. Relays at rest connect the stock controller to the motors | [§3.6](03-electrical.md#36-continuity-and-isolation-checks-before-any-power) |
| Relay MUX on a current-limited supply | Rest is STOCK. Energize gives DBW. Logic loss gives STOCK. E-stop cuts traction. Ten cycles with no chatter | [§3.7](03-electrical.md#37-relay-mux-bench-test-procedure) |
| First traction power-on, wheels off the ground | The stock remote drives the vehicle normally | [§3.8](03-electrical.md#38-first-power-on-of-the-traction-rail) |
| Charge-path check, vehicle safed, XT60 unplugged | With the stock charger on the external port, the pack-side XT60 reading rises | [vehicle.md §3.1.2](../design/vehicle.md#312-charging-the-traction-pack-and-keeping-it-chargeable) |

**This is as far as `main` takes you today.** The vehicle is fully fitted and still drives stock.

---

## Phase 9 — firmware

**Not on `main`.** See [What is missing](#what-is-missing). What the firmware must do, and how
each stage is tested, is specified in [step 4](04-firmware.md) and
[dbw.md](../design/dbw.md).

| Stage | Setup | Pass |
|---|---|---|
| 0 | Teensy and sensors, no motor | `/mitt/dbw/status` at ≥ 50 Hz for 30 minutes with no dropout. After zeroing, each pulled potentiometer wire raises a fault that stays ([the test](04-firmware.md#43-stage-0-teensy-alone-no-motor-wired)) |
| 1 | Steering motor on a current-limited supply | Holds an angle within 1°. Resetting the Teensy stops the motor. A deliberate hang stops the motor through the watchdog |
| 2 | Both motors, wheels off | The transmitter takes over within 200 ms. With the Teensy held in reset, the transmitter still drives through the hardware MUX |

---

## Phase 10 — ROS 2

Host: Ubuntu 22.04, ROS 2 Humble, Gazebo Harmonic. The package list that is known to work is in
[Environment Setup](../course/environment.md). Procedure: [step 5](05-software.md).

1. Build the workspace and the micro-ROS agent (the agent is built from source).
2. Write udev rules so the Teensy is `/dev/mitt_dbw` and the LiDAR is `/dev/mitt_lidar`.
3. Put your measured wheelbase, track, wheel radius and turning radius in
   [`vehicle88.yaml`](https://github.com/jrkwon/mrider/blob/main/ros2_ws/src/mitt_description/config/vehicles/vehicle88.yaml).
4. Bring up:

```bash
MITT_VEHICLE=88 source ros2_ws/setup_env.sh    # every terminal: ROS domain 98
ros2 launch mitt_bringup real.launch.py vehicle:=88
ros2 control list_controllers        # both controllers active
ros2 topic hz /mitt/dbw/status       # >= 50 Hz
```

**Your vehicle is number 88.** Vehicles 1 to 3 are the course vehicles, and 0 is the unmeasured
estimates the twin runs on. The number selects your overlay file and your ROS domain, and the
firmware must be built for the same number
([software.md §3.4](../design/software.md#34-ros-domain-one-per-vehicle)).

`mitt_hardware` is on `main` since 2026-12-30. `real.launch.py` refuses to start until
`config/calibration/odom.yaml` names your vehicle (the one on `main` is vehicle 2's), and with
`ROS_LOCALHOST_ONLY=1`: run `export ROS_LOCALHOST_ONLY=0` after `setup_env.sh`.

---

## Phase 11 — bench test and calibration

Wheels off the ground, a second person on the E-stop. Procedure: [step 6](06-bench-test.md).

1. Run every row of the failsafe matrix. E-stop with the laptop off must cut traction ten times
   out of ten.
2. Calibrate: steering zero and scale, meters per encoder count, camera intrinsics, sensor
   positions, IMU. Each result is a dated file ([calibration.md §7](../design/calibration.md#7-calibration-artifact-index)).

---

## Phase 12 — manual drive

On the floor, at walking pace, with three people: operator on the transmitter, spotter on the
E-stop, engineer at the laptop. Procedure: [step 7](07-manual-drive.md).

1. Transmitter only.
2. E-stop under motion, at least three times.
3. Gamepad through ROS 2: `ros2 launch mitt_control teleop.launch.py use_sim_time:=false`.
4. Take authority back with the transmitter while the laptop is commanding.

---

## Phase 13 — autonomy

Procedure: [step 8](08-autonomous.md). Pass `use_sim_time:=false` to every launch on the vehicle.

```bash
ros2 launch mitt_navigation slam.launch.py use_sim_time:=false           # drive a loop, save the map
ros2 launch mitt_navigation localization.launch.py use_sim_time:=false map:=/abs/path/map.yaml
# set the 2D Pose Estimate in RViz BEFORE starting Nav2
ros2 launch mitt_navigation nav2.launch.py vehicle:=88 use_sim_time:=false
```

These launches and their parameters have been run in the twin only.

---

## Parts you make

| Part | Model | Status as of 2026-11-29 |
|---|---|---|
| Drive encoder magnet carrier | [`cad/drive_encoder_carrier.scad`](https://github.com/jrkwon/mrider/blob/main/cad/drive_encoder_carrier.scad), `PART="ring"` | An earlier bore was printed and fitted on vehicle #1. No STL is committed: render it from the source |
| Carrier fit gauge | Same file, `PART="gauge"` | Same |
| Steering potentiometer bracket and coupler | **None** *(2026-12-31)* | [Requirements only](02-mechanical.md#25-mount-the-absolute-angle-sensor). Vehicle 2's are temporary and their files are not in the repository |
| Hall sensor bracket | **None** | Requirements only: clamps the gearbox nose, two TO-92 latches at 6.80 mm centers. [Drawing](../images/drive-encoder-bracket-mount.svg) |
| Lid | **None**, [drawing](../images/lid-design.svg) | Vent opening and hole positions are not dimensioned |
| Mast | **None**, [drawing](../images/sensor-mast-layout.svg) | Cut lengths are in [§2.7.2](02-mechanical.md#272-the-layout-and-the-cut-plan) |
| Mast pillars, LiDAR cap, camera mount | **None** | Not designed |
| Power box, logic box, driver guard | **None** | Not designed |
| Relay-driver board, signal board | Netlist in the [Board Specification](boards.md) | Perfboard placement drawn. No PCB layout |

---

## What is missing

Stated as of 2026-11-29, against `main`. The first two rows were updated on 2026-12-30, and the
steering potentiometer row was added on 2026-12-31.

| Missing | Blocks | Where it will come from |
|---|---|---|
| **Vehicle firmware for your vehicle**: steering position loop, drive output, i-BUS decode, safety state machine, watchdog, micro-ROS node, IMU publisher | Phase 9 onward | `firmware/mitt_dbw` builds for [vehicle 2 only](vehicle2.md). Measure your constants and add your vehicle to `vehicle_config.h`: [what to measure and where it goes](04-firmware.md#what-each-vehicle-measures). The specification is [step 4](04-firmware.md) and [dbw.md §10](../design/dbw.md) |
| **`mitt_hardware`**: the `ros2_control` hardware interface that turns `DbwStatus` into joint states and joint commands into `DbwCommand` | Phase 10 onward | On `main`, run on vehicle 2 only |
| **Steering potentiometer**: the exact part, a CAD model of its mount, and a test of what a disconnected wiper reads | Phases 4, 7 and 9 | You choose the part, design the mount and run the test. Commit all three |
| **Printed part models** listed above as *None* | Phase 7 | Not started |
| **udev rules file, calibration files** | Phases 10 and 11 | You write them; templates are in [step 5 §5.6](05-software.md#56-stable-device-names) and [calibration.md](../design/calibration.md) |
| **Behavior cloning code** | The last part of step 8 | Phase 2 of the project, in a different repository |

**The message interface is fixed and on `main`**, so your own firmware can be written
against it: [`mitt_msgs/msg/DbwCommand.msg`](https://github.com/jrkwon/mrider/blob/main/ros2_ws/src/mitt_msgs/msg/DbwCommand.msg)
and [`DbwStatus.msg`](https://github.com/jrkwon/mrider/blob/main/ros2_ws/src/mitt_msgs/msg/DbwStatus.msg).

---

## Where the detailed pages still disagree

The build pages were written over several months while the design moved. The disagreements that
would have sent a builder the wrong way were corrected on 2026-11-29: the steering sections of
steps 1 and 2, the package list in step 5, the joystick command in step 7, and the power diagram
in architecture.md. These remain open, because the pages do not say which side is current:

| Where | The two readings |
|---|---|
| [Step 2 §2.7](02-mechanical.md#27-mount-the-sensor-mast-and-compute), mast pillars | Four pillars on four spare battery bosses, or two |
| Step 2 §2.7, base rail | Bolted to the lid through its bottom slot, or its slot facing up |
| Step 2 §2.7 and [sensors.md](../design/sensors.md), camera height | About 380 to 390 mm, or about 550 mm |
| [Step 1](01-bom-sourcing.md), carrier grub screws | Threadlocker on them, or none |
| [safety.md](../design/safety.md) and [dbw.md](../design/dbw.md), in places | "DPDT relay" and a steering-motor encoder. The build uses four SPDT relays, and the stock steering motor has no encoder |
| Step 1 and step 3, motor current | A driver current limit of 20 or 30 A. The MDDS30 has no settable limit, so branch fusing is still an open question |

---

## See also

- [Build Guide overview](index.md) — the eight steps and the system drawing
- [Board Specification](boards.md) — the two boards, ready for a PCB layout
- [Design overview](../design/overview.md) — why the design is what it is
- [Light variant](../design/adr-light.md) — the smaller build, without the hardware safety layers
