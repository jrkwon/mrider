# MRider Safety Design

This is a **standalone** safety document for MRider. It defines the failsafe matrix, authority arbitration, power-rail assignments that determine behavior on power loss, an FMEA, and a staged bring-up protocol. It is written so a reader can evaluate MRider's safety story without reading the other docs first — but it cross-links [dbw.md](dbw.md) (datapath, MUXes, motor-driver mode), [architecture.md](architecture.md) (power tree, timing contract), [calibration.md](calibration.md), and [software.md](software.md) where detail lives.

Design principle: **safety first** — hardware E-stop, override with explicit *electrical* authority, and a failsafe matrix designed in from day one. The vehicle operates at **≤ walking speed** with a person alongside during all early phases, which is what makes several of the mitigations below acceptable.

> [!WARNING]
> **Architecture change — read this first**
>
> Under the superseded Pixhawk design, override, arming, and failsafes were delegated to PX4, a field-tested autopilot. Under the adopted single-Teensy design ([D3](adr-dbw-architecture-review.md#46-decision-adopted-2026-08-07)) **they are project responsibility.** That is the principal safety cost of D3 and it is paid, not waved away, by the layered design in §1: three of the four authority layers are **independent of Teensy firmware**, and the top three are pure hardware. The adoption of D3 was made *conditional* on this layering.

---

## 1. Authority arbitration — who is allowed to drive the motors

Three possible controllers exist; **at most one may reach the motors at any instant**:

1. **Stock parent-remote / factory ECU** — the vehicle as shipped.
2. **DBW autonomy** — laptop → Teensy → motor driver (both channels).
3. **RC transmitter** — the *live* manual override while in DBW mode, in two layers (§1.2).

### 1.1 Relay-MUX: STOCK vs. DBW selection

A **DPDT relay/contactor MUX** selects STOCK vs. DBW per motor circuit. **Default (coil de-energized) = STOCK.** Energizing the coil switches the motor circuits from the factory controller (NC contacts) to the motor driver (NO contacts). See the MUX diagram and 3-tap connector spec in [dbw.md §11](dbw.md#11-authority-arbitration-relay-mux-and-hardware-rc-signal-mux).

Key property: **any loss of logic power, any E-stop, or any deliberate abort drops the coil and reverts to STOCK.** The failure direction is always toward the factory-safe vehicle. "Parent-remote fallback" is thus **reversibility** (drop to stock), not live dual authority — the parent remote and the motor driver are never simultaneously wired to the motors.

### 1.2 Live override inside DBW mode — two layers

Because a single MCU now holds the steering loop, the throttle output, override, and arming, a firmware hang would lose all four at once if override lived only in firmware. It does not.

**Layer A — RC serial into the Teensy (normal manual mode).** The RC receiver's serial channel stream — **i-BUS** on the FS-iA6B — is decoded by the Teensy. Taking the sticks switches the vehicle to `MANUAL_RC` and the operator commands a **steering angle**, with the position loop still closed behind it. This is the everyday manual mode and is *better* than raw effort.

**Layer B — hardware RC signal MUX (independent fallback).** A dedicated RC channel drives a **signal multiplexer** that selects either Teensy output *or* direct RC input into the motor driver. This is a wiring property: it works with the Teensy hung, crashed, or unprogrammed. **This is a stronger guarantee than the software RC override the superseded PX4 design relied on.**

> [!CAUTION]
> **The trade, stated plainly**
>
> Through Layer B the override commands raw **effort**, open-loop — not an angle. That is a behavioral change from Layer A and from the superseded design, and it must be **re-analyzed at bring-up, not assumed**. It is nonetheless exactly what B-MROVER does in *normal* operation (finding F2: `joystick_control.py:70,75,100-109` map the stick straight to effort with no position loop anywhere in the repository), and it is acceptable for an emergency mode where the goal is to get the vehicle away from a hazard, not to track a trajectory.

### 1.3 Authority priority (highest wins)

| Priority | Authority | Mechanism | Independent of Teensy firmware? |
|---|---|---|---|
| 1 (highest) | **Hardware E-stop** | cuts traction power + drops MUX coil (§3) | **Yes** |
| 2 | **Relay MUX position** | de-energized = STOCK; overrides DBW entirely | **Yes** |
| 3 | **Hardware RC signal MUX** | selects RC effort directly into the motor driver | **Yes** |
| 4 | **RC via serial** | Teensy switches to `MANUAL_RC`, closed-loop | No |
| 5 (lowest) | **Laptop autonomy** | only drives when 1–4 all permit | No |
| — | *Driver R/C signal-loss timeout* | motors stop when the Teensy stops emitting pulses | **Yes** (verify, §2 row 6) |

---

## 2. Failsafe matrix

Behavior on each loss scenario. "Traction" = drive motors; "steering" = the Teensy-driven steering gearmotor. Rates referenced are the timing contract in [dbw.md §12](dbw.md#12-numeric-interface-contract) / [architecture.md §6](architecture.md#6-timing-heartbeat-contract).

| # | Loss scenario | Detection | Immediate behavior | Steering behavior | Recovery |
|---|---|---|---|---|---|
| 1 | **Command loss** (laptop stops publishing `DbwCommand`, or rate < 50 Hz) | Teensy supervisor: setpoint staleness **> 500 ms** | Enter `ESTOP`: **throttle → 0** | **Steering centered**, then motor de-energized | resume when stream returns; operator re-arms via RC |
| 2 | **USB link loss** (micro-ROS session drops) | Teensy: no session / no setpoint. Laptop: `/mitt/dbw/status` stale > 250 ms | Teensy enters `ESTOP` autonomously; laptop halts Nav2 | **Centered, then de-energized** | reconnect; agent re-establishes session |
| 3 | **RC loss** (TX off or out of range) | Teensy: RC frame timeout; MUX channel goes to failsafe value | Enter `ESTOP`: **throttle → 0** | Centered, then de-energized | TX re-links; explicit re-arm |
| 4 | **Battery sag / brownout** (pack droops under stall) | logic-rail undervoltage monitor | logic rail dips below threshold → **MUX coil drops → revert to STOCK**. *The driver has no low-voltage cutoff: its battery monitor blinks an LED and keeps the motors powered ([dbw.md §4.1](dbw.md#41-part-substitution-cytron-mdds30-replaces-the-sabertooth-2x32-2026-09-29)). This cell said otherwise until 2026-11-10* | steering motor de-energizes with the coil → **freewheel** (§4) | recharge/settle; isolation (§5) should prevent the dip |
| 5 | **E-stop pressed** (operator or bump) | hardwired contactor | **traction power cut**; MUX coil dropped → STOCK | steering motor loses power → **freewheel** (non-self-centering column); acceptable at ≤ walking speed (§4) | **transmitter sticks centered, then** manual reset of latch — releasing it powers the driver up, and the driver takes what it sees as *stop* (note below); then the re-arm sequence |
| 6 | **Actuation signal loss** (Teensy stops emitting pulses) | **driver R/C signal-loss timeout** | affected channels **stop their motors** | steering motor stops | pulses resume → motors re-enabled |
| 7 | **Steering at mechanical limit / linkage jam** | Teensy: stall detected (encoder velocity ≈ 0 under effort) | **clamps effort toward center only**, sets stall bit in `DbwStatus.faults` | holds at limit, no further drive into the stop | command away from limit |
| 8 | **Teensy firmware hang** | **hardware watchdog**, fed only by a completed control-loop iteration; operator observation | **Nothing, until the watchdog fires** — the pulse timers keep emitting the last width (see the note below). The watchdog resets the Teensy, pulses stop, and row 6 stops the motors while it reboots to neutral outputs | freewheel or held per §4 | watchdog reset; if repeated, abort session |
| 9 | **Absolute angle sensor fault** (potentiometer at a rail, noisy, outside the calibrated range, or moving faster than the steering can) | Teensy: plausibility + range check each loop. **A disconnected wiper wire is not known to be caught; see the note below** | Enter `ESTOP`; set encoder-fault bit. **Never run the loop on a bad angle** | de-energized (do not drive to a garbage target) | diagnose sensor; re-zero per [calibration.md](calibration.md) |

Rows 1–5 are the required set; 6–9 are additional. Every row is testable on the bench (§6).

> [!WARNING]
> **Row 9 is open for the potentiometer — not tested as of 2026-12-31**
>
> - **Broken 3.3 V or ground wire:** the reading should go to a rail, which the firmware rejects.
> - **Broken wiper wire:** pin 18 is left floating. Its pull-up is not fitted and the pin's own
>   keeper is off, so nothing pulls the reading anywhere. It may land inside the valid range and
>   look like an angle. The AS5600 would have stopped answering; a potentiometer cannot.
> - **Slipping coupler or moved body:** the reading stays valid and is wrong. There is no second
>   sensor on the steering to compare it with.
>
> **Before the steering loop is closed on any vehicle**, after its zero is stored (without a zero the
> fault bit is always set and the test proves nothing), with the motor unpowered, pull each of
> the three wires in turn at several wheel positions and record what the firmware reports
> ([06-bench-test §6.2](../build/06-bench-test.md#62-failsafe-matrix-verification)). If a pulled
> wiper does not raise the encoder fault every time, **and hold it** while the wire is off, do not close the loop until the design is
> changed.

> [!WARNING]
> **Releasing the E-stop is a power-up for the motor driver — added 2026-11-10**
>
> The driver's supply is downstream of the contactor, and its logic runs from that supply, not
> from the logic rail. So row 5's recovery is not "power returns to a waiting driver": the driver
> **boots**, and in its `SW6 = 0` setting it calibrates its center on the pulse present at that
> moment.
>
> **Two things must therefore be true before the latch is released**, one per source the signal
> MUX can be passing:
>
> - **Firmware:** while E-stop sense is low, and for a hold-off after, both pulse lines are
>   exactly neutral. Not "steering centered" — the loop cannot center a motor with no supply, and
>   its proportional term is a non-neutral pulse ([build step 4](../build/04-firmware.md)).
> - **Operator:** transmitter sticks centered, hands off. If the MUX is on SLAVE, the sticks *are*
>   the pulse.
>
> It is verified, not assumed, in [bench test §6.2](../build/06-bench-test.md), row 5a.
>
> **Two things this does not cover, both open as of 2026-11-10.** A driver that resets on a
> traction sag re-calibrates with nothing watching ([FMEA row 4a](#7-fmea-lightweight)). And with
> the E-stop down the signal MUX goes on driving 5 V pulses into an unpowered driver; whether
> that partly powers its logic through the input pins, so that the release is not a clean
> power-up, has not been measured.

> [!WARNING]
> **A hung firmware does not stop emitting pulses — corrected 2026-11-10**
>
> Row 8 used to give its detection as *"driver R/C signal-loss timeout (row 6)"* and its behavior
> as *"Motors stop (row 6)"*, and FMEA row 9 listed that timeout first among its layers. **Row 6
> does not cover a hang.** A servo pulse train on a Teensy is produced by a hardware timer, not by
> the main loop, so a loop that has stopped leaves the timer running and the driver keeps
> receiving the **last commanded width** — a valid signal, at whatever effort was last asked for.
> The driver's timeout sees nothing wrong.
>
> Row 6 fires when pulses actually stop: a reset, a power loss, a pulled signal lead. **What turns
> a hang into one of those is the hardware watchdog, and nothing else.** So the watchdog is not
> the afterthought this table made it:
>
> - it must be **enabled at boot**, before any output is driven;
> - it must be fed **only from the control loop, after an iteration that read the sensor and wrote
>   the outputs** — a watchdog fed from a timer interrupt survives exactly the hang it exists for;
> - and it is tested by **hanging the firmware on purpose** with a motor commanded
>   ([04-firmware §4.4](../build/04-firmware.md#44-stage-1-steering-motor-on-the-bench-current-limited)).
>   Pressing reset tests row 6. It does not test this.
>
> *The watchdog is a hardware timer that firmware arms. It therefore does not belong in the
> "independent of Teensy firmware" column of §1.3: it survives a hang, but not a firmware that
> never armed it. The three hardware layers above it are unchanged by this correction.*

> [!WARNING]
> **Row 2 is a genuine regression from the superseded design — accept it knowingly**
>
> Under the Pixhawk design, the USB link carried **feedback only**; the steering setpoint arrived separately as PX4 servo-PWM, so a USB dropout left steering still tracking. **Under D3 the same link carries the setpoint**, so a USB dropout removes it.
>
> This was flagged in [adr §4.2](adr-dbw-architecture-review.md#42-feasibility-verified-against-the-vendor-specification) and is accepted on these grounds: the failure is now **detected in one place with one timeout** and resolves to a defined safe state (center + de-energize) rather than to "keep tracking a setpoint whose author is gone". A stale-setpoint-with-live-actuator state is more dangerous than a stop. **Measure USB session stability at Stage 1 and log dropouts across a ≥ 30 min run** — if dropouts occur at all, treat it as a blocking defect, not a nuisance.

---

## 3. E-stop semantics

**E-stop cuts traction power only, and drops the MUX coil.** It is a hardwired, latching mushroom-head contactor in the traction power path (not a software command), so it works even if the laptop or the Teensy has hung — and with the laptop entirely powered off.

Consequences of the traction-only design:

- Drive motors lose power immediately → vehicle coasts to a stop (no regenerative braking assumed; ≤ walking speed makes coast-down distance small).
- Dropping the MUX coil simultaneously reverts motor authority to STOCK, so nothing can re-drive the motors until E-stop is reset.
- The **steering column is non-self-centering** (no spring return on these ride-on columns), so steering behavior on E-stop is governed by the steering motor's power rail — pinned in §4.

---

## 4. Steering-motor power-rail assignment and power-loss behavior (pinned)

**Which rail the steering motor sits on determines whether it freewheels or holds when that rail dies.**

### 4.1 Rail assignment (pinned)

**The steering gearmotor is powered from the motor rail (traction rail via the MUX), NOT the isolated logic rail.** Its drive current flows through driver M1, fed from the traction battery through the power tap and MUX ([dbw.md §11.5](dbw.md#115-3-tap-connector-spec-minimally-invasive)). The Teensy, absolute sensor, RC receiver and signal MUX are on the **isolated logic rail** (§5). **The motor driver's logic is not** — it runs from the driver's own `B+`, on the traction rail. *This sentence listed it on the logic rail until 2026-11-10; see [03-electrical §3.5.1](../build/03-electrical.md#351-hardware-rc-signal-mux-wire-this-it-is-not-optional).*

Rationale: the steering motor is a power actuator drawing amps; it belongs on the motor rail with its power stage, and it must lose power together with traction on E-stop so the MUX can cleanly hand authority back to STOCK. Putting the steering motor on the logic rail would (a) risk browning out the Teensy — which now holds the *entire* safety supervisor — when the steering motor stalls, and (b) leave steering live after an E-stop cut traction, an inconsistent and more dangerous state. **Under D3 point (a) is more important than it was**, because there is no second controller to survive the brownout.

### 4.2 Behavior on power loss / E-stop (consequence of 4.1)

Because the steering motor is on the traction/motor rail, **cutting that rail (E-stop, brownout, MUX drop) de-energizes the steering motor → the column freewheels** (the chosen DC gearmotor is back-drivable; contrast the wiper-motor fallback in [dbw.md §2.4](dbw.md#24-wiper-motor-fallback), whose worm gear would hold instead).

### 4.3 Why traction-cut + freewheel steering is acceptable

- **Speed bound:** MRider operates at **≤ walking speed** with an operator alongside in all early phases. Coast-down distance after traction cut is short (< a couple of meters).
- **Freewheel ≠ uncontrolled:** with traction already cut, a freewheeling front axle tracks straight or is trivially hand-corrected by the walking operator; there is no power to steer the car into anything.
- **Fail-consistent:** freewheel-on-E-stop matches the STOCK-revert direction, so the failure state is simple and predictable.
- The alternative (hold-last-angle through E-stop) would require keeping the steering motor powered after an E-stop — contradicting "E-stop cuts power" and adding a live actuator during an emergency. Rejected.

### 4.4 Test procedure (freewheel-on-power-loss)

1. Wheels **off the ground**, vehicle on stands. Command a mid-range steering angle, confirm the Teensy holds it.
2. Press E-stop. Confirm: (a) traction dead, (b) MUX shows STOCK, (c) steering motor de-energized, (d) column **turns freely by hand** with light force (spring-scale check < a few N at the rim).
3. **Repeat with the laptop powered off entirely** — the E-stop must not depend on any software being alive.
4. Repeat on the ground at walking pace: driver walks alongside, hits E-stop mid-turn, confirms the car coasts straight/steerable-by-hand and stops within the expected distance.
5. Log coast-down distance and hand-steer force in [calibration.md](calibration.md) bring-up records. **Target: 10/10 successful trials, cut within ≤ 200 ms.**

---

## 5. Power-rail isolation and brownout protection

- **Two rails:** (1) **traction/motor rail** — pack → power tap → driver B+ and M1/M2 (drive + steering motors); (2) **isolated logic rail** — a separate battery and DC-DC feeding the Teensy, absolute sensor, RC receiver, hardware signal MUX, and the MUX coil driver. *Not the motor driver's logic, which this list included until 2026-11-10: the MDDS30 powers itself from `B+`, so a traction sag deep enough to reset it resets it whatever this rail is doing.*
- **The isolated logic rail is not optional and not a retrofit.** The superseded design got logic isolation from the Pixhawk power module; that part is deleted, so the rail must be built explicitly. The Teensy holds the whole safety supervisor — a reset mid-drive is a loss of every firmware-layer protection at once.
- **The laptop runs on its own internal battery** (no traction→19 V conversion in v1), so laptop compute is immune to traction sag.
- **The laptop is not the logic rail, and cannot be.** It is already an isolated source and the Teensy is already connected to it by USB, so the question of why a third battery exists is a fair one. Two answers:
    - **Capacity.** The MUX relay coils are **12 V, 600 mA — 7.2 W**, and the 5 V logic adds 1.2 W. A USB-A port supplies **2.5 W** (USB 2.0) or **4.5 W** (USB 3.0) at 5 V. The coils alone are **1.6×** what a USB 3.0 port can give, and they need 12 V, which USB does not have at any current.
    - **Independence.** The RC receiver and the hardware signal MUX are **[Layer B](#12-live-override-inside-dbw-mode-two-layers)**, the override that is meant to work when software does not. Powering them from the laptop would mean a flat laptop battery removes the hardware override **at the moment the vehicle has just lost its commands** — the one failure where that layer exists to help.
    - A consequence worth naming: because the Teensy's `VUSB`–`VIN` pads [must be cut](../build/04-firmware.md), it cannot be USB-powered even if the rest of this were solved.
- **Brownout isolation:** motor stalls (steering into a limit, drive on an incline) sag the traction rail; the logic rail must not follow. Achieve with a dedicated logic supply with adequate hold-up capacitance, and place the undervoltage monitor (failsafe row 4) on the logic rail.
    - **The separate battery is what provides the isolation — the capacitance no longer does.** This clause was written when logic power came from the traction pack via the Pixhawk's PM02 module, where sag genuinely propagated. With a dedicated pack the traction rail cannot pull the logic rail down at all. **Hold-up capacitance is still fitted, for the two jobs that remain**: riding through a connector momentarily disturbed by vibration, and supplying the converter's switching transients locally rather than through harness inductance. Size it for those, not for a traction stall.
- **The traction pack stays chargeable in place, and nothing is spliced onto its leads.** It is charged through the vehicle's external charge port with the stock charger. Every MRider traction load hangs off the barrier block, downstream of the 25 A fuse, the XT60 and the E-stop contactor, so every load is fused, switched and off the pack when the vehicle is safed. Charging is done with the vehicle safed. Facts, rules, the charge-path check and the open question (where the charge-port lead joins) are in [vehicle.md §3.1.2](vehicle.md#312-charging-the-traction-pack-and-keeping-it-chargeable). FMEA row 14.
- The per-rail current table and hold-up sizing live in the [architecture.md power tree](architecture.md#5-power-tree-and-safetyauthority-chain); this doc pins only the *safety-relevant* assignment (§4) and the isolation requirement.

---

## 6. Bring-up protocol (staged, wheels-off first)

No stage begins until the previous stage passes. **Bench before vehicle; wheels-off before wheels-on; walking pace before anything faster.**

**Stage 0 — bench, no motors.** Teensy firmware alone: verify absolute-sensor read, counts→degrees, plausibility/range checking, and micro-ROS session establishment. Confirm `/mitt/dbw/status` at ≥ 50 Hz with `ros2 topic hz`. **Log USB session stability over ≥ 30 min** (failsafe row 2). No motor wired.

**Stage 1 — bench, steering motor only, off the vehicle.** Wire the motor driver in R/C mode (Teensy PWM → signal MUX → `RC1`) and M1 → steering motor on a current-limited bench supply. Verify: closed-loop position tracking at ≥ 200 Hz, no runaway, limit-clamp behavior, stall detection, and freewheel on power cut (§4.4 steps 1–2). **Verify the R/C signal-loss timeout stops the motor when the Teensy stops emitting pulses** (failsafe row 6). **Measure the actuation frame rate and pin it** — see the [§4 warning](dbw.md#4-adr-motor-driver-control-mode-independent-rc-teensy-as-both-masters).

> [!NOTE]
> **E4 decision point**
>
> Stage 1 is the [pre-registered E4 trigger](dbw.md#3-adr-e-steering-control-loop-location-the-key-dbw-decision). **If the loop cannot hold ≤ 1° steady-state error with no sustained oscillation, adopt the dedicated motion-controller fallback rather than continuing to tune.**

**Stage 2 — bench, both channels + RC.** Add the drive motor on the bench (wheels off). Verify both driver channels from the single master. Bind the RC set and verify **both** override layers: RC serial closed-loop override (Layer A) and the **hardware signal MUX with the Teensy deliberately halted** (Layer B) — the latter is the D3 condition and must be demonstrated, not assumed.

**Stage 3 — relay MUX + E-stop, still wheels off.** Install the DPDT MUX and E-stop. Test every failsafe-matrix row (§2), including the §4.4 E-stop test **with the laptop powered off**. Confirm default = STOCK on every power-up and every fault.

**Stage 4 — vehicle, wheels on stands.** Full integration on the actual chassis, wheels off the ground. Repeat the failsafe matrix. Measure steering torque/limits, drive-encoder ticks, and verify **no logic-rail brownout under steering stall** (§5).

**Stage 5 — ground, walking pace, operator alongside.** First on-ground manual DBW driving at ≤ walking speed. E-stop-on-the-move test (§4.4 step 4). Only after this passes does autonomy (SLAM/Nav2) engage — see [software.md](software.md).

> [!IMPORTANT]
> **Stage 5 also carries the BOM #4 release gate — and it has to, not Stage 1**
>
> [#4](../order-log.md) is funded against one residual risk: the stock steering motor was never
> specified for **continuous closed-loop duty**. That is a thermal question, and **it cannot be
> answered on a bench or on stands.** Steering load on this chassis is mostly **tire scrub**, which
> exists only with the wheels loaded on the ground — a motor that passes a thermal test off the
> vehicle will still cook in service.
>
> The procedure and its pass criteria are
> [dbw.md §2.2.1](dbw.md#221-the-duty-cycle-test-this-is-what-actually-releases-bom-4): twenty
> minutes of realistic position-loop duty, **pass on thermal equilibrium rather than on an absolute
> reading**, ceiling 70 °C at the case because the **plastic gearbox** is the limiting part, and a
> **backlash re-check afterwards** — growth is a fail even if the temperature was fine.

---

## 7. FMEA (lightweight)

Severity S: 1 = negligible, 5 = hazardous. Detection D: 1 = obvious/monitored, 5 = hidden.

| # | Failure mode | Effect | S | Mitigation | Detection (D) |
|---|---|---|---|---|---|
| 1 | Absolute steering sensor fails (wire off, worn track, slipped coupler) | steering angle reads garbage; loop could drive to a limit | 4 | range, noise and rate check each loop → `ESTOP`, de-energize, flag fault. *The motor-encoder cross-check named here before does not exist on this vehicle: no encoder is fitted* | in-range monitor (2) for a rail or an impossible jump. **A floating wiper or a slipped coupler may stay in range: hidden (4) until the §2 row 9 test says otherwise** |
| 2 | **Sensor travel exceeded** — the sensed shaft turns past the sensor's single turn *(called magnet wrap until 2026-12-31)* | angle folds back or stops following; loop drives the wrong way, *silently* | **5** | **load-side mounting (±22.5°) makes it mechanically impossible**; travel measured at the §6 bench gate before ordering; both locks must read clear of the potentiometer's ends | continuity check at calibration (3) |
| 3 | Command setpoint stale (laptop hang, USB drop) | steering has no valid target | 3 | staleness > 500 ms → `ESTOP`, center, de-energize (row 1/2) | staleness watchdog (1) |
| 4 | Traction battery sag under stall | **logic reset → loss of the entire safety supervisor** | **5** | isolated logic rail + hold-up cap (§5); undervoltage monitor → MUX drop to STOCK; E-stop and RC MUX remain independent | logic-rail UV monitor (2) |
| 4a | Traction sag resets **the motor driver** while the logic rail holds *(added 2026-11-10)* | driver reboots and calibrates its center on a live pulse → creep or offset on every later command, or a refusal to run | 4 | **none automatic** — the E-stop sense watches the coil supply, not `B+`. Operator: E-stop down, sticks centered, release | **none (5)** — open, see [03-electrical §3.5](../build/03-electrical.md#35-signal-wiring) |
| 5 | Motor-driver signal ground loop / PWM noise | erratic or corrupted motor command | 3 | common-ground star at the motor driver, RC receiver and signal MUX; R/C signal-loss timeout stops motors on invalid pulses | pulse validity + timeout (2) |
| 6 | Steering gearmotor stall (jam/limit) | overcurrent, heat, drivetrain stress — **and the AWG 20 steering tap, behind a 25 A fuse** | 4 | stall detect (absolute-sensor velocity ≈ 0 under effort) → clamp effort toward center; **inline fuse in the steering branch** ([03-electrical §3.2](../build/03-electrical.md#32-per-rail-fuse-and-gauge-table)). ~~driver current limit~~ — *the MDDS30 has none that can be set; withdrawn 2026-11-10* | stall bit only (3) |
| 7 | Drive motors overcurrent exceeds **30 A/ch continuous** | driver thermal/limit trip; loss of drive | 3 | verify paralleled stall current vs. **30 A** ([vehicle.md §3.1](vehicle.md#31-drive-motor-stall-current-vs-the-drivers-rating-critical)); the driver's own current-limit protection, which on the MDDS30 is **unnumbered and not user-settable** — so this row's mitigation is weaker than it read while it said 32 A and *"driver current limiting"* ([dbw.md §4.1](dbw.md#41-part-substitution-cytron-mdds30-replaces-the-sabertooth-2x32-2026-09-29)) | thermal/overcurrent (2) |
| 8 | MUX relay welds closed in DBW mode | cannot revert to STOCK; DBW stuck live | 5 | E-stop still cuts *traction power* independently of the MUX; contact check each bring-up; adequately rated contactor | E-stop remains authoritative (3) |
| 9 | **Teensy firmware hang** — loses loop, throttle, arming, RC serial override at once | vehicle unresponsive to software | **5** | **This is D3's principal risk.** Three layers that need no firmware: hardware RC signal MUX gives steering back; relay MUX reverts to STOCK; E-stop cuts traction. **Automatic** recovery is the hardware watchdog alone — it resets the Teensy, and only then does the driver's signal-loss timeout stop the motors ([§2 note](#2-failsafe-matrix)) | watchdog + operator (2) |
| 10 | Hardware RC signal MUX fails or is mis-wired | Layer B override unavailable — D3's condition unmet | **5** | **Demonstrated at Stage 2 with the Teensy deliberately halted**, not assumed; E-stop and relay MUX remain as layers 1–2 | Stage 2 test (2) |
| 11 | Laptop autonomy commands unsafe steer/throttle | vehicle drives wrong | 4 | RC serial override (Layer A); RC MUX (Layer B); ≤ walking speed; operator alongside; E-stop | operator observation (2) |
| 12 | **Power and drive taps cross-plugged at assembly** — both are `.250` flat blade in the same housing with the same 90° key (confirmed 2026-11-07) | worst case: relay `30` into the pack, and with the relay at rest `30`–`87a` is closed, so the **pack lands on the stock ECU's motor-output transistors**. **Upstream of the 25 A fuse and of the contactor, so unfused and the E-stop cannot cut it.** The ECU is destroyed, and with it the ability to return the vehicle to stock | **5** | **Geometry, not labeling: cut the power-tap pigtails too short to reach the ECU and the drive-tap pigtails too short to reach the pack.** This is the only mitigation that holds when nobody is reading. Then color-code, label both ends, and fit and verify the power tap before the drive tap is ever opened | **Hidden (5)** — a mis-plug looks exactly like a correct one, and the damage happens on first connection, before any bring-up stage can observe it |
| 13 | **IMU or its I²C bus hangs** *(added 2026-11-16, with the IMU's move onto the Teensy)* | a blocking read stalls the control loop on the MCU that holds the safety supervisor | 4 | IMU on its **own bus** (`Wire1`), so a stuck line cannot take the steering sensor with it; every IMU transaction **bounded in time and outside the steering loop's deadline**; a stall that gets past both is a hang, and the hardware watchdog ends it (row 9) | `/imu/data` goes silent; loop-rate drop in `DbwStatus` (2) |
| 14 | **Traction pack made hard to charge**: loads spliced onto the pack's leads, the external charge port covered, or the charge path routed through MRider's switched branch *(added 2026-12-14, after spliced packs on the Fall 2026 vehicles became hard to charge)* | A spliced load sits **upstream of the 25 A fuse and of the contactor**, so it is unfused and the E-stop cannot cut it. It also drains the pack whenever the vehicle is parked, and a lead-acid pack held flat stops accepting a normal charge. A blocked or switched charge path pushes people to open the bay, handle the always-live pack connector, or bridge the E-stop just to charge | **5** | **The pack is charged in place through the stock port, and every load hangs off the barrier block**: the rules in [vehicle.md §3.1.2](vehicle.md#312-charging-the-traction-pack-and-keeping-it-chargeable). The charge-path check runs at [03-electrical §3.8](../build/03-electrical.md#38-first-power-on-of-the-traction-rail) and after any harness change. *Open as of 2026-12-14: where the charge-port lead joins the circuit, and so whether MRider's interception sits in the charge path* | **Hidden (4)**. A splice works normally until the pack will not charge. The charge-path check makes the switched-path case obvious (2) |

FMEA has **14 rows** (≥ 8 required). Rows 2, 4, 8, 9, 10, 12 and 14 are the severity-5 items; rows 2, 4, 9 and 10 were introduced or sharpened by D3, and **row 12 is the first entry here about an assembly error rather than a component or firmware failure** (row 14 is the second) — a gap worth naming, because thirteen students each wire three vehicles and the FMEA had been written as though the loom were a given; each is mitigated by something *independent* of the failing component, and rows 9 and 10 are the ones the bring-up protocol tests explicitly rather than reasoning about.

---

## 8. Summary of pinned safety decisions

- Default authority = **STOCK** (relay de-energized); DBW is opt-in and fails back to STOCK.
- Live override in DBW is **two-layered**: RC serial closed-loop (Layer A) and a **hardware RC signal MUX** (Layer B) that works with the Teensy dead. Layer B is the **condition of D3's adoption** and must be demonstrated at Stage 2.
- E-stop **cuts traction power + drops MUX coil**; hardwired, independent of laptop and Teensy, verified with the laptop powered off, ≤ 200 ms, 10/10 trials.
- **Steering motor is on the traction/motor rail** → freewheels on power loss; acceptable at ≤ walking speed with an operator alongside (§4.3), verified by the §4.4 test.
- **Logic rail is isolated** from traction sag, built from day one — the Teensy holds the whole supervisor. **Laptop on internal battery.**
- Command staleness > 500 ms → `ESTOP`. A stale setpoint with a live actuator is never an accepted state.
- **The angle sensor is never trusted blindly**: range/plausibility checked every loop, and mounted where wrap is mechanically impossible. *Open as of 2026-12-31: a disconnected wiper or a slipped coupler may pass those checks (§2, row 9).*
- **The traction pack is charged in place through the stock port, with the vehicle safed, and no load is ever spliced onto its leads**. Loads connect at the barrier block only ([vehicle.md §3.1.2](vehicle.md#312-charging-the-traction-pack-and-keeping-it-chargeable)).
- Bring-up is **staged, wheels-off first**; autonomy only after Stage 5.
