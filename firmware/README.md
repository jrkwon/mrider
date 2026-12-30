# Firmware

## What is here, and what is not

| Folder | What it is |
|---|---|
| `mitt_dbw/` | The vehicle firmware, **for vehicle 2 only** |
| `bench/` | Bench sketches, one per environment |

> [!CAUTION]
> **`mitt_dbw` is for vehicle 2 only. Read this before you flash it.**
>
> - **Not through the safety bring-up.** The team's validation report says "**No stage was passed in
>   order**". Most rows of the failsafe matrix, the laptop-off E-stop, and the hardware override with
>   the Teensy halted were not tested.
> - **No stock mode.** Vehicle 2's stock ECU was destroyed on 2026-12-13. When the relays drop to
>   STOCK, the motors are left unpowered and the car coasts.
> - **Placeholder constants.** The build prints "vehicle 2 constants are PLACEHOLDERS". The warning
>   and the team's documents do not agree on every constant.
> - **The 0.25 m/s speed cap is not in this firmware**, which allows 1.0 m/s forward. A laptop script
>   sets the cap at run time, and the car has run without it more than once.
> - **A software `ESTOP` leaves the relays in DBW.** To disconnect the motors, press the E-stop or put
>   SwC in KILL.
>
> Details and sources: [Vehicle 2: status and limits](../docs/build/vehicle2.md).

## The vehicle firmware, `mitt_dbw`

Merged on 2026-12-30 from Team 2's fork. It closes the steering and drive loops, reads the RC
receiver, runs the safety state machine and speaks micro-ROS. The version demonstrated on
2026-12-21 is commit `96db352`.

```bash
cd firmware/mitt_dbw
./test/host/run_host_tests.sh        # decision code on the PC, g++ only
./scripts/build_microros_lib.sh      # needs Docker; first time, and after any mitt_msgs change
pio run -e mitt_dbw_v2               # build; add "-t upload" to flash
```

Wheels off the ground for the first arm after every flash. CI builds `bench/` only, so run these
yourself after a change. The team's guides are in Korean:
[setup](../docs/02_guide/01_firmware/04_setup_guide.md),
[code structure](../docs/01_development/01_firmware/06_firmware_code_structure.md).

## The bench sketches, `bench`

**Three sketches came first.** They cover steps 3, 4 and 5 of the five-step bench order in
[`03-electrical.md §3.5.3`](../docs/build/03-electrical.md#353-build-the-circuit-twice-and-not-for-the-reason-it-sounds-like),
and nothing beyond it.

| Step | Environment | Proves |
|---|---|---|
| 1 | *(no code)* | 3.3 V on the rail. A meter, so a jumper fault cannot be blamed on software |
| 2 | *(no code)* | each Hall latch snaps 0 ↔ 3.3 V and **stays**. A meter and a magnet |
| 3 | `i2c_scan` | `0x36` answers, **and nothing else does** — the design is one device per bus |
| 4 | `as5600_check` | air gap set by AGC, and **no wrap** over the full mechanical travel |
| 5 | `quad_count` | counts rise one way and fall the other — the first proof of the half-pitch offset |

Team 2 added seven more environments for Stages 0–3, among them `pot_check` for the steering
potentiometer and `tune_bench` for the loops. `bench/platformio.ini` says what each one does. **Some
of them drive the motors.**

> *This README exists because the build pages referred to "a scan sketch" and "the decoder" as
> though they were on the shelf, and until 2026-11-07 there was no `firmware/` directory at
> all. A procedure that names a tool nobody has written is a procedure nobody can follow.*

## Running one

[PlatformIO](https://platformio.org/), as [`04-firmware.md §4.2`](../docs/build/04-firmware.md#42-toolchain-setup)
specifies:

```bash
pip install --user platformio
cd firmware/bench
pio run -e i2c_scan     -t upload -t monitor      # step 3
pio run -e as5600_check -t upload -t monitor      # step 4
pio run -e quad_count   -t upload -t monitor      # step 5
```

Each environment builds **exactly one** source file. There is no shared state between them, so
no sketch can mask another's fault — which is the same reason the five steps are separate steps.

## Pins come from one table and are not repeated here

[`04-firmware.md` § the pin assignment](../docs/build/04-firmware.md#the-pin-assignment-the-one-table-that-must-be-frozen-before-an-iron-is-hot)
is the only place pin numbers are decided. The sketches use `18/19` for I²C because the Teensy
4.1's `Wire` fixes them, and `0/1` for the encoder because that table chose them. **If you change
a pin, change it there first** — the bench layout and the soldered signal board both read from
that table, and if any of the three disagreed the bench would prove nothing about the board.

## Two numbers in this code that came from somewhere

Both are the kind that are easy to type wrong and impossible to notice:

- **AGC mid-scale is ≈ 64, not 128.** The AS5600's AGC spans `0–255` at 5 V but `0–128` at
  3.3 V, and the Teensy 4.1 is a 3.3 V part. Aiming at 128 on this board means closing the air
  gap until the magnet nearly touches and the sensor still reports *too weak*.
- **36 counts per revolution.** 18 alternating magnets are **9 electrical cycles**, and the
  Teensy's hardware decoder counts all four edges, so `9 × 4 = 36`. That is the figure the
  sizing table in [`01-bom-sourcing.md`](../docs/build/01-bom-sourcing.md) settled on when it
  chose 18 magnets over 12 or 24.

## Status

The three sketches above were written 2026-11-07. **Built in CI against the pinned `teensy@6.0.0`
platform; not run on hardware when this was written.** The first person to flash them should expect to fix something, and should fix it here
rather than in a copy.

*Until 2026-11-07 this said "syntax-checked against stub headers; never compiled" — and nothing
in CI touched `firmware/` at all, so the statement was true and stayed true. A page that tells
thirteen students to flash something should know the something builds; the
[`firmware` job](https://github.com/jrkwon/mrider/blob/main/.github/workflows/workspace.yml) now
does, in minutes and with no hardware.*
