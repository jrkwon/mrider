# 7. Manual Drive (RC + Joystick)

**Goal:** drive the vehicle under human control through the DBW path.

First drive with the RC transmitter (the live override authority), then via a joystick
through `ros2_control`. Confirm authority arbitration and E-stop
behave as specified while the vehicle is moving at walking speed.

- **Prerequisites:** Section 6 complete; open, flat test area.
- **Specification:** [design/safety.md](../design/safety.md), [design/dbw.md](../design/dbw.md)
- **Expected outcome:** smooth manual steering/throttle; RC override and E-stop confirmed
  under motion.

> [!WARNING]
> **Draft — not yet validated on hardware**
>
> This is the first-drive protocol derived from
> [safety.md §6 Stage 5](../design/safety.md#6-bring-up-protocol-staged-wheels-off-first).
> **No MRider has been driven.** Coast-down distances, joystick scaling and the abort-criteria
> thresholds have no vehicle #1 reference at all, so those rows carry a target or a dash —
> [Reference and Yours](index.md#reference-and-yours).

> [!CAUTION]
> **The vehicle is on the ground and moving from this point**
>
> Everything the bench could tell you, it already told you. What remains is what only the
> ground can teach — and it teaches with real momentum behind a ~120:1 reduction. **≤ walking speed, operator
> alongside, spotter on the E-stop, every time.**

This step is **Stage 5** of the bring-up protocol. Autonomy (step 8) does not begin until it
passes.

---

## 7.1 Do not start until all of these are true

- [ ] Every failsafe-matrix row passed wheels-off in [step 6](06-bench-test.md)
- [ ] Steering sweep verified within ±1°, returning to 0° at center
- [ ] Odometry verified within ~2% on a straight line
- [ ] E-stop verified: traction cut + MUX reverts to STOCK + steering freewheels
- [ ] Logic rail confirmed not to sag under steering stall
- [ ] RC override verified to preempt the laptop on **both** axes
- [ ] Test area: open, flat, no downhill run-out, nothing fragile within the coast-down
      distance, no bystanders

If any box is unchecked, go back. There is no version of this step that is safe on a vehicle
that failed a bench test.

## 7.2 Roles

Three roles. On a first drive, three **people** — do not combine them.

| Role | Responsibility | Position |
|---|---|---|
| **Operator** | Holds the RC transmitter. The authority of last resort in DBW mode. Never looks at a laptop screen. | Walking alongside, always within RC range and line of sight |
| **Spotter** | One job: the E-stop. Announces "STOPPING" and presses it. Does not narrate, does not debug. | Walking alongside, hand on or beside the E-stop |
| **Engineer** | Runs the laptop, watches telemetry, calls out what is being commanded before it happens. | Stationary or walking behind |

**Call-and-response before every powered movement:**

```
Engineer: "Commanding forward, 20 percent, three seconds."
Operator: "Ready."
Spotter:  "Clear."
Engineer: "Go."
```

Nobody commands anything without all three responses. This feels excessive for thirty
seconds and then saves a vehicle.

## 7.3 Abort criteria

**Press E-stop immediately, without discussion, on any of these:**

- Steering moves in a direction not commanded, or oscillates/hunts
- Vehicle accelerates without a throttle command, or does not decelerate when throttle returns to zero
- RC override does not take effect within one second of touching the sticks
- Any smell of hot insulation, any smoke, any unusual noise from the steering linkage
- The vehicle deviates from the intended path by more than half a vehicle width
- Anyone shouts "stop" — anyone, for any reason, including a bystander
- Telemetry shows the stall bit set while the vehicle is moving
- Anyone loses line of sight to the vehicle

**Stop and re-bench (do not just retry) after any abort.** An abort means a bench test
missed something. Find out which one before the vehicle moves again.

## 7.4 Phase 1 — RC only, no laptop autonomy

Start with the simplest authority chain: transmitter → Teensy → vehicle. The laptop is not
commanding anything yet.

1. Vehicle on the ground, MUX in **STOCK**. Confirm the parent remote still drives it
   normally. This proves the taps and the mechanical build survived assembly.
2. Energize the MUX coil to enter **DBW**. Confirm on telemetry.
3. **Stationary steering.** With no throttle, sweep the RC steering stick lock to lock. Watch
   `steering_angle` track `steering_setpoint`. Look for hunting, dead-band, or asymmetry between left
   and right.
4. **Creep forward — and confirm it is forward.** Smallest throttle that produces motion.
   Walk alongside. Stop with throttle only.

   > [!WARNING]
   > **If it creeps backward, the drive tap's two nets are crossed. This is the first and only
   > check that can tell you.**
   >
   > The drive tap carries two nets — the stock ECU's two motor leads — and which one the motor
   > driver's `+` feeds is a choice made at the relay, not something the plug can show. A plug
   > shows pairing; it never shows polarity, and both `.250` tabs look identical.
   >
   > **Everything before this point passes with the fault present.** The NC side is wired
   > straight through, so the stock remote drives forward normally — which is what
   > [03 §3.8 step 3](03-electrical.md#38-first-power-on-of-the-traction-rail) and the
   > [§3.9 gate](03-electrical.md#39-gate-to-step-4) check. The MUX bench test in
   > [§3.7](03-electrical.md#37-relay-mux-bench-test-procedure) exercises contacts, not
   > direction. Nothing fails until a DBW throttle command moves the vehicle the wrong way.
   >
   > **Fix the wire. Do not flip the sign in firmware.** Swap the two nets at the relays' `30`,
   > keeping both poles of a pair consistent per
   > [§3.4](03-electrical.md#34-wire-the-e-stop-and-mux-first). The odometry sign, the
   > Ackermann convention and every later check assume STOCK and DBW agree about forward; a
   > firmware sign makes them disagree somewhere you will not be looking.
   >
   > *Creep speed with nobody riding and a walker alongside is the cheapest place for this to
   > surface, which is why it is step 4 and not step 6.*
5. **Creep and steer.** Gentle S-curves at walking pace. Confirm the vehicle goes where it is
   pointed and that steering effort under load does not sag the logic rail.
6. **Straight-line odometry check under motion.** Drive a measured distance and compare
   integrated odometry — this is the first check with real tire slip involved.

**Record sheet — Phase 1** · [how to read the Reference column](index.md#reference-and-yours)

| Observation | Units | Reference | Yours | Why that reference |
|---|---|---|---|---|
| Drive direction in DBW matches STOCK forward | — | **must match** | *Cannot compare*: stock ECU destroyed 2026-12-13. DBW forward = car forward, ticks increase | A mismatch is the crossed drive tap in step 4; fix the wire |
| Which net the driver's `+` feeds for forward | — | — *(per vehicle)* | *Not recorded* | Record it so a re-wire can be rebuilt the same way |
| Steering hunting at rest | — | **none** *(target)* | **None**: swing at rest ≤ 0.22° wheels off (`6f167bb`) | Sustained hunting at rest fails bring-up Stage 1 |
| Left/right travel symmetry | ° | **0** *(ideal)* | **4.94** (15.52° left vs 20.46° right, front right wheel); `vehicle2.yaml` takes only 15.52 | Real asymmetry is expected and must reach the Ackermann config, not be averaged away |
| Steering dead-band around center | ° | — *(not measured on #1)* | *Not measured mechanically*; firmware deadband 0.5° | Large dead-band is a slipped coupler, not a gain problem |
| Minimum throttle that produces motion | % | — *(not measured on #1)* | **8.8 / 7.0** (effort 0.088 forward / 0.070 reverse on the floor, `6f167bb`) | Sets the creep speed every later test walks beside |
| Logic rail minimum under steer-and-drive load | V | ≈ at rest | *Not measured* | Same two-rail criterion as [03 §3.8](03-electrical.md#38-first-power-on-of-the-traction-rail) |
| Odometry error over measured distance | % | **≤ 2** *(acceptance)* | **4.17 / 1.30 / 3.96** over 20 m (1 of 3 ≤ 2) | [06 §odometry calibration](06-bench-test.md) verification drive |

## 7.5 Phase 2 — E-stop under motion

The test that could not be done on a stand:
[safety.md §4.4](../design/safety.md#44-test-procedure-freewheel-on-power-loss) step 3.

1. Driver walks alongside; vehicle moving at walking pace.
2. **Mid-turn**, the spotter presses the E-stop.
3. Confirm: traction dies, the car **coasts straight or is trivially hand-corrected**, MUX
   reverts to STOCK, and the column is freely hand-steerable.
4. **Measure and record the coast-down distance.**
5. Repeat at least three times — straight, mid-left-turn, mid-right-turn.

**Record sheet — E-stop under motion** — *a worksheet: three trials of the same test. The
acceptance criterion is the behavior column and the note below, not a reference per trial.*

| Trial | Condition | Speed (m/s) | Coast-down distance (m) | Hand-steer force at rim (N) | Behavior |
|---|---|---|---|---|---|
| 1 | straight | *not done* | *not measured* | *not measured* | *not done* |
| 2 | mid-left-turn | *not done* | *not measured* | *not measured* | *not done* |
| 3 | mid-right-turn | *not done* | *not measured* | *not measured* | *not done* |

> **Vehicle 2 (2026-12-21): Phase 2 was not done, so there is no coast-down distance.** Autonomy on 2026-12-20 ran with a
> 0.25 m/s speed cap instead. Without the stock ECU, a coil drop leaves the motors unconnected, so the car coasts
> ([report §4.3](../course/reports/vehicle2.md#43-ecu)).

Log these in the bring-up records per
[safety.md §4.4](../design/safety.md#44-test-procedure-freewheel-on-power-loss) step 4. The
coast-down distance is a **safety parameter for every later test** — it defines how much
clear space step 8 needs.

> [!NOTE]
> **Expected: freewheel, and that is fine**
>
> With traction already cut, a freewheeling front axle tracks straight or is trivially
> hand-corrected by the walking operator. There is no power to steer the car into anything,
> and the failure state matches the STOCK-revert direction. If instead your column **holds**
> (wiper-motor build), record that and confirm the held angle is not a turn that would carry
> the coasting vehicle somewhere unintended.

## 7.6 Phase 3 — joystick via `/mitt/dbw/command`

Now the laptop commands, and the RC transmitter becomes the override rather than the primary.

```bash
# joy_node + teleop_twist_joy -> /cmd_vel_joy -> twist_mux -> ackermann controller
#   -> mitt_hardware -> /mitt/dbw/command
ros2 launch mitt_control teleop.launch.py use_sim_time:=false
```

*(Until 2026-11-29 this said `ros2 run mitt_control teleop_joy`. There is no such executable:
`mitt_control` installs a launch file, and the mapping below is what that file sets.)*

**Joystick mapping** — the launch file's defaults, for an Xbox-layout pad (the Logitech F710 in
X mode). Each number is a launch argument; record what you change:

| Control | Axis / button | Launch argument | Maps to | Default |
|---|---|---|---|---|
| Speed | axis 1 (left stick, fore-aft) | `axis_linear:=1` | `linear.x` | 0.5 m/s at full stick (`scale_linear:=0.5`) |
| Steering | axis 3 (right stick, left-right) | `axis_angular:=3` | `angular.z` | 0.8 rad/s at full stick (`scale_angular:=0.8`) |
| **Dead-man** | button 4 (LB), **required** | `enable_button:=4` | no output unless held | — *(always required; not an argument)* |
| Turbo | button 5 (RB) | `enable_turbo_button:=5` | raises the speed scale | 1.0 m/s at full stick (`scale_linear_turbo:=1.0`) |

### F710 setup checklist

Do this once per pad, wheels off the ground, before the pad drives anything. The vehicle is on
stands for the whole checklist.

- [ ] **X/D slider on the back set to X.** D mode reorders the axes wholesale, and a pad in D mode
      looks exactly like a broken teleop node.
- [ ] **Each pad stays with its own 2.4 GHz dongle.** Keep them bagged and labeled as pairs
      ([order log #15](../order-log.md#L15)).
- [ ] **Batteries** in, and the pad powers up and pairs with its dongle.
- [ ] **Read the map.** Start the launch above, then in a second terminal run
      `ros2 topic echo /joy` and press and move one control at a time. Confirm:

    | Control | Expect in `/joy` | Yours |
    |---|---|---|
    | LB (dead-man) | `buttons[4]` goes to 1 | |
    | RB (turbo) | `buttons[5]` goes to 1 | |
    | Left stick, fore-aft (speed) | `axes[1]` moves; note the sign for stick forward | |
    | Right stick, left-right (steering) | `axes[3]` moves; note the sign for stick left | |

    Then hold LB and run `ros2 topic echo /cmd_vel_joy`: stick forward should give positive
    `linear.x`, stick left should give positive `angular.z` (the ROS convention, REP 103, that the
    Ackermann controller expects). If a direction is reversed, stop and
    find out why before going on.
- [ ] **Release the dead-man and the output stops.** With LB released, `/cmd_vel_joy` goes quiet
      or shows a zero, whatever the sticks are doing. `twist_mux` drops the joystick input
      after its 0.5 s timeout (`mitt_control/config/twist_mux.yaml`). Verify it on stands: the
      wheels stop when LB is let go.
- [ ] **If a pad differs, override it on the command line** rather than editing the launch file,
      for example:

    ```bash
    ros2 launch mitt_control teleop.launch.py use_sim_time:=false axis_angular:=2
    ```

    The arguments are `enable_button`, `enable_turbo_button`, `axis_linear`, `axis_angular`,
    `scale_linear`, `scale_linear_turbo` and `scale_angular`
    (`ros2 launch mitt_control teleop.launch.py --show-args` lists them).
- [ ] **Record the map per unit:** which pad and dongle, the slider position, and any argument you
      had to override. Keep it with the vehicle's bring-up records.

> [!CAUTION]
> **Require a dead-man control, and cap the speed in software**
>
> A joystick that commands motion when nobody is holding it is a runaway waiting for a
> dropped controller. Gate all output behind a held button. Separately, scale the maximum
> throttle in software to walking speed — the [safety.md](../design/safety.md) analysis
> (coast-down distance, freewheel acceptability, operator alongside) is **only valid at
> ≤ walking speed**. Raising this cap invalidates the safety case.

Repeat §7.4's sequence under joystick control: stationary sweep, creep, S-curves.

## 7.7 Phase 4 — authority arbitration under motion

The point of this whole architecture, verified with the vehicle moving. Priority order, from
[safety.md §1.3](../design/safety.md#13-authority-priority-highest-wins):

| Priority | Authority | Test | Observed | Pass |
|---|---|---|---|---|
| 1 (highest) | **Hardware E-stop** | Press while under joystick command | traction cut + STOCK | ☐ |
| 2 | **Relay MUX** | De-energize the coil while driving | reverts to STOCK mid-motion | ☐ |
| 3 | **RC transmitter** | Take the sticks while the joystick commands | TX wins, **both** axes, < 1 s | ☐ |
| 4 (lowest) | **Laptop autonomy** | — | only drives when 1–3 permit | ☐ |

Also verify under motion:

- [ ] **Command loss:** kill the shim while moving → throttle → 0, steering **centers, then de-energizes** ([failsafe row 1](../design/safety.md#2-failsafe-matrix))
- [ ] **RC loss:** power off the transmitter while moving → Teensy enters `ESTOP`
- [ ] **USB loss:** unplug the Teensy while moving → **the vehicle stops** (`ESTOP`: throttle
      zeroed, steering centered). Autonomy safe-stops. Note this is the *opposite* of the older design, where
      steering kept tracking

> [!CAUTION]
> **Verify RC-loss deliberately, with space**
>
> Turning off the transmitter on a moving vehicle is exactly the scenario the failsafe
> exists for, and exactly the moment you find out it was configured wrong. Do it in the
> largest clear space you have, with the spotter's hand on the E-stop, at the lowest speed
> that maintains motion.

## 7.8 Tuning notes

With real road load, the bench PID gains from [step 4](04-firmware.md) will probably need
adjustment. Tire scrub under vehicle weight is a much larger disturbance than the bench saw.

| Symptom | Likely cause | Fix |
|---|---|---|
| Steering hunts/oscillates around setpoint | `Kp` too high, or sensor noise | Lower `Kp`, add `Kd`, re-check filtering |
| Slow to reach commanded angle under load | `Kp` too low, or motor undersized | Raise `Kp`; if effort saturates, the ≥2× torque margin was not met |
| Steady-state offset that does not close | Friction dead-band | Small clamped `Ki` — clamp it, or it winds up against limits |
| Asymmetric left vs. right response | Mechanical binding, or `c0` off-center | Re-check linkage; re-run [zeroing](06-bench-test.md#65-steering-zero-and-countsdegrees) |
| Angle drifts over a session | Coupler slipping | **Stop.** Re-seat the coupler — a slipping absolute reference defeats the whole design |

**Record final gains:** `Kp` = *(measure)* · `Ki` = *(measure)* · `Kd` = *(measure)*
— and re-run the [steering sweep verification](06-bench-test.md#65-steering-zero-and-countsdegrees)
wheels-off after any gain change.

## 7.9 Gate to step 8

- [ ] Stock parent remote verified working on the ground before DBW engaged
- [ ] Smooth RC steering and throttle at walking pace, no hunting under load
- [ ] E-stop-under-motion tested ≥3× (straight, both turn directions); coast-down recorded
- [ ] Coast-down distance logged in bring-up records and used to size the step-8 test area
- [x] Joystick teleop working with a dead-man gate and a software speed cap
- [ ] All four authority levels verified under motion, in priority order
- [ ] Command loss, RC loss, and USB loss each verified while moving
- [x] Final PID gains recorded; steering sweep re-verified after tuning
- [x] Odometry error under real motion recorded

> **Vehicle 2 (2026-12-21):** the stock remote cannot drive the vehicle (ECU destroyed). RC and F710 teleop drove on the floor at
> walking pace on 2026-12-20; F710 needs LB held, speed capped at 0.25 m/s by `mitt_real.sh`. **E-stop under motion, coast-down,
> the four authority levels and the loss tests while moving were not done**; USB loss happened once in motion (→ `ESTOP`).
> Gains: steering kp 4, kd 0.15, friction feed-forward 0.12; drive kff 0.3, kp 0.1, ki 0.5 (`6f167bb`); steering sweep and
> floor steps after tuning in the same commit. Joystick → wheel p95 198 ms. [Validation report](validation-report.md).

---

**Previous:** [6. Bench test & calibration](06-bench-test.md) · **Next:** [8. Autonomous bring-up](08-autonomous.md)
