# Board Specification

**The two boards of the full design, written so that someone can draw a schematic and lay out a
PCB without reading the build pages.** Today both are built on perfboard. The perfboard
procedure is in [step 3 §3.5.4](03-electrical.md#354-transferring-to-perfboard-three-boards-become-one).

> [!WARNING]
> **Status as of 2026-11-29**
>
> - Neither board has been powered on a vehicle.
> - The netlists below were read out of the two placement generators,
>   [`gen_relay_board_figure.py`](https://github.com/jrkwon/mrider/blob/main/scripts/gen_relay_board_figure.py)
>   and [`gen_signal_board_figure.py`](https://github.com/jrkwon/mrider/blob/main/scripts/gen_signal_board_figure.py).
>   The relay-driver board also has a hand-drawn [schematic](../images/relay-driver-board.svg),
>   and the two agree. **The signal board has no schematic**: this page is the first net-level
>   description of it.
> - Pin numbers are copied from the
>   [pin table in step 4](04-firmware.md#the-pin-assignment-the-one-table-that-must-be-frozen-before-an-iron-is-hot).
>   That table governs. If it changes, this page is wrong until it is updated.

---

## What is on a board, and what is not

| On a board | Off the boards, wired to them |
|---|---|
| Teensy 4.1 (socketed) | Motor driver (MDDS30) |
| Encoder pull-ups and filter capacitors | Four authority relays and the E-stop contactor |
| Relay coil driver: one MOSFET, four flyback diodes | E-stop button |
| E-stop sense divider | Both UBECs and the two 1000 µF capacitors |
| A connector for every cable | RC receiver and the Pololu signal MUX |
| | Steering potentiometer, both Hall latches (with their 100 nF capacitors), BNO085 |
| | Every fuse, the XT60 and the barrier block |

**No traction current and no traction-positive net reaches either board.** The largest current
on a board is the 600 mA of relay coil current on the relay-driver board. Trace width and
isolation distance are therefore ordinary logic-board questions.

The two boards sit in different enclosures: the relay-driver board in the power box beside the
relays, the signal board in the logic box. Two wires join them.

---

## Board 1 — relay-driver board

Switches the low side of all four relay coils from one Teensy pin, and divides the coil supply
down so the Teensy can see whether the E-stop is closed.

### Parts

| Ref | Part | Value | Note |
|---|---|---|---|
| Q1 | N-MOSFET, TO-220 | IRLZ44N | Logic-level. Pins G-D-S. No heatsink at 600 mA |
| R1 | Resistor | 10 kΩ | Gate pulldown, on the MOSFET side of R2, grounded next to Q1's source |
| R2 | Resistor | 100 Ω | Gate series |
| R3 | Resistor | 10 kΩ | Sense divider, upper |
| R4 | Resistor | 2.7 kΩ | Sense divider, lower |
| D1–D4 | Diode | 1N4007 | One per coil, cathode to +12 V |
| J1 `PWR` | 2-pin pluggable terminal, 5.08 mm | | +12 V, GND |
| J2 `TEENSY` | 2-pin pluggable terminal, 5.08 mm | | GATE, SENSE |
| J3–J6 `K1`–`K4` | 2-pin pluggable terminal, 5.08 mm | | Coil pin 86, coil pin 85 |

### Nets

| Net | Joins |
|---|---|
| `+12V_ESTOP` | J1.1 · J3.1, J4.1, J5.1, J6.1 (each relay's pin 86) · D1–D4 cathodes · R3 top |
| `DRAIN` | J3.2, J4.2, J5.2, J6.2 (each relay's pin 85) · D1–D4 anodes · Q1 drain |
| `GND` | J1.2 · Q1 source · R1 bottom · R4 bottom |
| `GATE_IN` | J2.1 · R2 left |
| `GATE` | R2 right · Q1 gate · R1 top |
| `SENSE` | R3 bottom · R4 top · J2.2 |

### Off-board connections

| Connector | Goes to | Carries |
|---|---|---|
| J1 `PWR` | +12 V from the E-stop button's second NC block; GND to the star point | 600 mA (four 80 Ω coils at 12 V) |
| J2 `TEENSY` | The signal board's `RELAY` terminal | Two signal wires. **No ground in this cable**, on purpose: each board has its own single ground wire to the star point |
| J3–J6 | One pair each to a relay socket's pins 86 and 85 | 150 mA each |

### Numbers

| | |
|---|---|
| Gate drive from the Teensy | 3.3 V |
| `SENSE` at 12.0 V supply | 2.56 V |
| `SENSE` at 14.6 V supply (charger voltage) | 3.11 V |
| `SENSE` with the E-stop pressed | 0 V |

The Teensy 4.1 is not 5 V tolerant. The divider is sized so that the highest voltage the logic
supply can reach stays under 3.3 V at the pin.

---

## Board 2 — signal board

Carries the Teensy and gives every cable a terminal.

### Parts

| Ref | Part | Value | Note |
|---|---|---|---|
| U1 | Teensy 4.1 | | In two 1 × 24 female headers, rows 15.24 mm (0.6 in) apart. `VUSB`–`VIN` trace cut |
| R1 | **Not fitted** | — | Was 4.7 kΩ, SCL to 3.3 V, for the AS5600 |
| R2 | **Not fitted** | — | Was 4.7 kΩ, SDA to 3.3 V, for the AS5600. **It must be absent**: it pulls the steering wiper toward 3.3 V. On a board that has it, cut it. A PCB keeps both footprints, so the AS5600 stays possible |
| R3 | Resistor | 10 kΩ | Pull-up, drive encoder A to 3.3 V |
| R4 | Resistor | 10 kΩ | Pull-up, drive encoder B to 3.3 V |
| C1 | Ceramic capacitor | 1 nF | Drive encoder A to GND |
| C2 | Ceramic capacitor | 1 nF | Drive encoder B to GND |
| R5 | Wire link | — | i-BUS series element. The FS-iA6B's i-BUS metered 3.3 V at the bench (2026-12), so no divider |
| R6 | Not fitted | — | i-BUS to GND, the lower leg of a divider that a 3.3 V receiver does not need. Keep both footprints: a different receiver is metered again, and one idling at 5 V takes R5/R6 as a divider |
| J1 `PWR` | 2-pin pluggable terminal, 5.08 mm | | +5 V, GND |
| J2 `RELAY` | 2-pin pluggable terminal, 5.08 mm | | GATE, SENSE |
| J3 `STRS` | 2-pin pluggable terminal, 5.08 mm | | WIPER, spare (labeled SDA, SCL on boards made before 2026-12-31) |
| J4 `STRP` | 2-pin pluggable terminal, 5.08 mm | | 3.3 V, GND |
| J5 `DRVS` | 2-pin pluggable terminal, 5.08 mm | | A, B |
| J6 `DRVP` | 2-pin pluggable terminal, 5.08 mm | | 3.3 V, GND |
| J7 `IMUS` | 2-pin pluggable terminal, 5.08 mm | | SDA1, SCL1 |
| J8 `IMUP` | 2-pin pluggable terminal, 5.08 mm | | 3.3 V, GND |
| J9 `IBUS` | 3-pin male header, 2.54 mm | | SIG, +5 (not connected), GND |
| J10 `PWM1` | 3-pin male header, 2.54 mm | | SIG, +5 (not connected), GND |
| J11 `PWM2` | 3-pin male header, 2.54 mm | | SIG, +5 (not connected), GND |

### Nets

| Net | Teensy pin | Joins |
|---|---|---|
| `+5V` | `Vin` | J1.1 |
| `+3V3` | `3V3` | R3, R4 (one end each) · J4.1 · J6.1 · J8.1 |
| `GND` | `GND` | J1.2 · J4.2 · J6.2 · J8.2 · C1, C2 (one end each) · R6 · J9.3 · J10.3 · J11.3 |
| `DRV_A` | 0 | J5.1 · R3 · C1 |
| `DRV_B` | 1 | J5.2 · R4 · C2 |
| `PWM_STEER` | 2 | J10.1 |
| `PWM_DRIVE` | 3 | J11.1 |
| `IBUS_RX` | 15 | R5 · R6 |
| `IBUS_IN` | — | J9.1 · R5 |
| `SCL1` | 16 | J7.2 |
| `SDA1` | 17 | J7.1 |
| `STEER_WIPER` | 18 | J3.1 · R2 footprint, not fitted |
| *(spare)* | 19 | J3.2 · R1 footprint, not fitted. The perfboard drawing leaves this way unwired |
| `ESTOP_SENSE` | 20 | J2.2 |
| `RELAY_GATE` | 21 | J2.1 |

The middle pin of J9, J10 and J11 is **deliberately not connected**. The receiver and the signal
MUX are powered from UBEC B, and this board from UBEC A. Joining the two 5 V rails through a
servo lead would undo the split that lets the RC override work with the Teensy unpowered.

`SDA1`/`SCL1` have no pull-ups on the board. Whether the BNO085 breakout carries its own has not
been checked as of 2026-11-29.

### Off-board connections

| Connector | Cable | Other end |
|---|---|---|
| J1 `PWR` | AWG 20 pair | UBEC A output. Nothing else is on UBEC A |
| J2 `RELAY` | Two signal wires, no ground | Relay-driver board J2 |
| J3 `STRS` + J4 `STRP` | Three wires, about 1 m, the wiper twisted with ground | Steering potentiometer at the front right kingpin: 3.3 V, GND, wiper |
| J5 `DRVS` + J6 `DRVP` | Four-core, about 1 m, AWG 22, each signal twisted with a ground | Hall latch bracket at the gearbox |
| J7 `IMUS` + J8 `IMUP` | Four-core | BNO085 on the mast |
| J9 `IBUS` | Servo lead | Receiver's i-BUS port |
| J10 `PWM1`, J11 `PWM2` | Servo leads | Pololu MUX master inputs for the steering and drive channels |
| One ground wire | AWG 20 | The star point at the motor driver |

---

## Decided

A PCB must keep these. Each one was decided for a reason recorded in the linked page.

- **Two boards, split by enclosure.**
- **The Teensy is socketed**, and the pin assignment is the one above.
- **Every off-board wire lands on a 5.08 mm pluggable 2-pin terminal**, except the three
  servo-style 3-pin headers.
- **The gate pulldown is on the MOSFET side of the series resistor**, and returns to ground next
  to the source, so a broken gate wire leaves the relays off.
- **The sense divider is on the relay-driver board**, so only a voltage under 3.3 V ever travels
  to the Teensy.
- **GATE and SENSE cross between boards without a ground conductor.**
- **Each board has exactly one ground wire to the star point** at the motor driver. No chassis
  ground.
- **Pull-ups and the 1 nF filters are at the Teensy end** of the sensor cables. The 100 nF
  supply capacitors are at each Hall latch, on the bracket, and are not on this board.
- **The +5 pin of each servo header is not connected.**

Reasons: [step 3 §3.5](03-electrical.md#35-signal-wiring) and
[safety.md §5](../design/safety.md#5-power-rail-isolation-and-brownout-protection).

## Open items

Nothing below is decided. A PCB layout needs an answer to each.

| Item | What is known |
|---|---|
| **Teensy footprint pin order** | The placement generator's pin order was typed from memory and is marked unverified. Take the footprint from PJRC's pinout card, not from this repository |
| **Undervoltage monitor** | [safety.md](../design/safety.md) requires the Teensy to monitor the logic battery through a divider into an analog pin. It has no pin in the pin table and no place on either board |
| **Which E-stop branch is sensed** | The divider is fed from the E-stop's second NC block, which feeds the relay coils. The contactor coil is on the first block. An open circuit in the contactor branch alone is not seen by `SENSE` |
| **Ground and 3.3 V continuity** | On the perfboard the two 3.3 V buses and the three ground groups are joined only through the socketed Teensy. A PCB can join them in copper. Not decided |
| **Wiper wire break** | A disconnected wiper leaves pin 18 floating and may not raise a fault. A resistor from pin 18 to a rail would make a break read at that rail, at the cost of a small error in every reading. Not designed and not tested as of 2026-12-31 ([safety.md §2, row 9](../design/safety.md#2-failsafe-matrix)) |
| **Connector keying** | Eight identical 2-pin terminals on the signal board and six on the relay-driver board can be cross-plugged. Swapping `PWR` with a signal terminal puts 5 V or 12 V on a 3.3 V pin |
| **Board outline and mounting** | Perfboard sizes are 80 × 80 mm and 50 × 80 mm with M3 corner holes. The enclosures are not designed, so no outline is fixed |
| **Decoupling, test points, input protection** | None on the perfboard. Not specified |
| **Layer count, copper weight, trace rules** | Not specified. Nothing on either board needs more than two layers and standard copper |
| **Whether more moves onto a PCB** | The UBECs, the 1000 µF capacitors and the signal MUX are separate modules today. Not decided |
| **Inter-box cable** | The GATE and SENSE pair between the two enclosures has no specified gauge or connector |

## Suggested for the PCB

These are proposals from this page's author, not decisions.

- Keyed or differently sized connectors for `PWR` on both boards, so power cannot land on a
  signal terminal.
- A footprint and a spare analog pin for the logic-battery undervoltage divider.
- Test points on `SENSE`, `GATE`, `+3V3` and each encoder channel.
- A second sense divider on the contactor coil branch, or one divider placed where it sees both.

---

## See also

- [Builder's Path](builders-path.md) — where the boards fit in the build
- [Step 3 — Electrical & Wiring](03-electrical.md) — the reasoning and the perfboard procedure
- [Step 4 — Firmware](04-firmware.md) — the pin table that governs
- [Relay-driver board schematic](../images/relay-driver-board.svg) ·
  [relay-driver placement](../images/relay-board-perfboard-layout.svg) ·
  [signal board placement](../images/signal-board-perfboard-layout.svg)
