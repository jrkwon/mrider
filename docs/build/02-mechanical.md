# 2. Vehicle Prep & Mechanical

**Goal:** prepare the chassis and mount the steering actuator and encoders mechanically.

Disassemble the necessary trim, find the stock steering motor, the kingpin and the drive hub,
and fit the absolute steering-angle sensor, the drive encoder, and the sensor mast. The steering
actuator is the motor the vehicle came with. Keep the modifications minimally invasive and
reversible.

- **Prerequisites:** Section 1 complete; chassis selected.
- **Specification:** [design/vehicle.md](../design/vehicle.md), [design/dbw.md](../design/dbw.md)
- **Expected outcome:** actuator and sensors mechanically mounted; stock steering still
  reassemblable.

> [!WARNING]
> **Draft — not yet validated on hardware**
>
> Vehicle #1 was torn down on **2026-11-06**, and what that produced is in the **Reference**
> column of each record sheet below — the steering header and its polarity, the drive tap's
> `.250` dimensions. It is a short list. **No bracket or torque figures were measured at all.**
> *(Until 2026-11-09 this also said no teardown photographs were kept. Three were recovered that
> day from the build log and are published under [docs/images/photos](../images/photos/MANIFEST.md);
> they are the ones this page and 01-bom-sourcing already cited.)* The three vehicles went to the teams in the week
> of 2026-11-02, so a reference that is missing now stays missing: see [Reference and Yours](index.md#reference-and-yours). This page gives
> you the procedure and the record sheets; you produce the numbers.

---

## 2.1 Before you take anything apart

**Photograph everything.** Every trim panel, every connector, every cable route, before it
moves. The reversibility requirement means you must be able to put this vehicle back to
factory-stock, and the parent-remote harness routing is not documented by the manufacturer.

Run the [vehicle.md §3 verification checklist](../design/vehicle.md) on the unit you
actually bought — the candidate models in the design doc were evaluated from listings, not
in person. Specifically confirm:

· [how to read the Reference column](index.md#reference-and-yours)

| Check | Expected | Yours | Why it matters |
|---|---|---|---|
| Battery is genuinely 12 V | **12 V `Aroma 6-FM-4.5` VRLA** *(#1)* | | The whole power tree assumes it, and [ADR D-R](../design/vehicle.md#adr-d-r-reversal-to-the-12-v-single-seater-2026-08-08) pinned the class. Confirm yours matches — [vehicle.md §3.1.1](../design/vehicle.md#311-the-traction-pack-from-its-own-label) |
| Two independent rear drive motors | **2** | | [Throttle path](../design/dbw.md#7-throttle-path) parallels them onto the MDDS30's **Right** output |
| Steering column is accessible without cutting | **yes** | | Reversibility principle |
| Column has a stock steering motor, or is hand-turned only | **motor** *(#1)* | | Determines whether the steering tap intercepts an existing motor or adds one |
| Paralleled drive-motor **stall current** | **< 30 A** *(continuous)* | | The MDDS30's rating; 80 A peak, derated with temperature. *Every gate said 32 A until 2026-11-09, which was the board never fitted — [dbw.md §4.1](../design/dbw.md#41-part-substitution-cytron-mdds30-replaces-the-sabertooth-2x32-2026-09-29)* |
| Front wheel travel | **≈ ±22.5°** | | The pinned steering range ([dbw.md §12](../design/dbw.md#12-numeric-interface-contract)) |

> [!CAUTION]
> **Disconnect the battery before disassembly**
>
> The traction pack is live at the motor terminals even with the vehicle "off" on many
> ride-on models. Pull the pack or the main fuse first. On this vehicle that means unplugging the
> pack's own keyed connector, by its housing.
> **Never cut or splice the pack's leads to isolate it**, here or later. The pack is charged in
> place through the vehicle's external charge port, and it has to stay chargeable that way
> ([vehicle.md §3.1.2](../design/vehicle.md#312-charging-the-traction-pack-and-keeping-it-chargeable)).

## 2.2 Teardown

Work in this order and bag-and-tag fasteners by panel.

1. **Remove the seat and body trim** covering the rear motor bay and the steering column.
   Ride-on bodies are typically self-tapping screws into plastic bosses — they strip easily,
   so go slow and do not over-torque on reassembly.
2. **Identify and photograph the stock harness.** You need three interception points, and
   you want to see them before anything is cut or unplugged:
    - the **throttle** leads to the rear motors,
    - the **steering** leads (if a stock steering motor exists),
    - the **12 V pack** output.

   All three leave the stock ECU on **one edge of the module**. The map below was read off the
   `JR1630RX-12V` PCB silkscreen and the manufacturer's own labeled photograph, then traced on
   the vehicle on **2026-11-06**:

   | Socket | Silkscreen | Carries | Found on vehicle #1 |
   |---|---|---|---|
   | **Steering motor** | `M2M3` (`M2± / M3±`) | the steering gearmotor | **brown on `M3−`, blue on `M3+`** — a plain **2-position** plug. The board's footprint holds four pads; **only the `M3` header is fitted** |
   | **Motor** | `M1` | **both rear motors** — **two** contacts, **four** wires: two crimped on each blade. *The paralleling is inside the plug* | right **yellow + blue**, left **green + red** |
   | **Power** | `P1` ⊕⊖ | the traction pack | **— and the power tap does NOT go here.** See the warning below |

   ![The stock ECU's bare board, component side up. The silkscreen along the top edge reads M3- M3+ over M2- M2+ beside a white two-position header, then M1 beside a pair of large solder pads, then P1 beside a minus and a plus pad; JINGRAN TECHNOLOGY is printed across the middle and JR1630RX 20201216 at the lower right, above a yellow multiway connector whose pins are marked H/L, S/F, S/B, VSS and +BA](../images/photos/stock-ecu-pcb-silkscreen.jpg)

   ![The same module installed, lid on, seen from above. Its case reads JR1630RX-12V, Remote Control Car Motor Controller, Supply Voltage DC 12V, Load Current Max 20A. A brown and a blue conductor bend up into a small white two-position connector; below it a wider white connector takes a red and green pair and a yellow and blue pair, four conductors into two positions](../images/photos/stock-ecu-wire-colours.jpg)

   *Vehicle #1, 2026-11-06 ([provenance](../images/photos/MANIFEST.md)). **The silkscreen above is
   what the table was read off.** The second photograph is the same module with the plugs in, and
   it shows the one thing a color list cannot: **which pair enters which connector.** Brown and
   blue go to the small two-position housing — steering. Red, green, yellow and blue go to the
   wider one — **both** rear motors, four conductors on two blades, which is why `M1` is a single
   tap and not two. The colors are vehicle #1's and were traced individually; treat them as a
   sanity check on your own tracing, never as a wiring instruction —
   [03-electrical §3.3](03-electrical.md#33-the-three-taps) says why color is the weakest evidence
   available here.*

   > [!WARNING]
   > **`P1` is on this list because it is on the module, not because you tap there.**
   >
   > The power tap goes at the **battery pack, in the trunk** — upstream of the stock **10 A
   > auto-resetting thermal breaker**, which sits between the pack and this socket. `P1` is
   > *downstream* of it, so tapping here puts **a device that re-closes by itself inside the DBW
   > traction path**: traction could return unannounced, minutes after a thermal trip, with no
   > operator action. [§3.3](03-electrical.md#33-the-three-taps) forbids it and the
   > [failsafe matrix](../design/safety.md#2-failsafe-matrix) has no row for it.
   >
   > *The two pages each said half of this. A map that lists `P1` beside the two taps, and says
   > nothing, is an invitation — the same shape as [`J1`](#the-7-pin-header-is-not-a-tap) further
   > down.*

   **Both authority connectors** — measured and opened on vehicle #1, **2026-11-06**:

   | | Positions | Housing width | Contacts | Carries |
   |---|---:|---:|---|---|
   | Steering `M2M3` | **2** | **8.35 mm** | **pin-and-socket, 3.0 mm pitch** — Micro-Fit 3.0 and its clones | brown `M3−`, blue `M3+` |
   | Drive `M1` | **2** | **16.19 mm** | flat blade **6.3 × 0.8** (`.250`), **the two tabs keyed 90° to each other** | **four wires, two per blade** |

   ![A digital caliper closed across a small white two-position connector housing down in the
   vehicle's loom, its display reading 8.35 mm. Blue, brown, red and yellow conductors run past
   behind it](../images/photos/steering-tap-caliper.jpg)

   ![A digital caliper across a wider white two-position flat-blade housing held in the hand,
   its display reading 16.19 mm. The stock module sits behind, its case lettering ending
   RX-12V](../images/photos/drive-tap-caliper.jpg)

   *Both widths as they were read, on vehicle #1, 2026-11-06. **Neither width is the
   specification** — the blade tap is specified by its tab cross-section and the pin tap by its
   pitch, both set out below. The two figures are here so that the halves cannot be mistaken for
   each other, which is the whole of what the table above uses them for.*

   **The two taps are not the same kind of connector, and they are not specified the same way.**

   | | contact | what identifies it |
   |---|---|---|
   | **Drive `M1`** | **flat blade** (Faston-style) — folded sheet metal wiping onto a tab | **width × thickness** |
   | **Steering `M2M3`** | **pin and socket** | **pitch** — center to center. *A pin has no thickness; asking for one gets no answer* |

   *They therefore cannot be cross-plugged at all — not merely because 8.35 mm and 16.19 mm
   differ, but because a pin will not enter a blade receptacle. This is the strongest form the
   self-enforcing argument in [§3.3](03-electrical.md#33-the-three-taps) takes anywhere.*

   **For the blade tap**, a tab is one flat piece of metal and its **cross-section is the whole
   specification**:

   | | what it is | the values that exist |
   |---|---|---|
   | **width** | the **long side** of that cross-section — across the flat face | **2.8 / 4.8 / 6.3 mm** (`.110` / `.187` / `.250`, named in inches) |
   | **thickness** | the **sheet's own thickness** — face to face | **0.5 or 0.8 mm** |
   | *length* | how far the tab protrudes | *not part of the designation — do not measure it* |

   The inch name gives the **width only**, which is why a part is quoted as `6.3 × 0.8`.

   **Where to put the calipers — and they go in two different places.**

   | | measure it on | why not the other half |
   |---|---|---|
   | **width** | the **female receptacle's entry slot**, long side | the module's tabs sit inside a molded shroud that calipers cannot reach |
   | **thickness** | the **male tab** | **a receptacle has no gap to measure.** It is a spring: the two folded faces rest closed and are forced apart by the tab. Whatever a caliper reads there is the jaws' own pressure |

   *Corrected 2026-11-06 — this page asked for the receptacle's gap, which does not exist.*

   **For the pin tap**, measure the **pitch on the module's header pins**, not on the plug's
   cavities: the pins are solid, so outer-edge to outer-edge minus one pin width gives the
   center distance, while a cavity's molded walls will put you 0.3 mm out. **8.35 mm of
   housing is no help** — a 2-way housing is about 7.8 mm at both 2.5 mm and 3.96 mm pitch.
   **Measured 3.0 mm on vehicle #1, 2026-11-06** — off the socket's cavity centers, because
   the header pins sit too deep for calipers. 3.0 mm single row is **Molex Micro-Fit 3.0**,
   and the mating halves are **both crimp housings** — `43645-0200` with `43030` terminals
   towards the module, `43640-0200` with `43031` terminals towards the vehicle's own plug. Part
   numbers and prices: [01 § tap terminations](01-bom-sourcing.md). **Nothing here is
   wire-to-board** — an earlier reading of this page had the vehicle-facing half as a PCB header
   needing a perfboard mount, and it does not.

   **One fit test covers both halves.** Both meet the *same* board header, so if the bought
   female enters the module, the bought male of that series necessarily accepts the vehicle's
   plug — the argument is written out in [01 § tap terminations](01-bom-sourcing.md). Try the
   female; the module's socket is molded into its case and that is the tight direction.

   **The power tap is the same family as the drive tap** — confirmed on vehicle #1,
   **2026-11-07**. The pack's pigtail ends in a **flat-blade receptacle, the `.250` used at
   `M1`**, so it is a **female** half exactly like the vehicle's own `M1` plug. *That answers
   the family question this page had open since 2026-10-02 and makes one terminal cover two of
   the three taps.*

   > [!CAUTION]
   > **The pack's connector is `M1` exactly — same terminal, same housing, same 90° key — so the
   > power and drive taps CAN be cross-plugged.** Confirmed 2026-11-07.
   >
   > Steering is still safe by construction: a pin will not enter a blade receptacle. The
   > question asked here a revision ago — whether the pack's two contacts might be coplanar and
   > so keyed apart from `M1` — is **answered the unhelpful way.** The `M1` key no longer
   > separates anything; it only separates a plug from itself reversed.
   >
   > **The four wrong matings are not equally bad, and only one of them is severe.** MRider's
   > halves are two male and two female, so four wrong pairs exist:
   >
   > | Plug the wrong half in here | What it builds | Result |
   > |---|---|---|
   > | **relay `30` male → the PACK's receptacle** | relay is at rest, so `30`–`87a` is closed: pack straight into the **stock ECU's motor-output transistors** | **Severe.** This node is upstream of MRider's 25 A fuse *and* upstream of the contactor, so it is **unfused and the E-stop cannot cut it** |
   > | relay `87a` female → the stock ECU's supply lead | battery rail → `87a` → relay → `30` → both rear motors, with no speed control | Vehicle lurches at full voltage — but this lead is **downstream of the contactor**, so the **E-stop stops it** and the 25 A fuse is in the path |
   > | pack-feed male → the vehicle's own `M1` plug | MRider's traction input meets the motors; the pack is unplugged | Dead. Harmless |
   > | pass-through female → the module's `M1` tabs | ECU motor output backfeeds MRider's traction bus | Mostly dead; may stress the ECU output |
   >
   > **What the severe one destroys is the thing this whole connector exercise was protecting.**
   > `#12c`/`#12e` were bought so that **nothing is cut** and the vehicle can always go back to
   > stock — and the stock ECU is what "back to stock" means. *A swap that costs five minutes
   > ends the reversibility promise permanently.*
   >
   > **Restore the property with geometry, not with a label.** Cut MRider's **power-tap pigtails
   > too short to reach the ECU**, and the **drive-tap pigtails too short to reach the pack**.
   > That is the same class of protection the 90° key used to provide, and it survives a tired
   > student at midnight in a way a label does not. Color-code and label as well; order the
   > build so the power tap is fitted and verified before the drive tap is ever opened. But
   > **length is the one that cannot be forgotten.**

   > [!NOTE]
   > **The gender here is the mirror of the drive tap's, and the rating question is already
   > answered.**
   >
   > The pack presents a **receptacle**, so MRider's half facing the pack is a **male tab** —
   > the opposite way round from `M1`, where the module presents tabs. The stock protector lead
   > is therefore male, and MRider's half facing *it* is a receptacle.
   >
   > And the **millivolt-drop measurement this page asked for a revision ago is not needed.**
   > [§1.5](01-bom-sourcing.md#15-connector-and-consumable-list) wanted it because nothing was
   > printed on the connector and no family was known; **`.250` is a family the trade runs at
   > 20–30 A**, against a 25 A fuse. The ceiling is the **conductor**, which is the same
   > conclusion the drive branch reached. *The identification did the work the bench procedure
   > was there to do.*
   >
   > **The pack's half is permanently live** — sealed, no switch upstream — so MRider's half
   > facing it must have **recessed** contacts, not exposed ones. Check the two in hand.

   > [!CAUTION]
   > **Micro-Fit 3.0 is rated about 5 A a circuit, and this motor stalls on purpose.**
   >
   > Steering runs into its end-stops as a matter of course, and the position loop will hold it
   > there. Whatever the stock part is rated for, **measure the steering stall current**
   > ([06-bench-test §](06-bench-test.md)) and check it against the tap you buy before trusting
   > the tap. *The factory's own connector is the evidence that it can be done — not that a
   > generic 3.0 mm part can.*

   > [!TIP]
   > **Faster than measuring: the relays on the shelf are the reference.**
   >
   > An automotive relay's `30 / 87 / 87a` terminals are **6.3 × 0.8**, and
   > [#7](../order-log.md) bought twelve relays. **Measured on vehicle #1 2026-11-06, the drive
   > tap is `6.3 × 0.8` — the same size.** So the relay on the shelf is the gauge: offer the
   > stock plug to a relay terminal, and a firm seat settles it without a caliper.
   >
   > *A fit is not only a measurement — the receptacle that mates that relay is the part to
   > buy, and the MUX needs those receptacles anyway.*

   **They are nowhere near the same size, so they cannot be cross-plugged** — which is the
   property [§3.3](03-electrical.md#33-the-three-taps) relies on to make the taps
   self-enforcing. **That property covers steering against the other two and no longer covers
   all three pairs**: the power tap turned out to be `.250` as well, so see the caution above.

   > [!NOTE]
   > **The drive tap's net map cannot be built wrong — and the thing that can is not a color**
   >
   > `M1` has **two** contacts and **four** wires, so **two wires are crimped onto each blade.**
   > *That is the paralleling, and it lives in the plug.* The two sharing the **horizontal**
   > tab are one net; the two on the **vertical** tab are the other.
   >
   > **You never unterminate that plug.** The relay's `30` leaves on a male tab MRider supplies
   > and enters the vehicle's own female plug on the way to the motors, so the two wires that
   > shared a receptacle still share it afterwards. The pairing is **preserved by construction**.
   > Reading the colors is a cross-check of something the build cannot get wrong, it is per
   > vehicle, and the three need not agree — so it is not a prerequisite for anything. It was
   > never recorded on vehicle #1 and that costs nothing.
   >
   > **What can be built wrong is which net the driver's `+` feeds, and no color shows that.**
   > A plug shows pairing; it never shows polarity. Both nets look identical and the key cannot
   > help, because the error is on the relay side — see
   > [03-electrical §3.4](03-electrical.md#34-wire-the-e-stop-and-mux-first) for the consistency
   > rule, and [07-manual-drive §7.4 step 4](07-manual-drive.md#74-phase-1-rc-only-no-laptop-autonomy)
   > for the check that catches it. It is the one drive-tap error the stock remote cannot reveal:
   > the NC side is wired straight through, so STOCK keeps driving forward while DBW drives back.
   >
   > **And the 90° key means this tap cannot be plugged in reversed.**

   > [!WARNING]
   > **Mark the steering plug's polarity before you unterminate it.**
   >
   > It is a plain 2-position plug, so there is no cavity to mistake — but **nothing on it says
   > which contact was `M3−`.** On vehicle #1 it is **brown `M3−`, blue `M3+`**, read against
   > the silkscreen with the steering header on the left and `M1`, `P1` to its right — *not*
   > the orientation the module sits in on the car.
   >
   > *The board's footprint there holds four pads, `M2±` and `M3±`, and only the `M3` header is
   > fitted. That is why a position labeled for two outputs drives one motor* — and it is a
   > per-vehicle fact: a factory that populated `M3` on this chassis had no reason to be
   > consistent on the next two.

   > [!WARNING]
   > **Do not identify a lead by its color.**
   >
   > On vehicle #1 **blue appears twice** — once in the steering pair and once on the right rear
   > motor. Identify a lead by **which socket it leaves**, and confirm it by **which two wires
   > share a contact**. A color names a strand, not a circuit.

   <a id="the-7-pin-header-is-not-a-tap"></a>**The opposite edge is not a tap.** The yellow 7-pin header (`J1`) carries the thin bundle
   that runs forward to the dash and the headlights, and it is **all logic** — `+BAT`,
   `Power output`, `GND`, `Forward`, `Back`, `High/low speed`. **No motor is on it.** It gets
   mistaken for the steering lead because the dash sits on the steering column; it is not one.

   **Confirming the steering pair** — the stock remote needs a live battery for this. Wheels off
   the ground, power on, work the **steering stick only**, and meter the suspect pair at the ECU
   end:

   | Observed | Verdict |
   |---|---|
   | polarity **reverses** between left and right, pedal does nothing | **steering** |
   | responds to the pedal, stick does nothing | **throttle** |

   Record which polarity drives **left** in the sheet below. A reversed steering tap is the one
   mistake that passes every standstill check — see
   [03-electrical §3.3](03-electrical.md#33-the-three-taps).
3. **Expose the steering column** from the wheel down to the linkage. Note the column
   diameter, its total lock-to-lock rotation, and whether there is a usable flat or
   D-profile for a coupler set screw.
4. **Expose one rear drive-motor shaft.** Only one shaft is instrumented — see
   [ADR C](../design/dbw.md#8-adr-c-drive-distance-encoding) — so pick the more accessible
   one and note which side, because your odometry inherits that side's behavior in turns.

**Record sheet — teardown measurements** · [how to read the Reference column](index.md#reference-and-yours)

| Measurement | Units | Reference | Yours | Method |
|---|---|---|---|---|
| Column diameter | mm | — *(not measured on #1)* | *Not measured (vehicle 2)* | Calipers |
| Column lock-to-lock rotation | ° | — *(not measured on #1)* | *Not measured (vehicle 2)* | Angle gauge on the wheel |
| Road-wheel travel, center → full lock, left | ° | — *(not measured on #1)* | 15.52 (front right wheel, outer) — lines + trigonometry, not an angle gauge, 2026-11-28 | Angle gauge on the tire |
| Road-wheel travel, center → full lock, right | ° | — *(not measured on #1)* | 20.46 (front right wheel, inner) — same method, 2026-11-28 | Angle gauge on the tire |
| Column-to-road-wheel ratio | — | — *(derived)* | *Not measured (vehicle 2)* (column travel not measured) | Derived from the two rows above |
| Drive-motor shaft diameter | mm | — *(not measured on #1)* | *Not measured (vehicle 2)* | Calipers |
| Instrumented side | L / R | — *(your choice)* | *Not recorded* | Pick the accessible shaft; note which side |
| Steering: which header is fitted, and which wire on − | — | `M3`, brown `M3−` / blue `M3+` *(#1)* | *Not recorded* | Read against the silkscreen — step 2 |
| Drive `M1`: which two colors on the **horizontal** tab | — | — *(never recorded on #1, and nothing needs it)* | *Not recorded* | Look into the plug. The pairing is preserved by construction, so this confirms rather than decides |
| Drive: **which net the driver's `+` must feed** for DBW-forward | — | must match STOCK forward | *Not recorded*; DBW forward = car forward, encoder +ticks forward (`eafda41`) | Not visible in the plug — [07 §7.4 step 4](07-manual-drive.md#74-phase-1-rc-only-no-laptop-autonomy) |
| Drive `M1`: tab width × thickness | mm | **6.3 × 0.8** *(#1)* | *Not measured (vehicle 2)* | Width off the receptacle slot, thickness off the tab |
| Steering `M2M3`: **pitch**, center to center | mm | ≈ 2.8 *(#1 — unresolved)* | *Not measured (vehicle 2)* | Across the module's header **pins**, not the plug's cavities. Resolve to 2.50 / 2.54 / 3.00 |
| Steering: polarity that drives **left** (e.g. *blue positive*) | — | — *(in class 2026-11-09)* | *Not recorded*; the firmware mirrors the steering pulse (`kSteerPulseSign` −1, `04b3316`) | Stock remote, wheels off the ground — step 2 |
| Wheelbase (rear axle → front axle) | m | — *(not measured on #1)* | **0.535** (tape, 2026-10-30) | Tape |
| Track (wheel separation) | m | — *(not measured on #1)* | **0.44** front wheel centres (0.37 was the gap between wheels), 2026-11-28 | Tape |
| Loaded wheel rolling circumference | m | — *(not measured on #1)* | | Mark tire, roll one revolution |

The last three rows feed the Ackermann parameters in
[software.md §3.2](../design/software.md#32-ackermann-kinematic-parameters), which are
currently B-MROVER placeholders — treat **every** dimension there as a placeholder until you
have filled this table.

## 2.3 Steering travel decides your angle sensor

*Changed 2026-12-31: the sensor is now a potentiometer. Until then this section described an
AS5600 magnetic encoder ([why it changed](../design/dbw.md#61-decision-2026-12-31-a-potentiometer-on-the-kingpin)).*

The steering angle sensor is a **single-turn potentiometer** (#5) whose shaft is turned by the
**kingpin**, the axis the front wheel steers about. The kingpin turns only as far as the road
wheel does, a few tens of degrees, and it is on the load side of the gearbox and the linkage, so
backlash shows up as measured error instead of hidden bias
([ADR B](../design/dbw.md#5-adr-b-steering-angle-encoding)).

The gate is the travel of that shaft, measured lock to lock. It must be well inside the travel of
the potentiometer you bought. A potentiometer that reaches its end stops following the wheel, or
is forced and breaks. Vehicle 2's covers about 303° over the full reading (calculated from its
calibration, not measured), and its kingpin turns about 36°.

**Use the front right kingpin.** The ROS vehicle interface (`mitt_hardware`) treats the measured
angle as the front right wheel's. A sensor on the left would need that code changed.

Two things must be true of the top of the kingpin, and both were checked on vehicle #1 on
2026-10-16:

1. **It turns with the road wheel.** Put a paint mark on the bolt head and steer.
2. **It spins on the spot.** A head that orbits as the wheel steers is not on the steering axis,
   and it will push the potentiometer's shaft sideways.

**Record sheet — steering sensor shaft** · [how to read the Reference column](index.md#reference-and-yours)

| Item | Reference | Yours |
|---|---|---|
| Kingpin bolt head turns with the road wheel | Yes *(vehicle #1, 2026-10-16)* | Yes (the sensor is coupled to the kingpin top) |
| Head spins on the spot | Yes *(vehicle #1, 2026-10-16)* | *Not recorded* |
| Lock-to-lock travel at the kingpin | **Well inside the potentiometer's travel** *(limit)* | **≈ 36°** (pot 3709 − 3223 counts × 0.07403 °/count) |
| Clear height above the bolt head | 100 mm *(vehicle #1)* | *Not measured (vehicle 2)* |

## 2.4 The steering actuator is the one already fitted

**Nothing is bought and nothing is mounted here.** The vehicle comes with a steering gearmotor
that the parent remote drives. MRider reuses it: the [steering tap](03-electrical.md#33-the-three-taps)
intercepts its two leads, and the motor driver's first channel takes the place of the stock
controller when the relay MUX is energized. The Teensy commands it as a *signed effort*, the
output of the position loop, never as an angle
([dbw.md §2.3](../design/dbw.md#23-why-the-motor-driver-receives-an-effort-command)).

Torque is not in question. The vehicle steers under its rated occupant load, which is about four
times the mass MRider adds ([Order Log, V1](../order-log.md)). **What is not yet known is duty
cycle**: a position loop makes small corrections continuously, and the stock motor was specified
for a child's occasional sweeps. That is tested at
[Stage 1](04-firmware.md#44-stage-1-steering-motor-on-the-bench-current-limited), by watching
the motor's temperature through a sustained hold. A spare stock motor (#4) is bought only if that
test fails.

What you do at this step:

1. **Confirm the motor is there**, and that it steers both ways under the parent remote.
2. **Find its connector and mark polarity** before unplugging it
   ([§2.2](#22-teardown) records which lead drives left).
3. **Measure the winding resistance** at the motor's own two leads, with the motor unplugged:
   several rotor positions, take the lowest, subtract the meter lead resistance. Stall current is
   the traction voltage divided by that resistance. It sizes the steering-branch fuse
   ([03-electrical §3.2](03-electrical.md#32-per-rail-fuse-and-gauge-table)).

**Record sheet — steering actuator** · [how to read the Reference column](index.md#reference-and-yours)

| Item | Reference | Yours |
|---|---|---|
| Stock steering gearmotor present | Yes *(vehicle #1, 2026-10-01)* | Yes |
| Markings on the motor can | — *(not read on #1)* | *Not read* |
| Winding resistance, minimum, leads subtracted | — *(not measured on #1)* | *Not measured (vehicle 2)* |
| Implied stall current | — *(derived)* | *Not measured (vehicle 2)* |

> [!NOTE]
> **If your chassis has no steering motor**
>
> Then you are sizing and mounting one, and the procedure is
> [dbw.md §2.2](../design/dbw.md#22-torque-measurement-procedure-before-sizing-the-gearmotor):
> measure the force at the rim at full load on the surface you will drive on, and buy a gearmotor
> with at least twice that torque. This guide does not carry a bracket design for it.

## 2.5 Mount the absolute angle sensor

This sensor is the authoritative angle source for the entire system
([ADR B](../design/dbw.md#5-adr-b-steering-angle-encoding)). The position loop, odometry and
the behavior-cloning steering labels all inherit its mounting quality.

It is three parts: the **potentiometer**, a **bracket** that holds its body to the chassis, and a
**coupler** that turns its shaft from the top of the front right kingpin.

[![Steering sensing with a potentiometer: the body is held to the chassis by a bracket, the shaft is turned by a coupler on the front right kingpin, and three wires go to 3.3 V, GND and pin 18](../images/steering-pot.svg)](../images/steering-pot.svg)

![Vehicle 2's potentiometer above the front right kingpin: a small black rotary sensor module bolted to a white 3D-printed bracket on the chassis, its shaft pointing down into a coupler on top of the kingpin, with three wires going up](../course/reports/images/vehicle2_steer_pot_kingpin.jpg)

*Vehicle 2, 2026-12-20. **This mount is temporary.** It shows the arrangement, not a finished part.*

> [!WARNING]
> **You have to design this mount** *(as of 2026-12-31)*
>
> There is **no CAD model** for the bracket or the coupler in `cad/`, and no drawing with
> dimensions. The exact potentiometer is not recorded either: the files say a single-turn,
> three-pin rotary sensor module, with no part number, resistance or supplier. Choose the part
> first, then design the mount around it, and commit both so that the next team does not start
> here.

**What the mount must do.** Each line comes from something that happened on vehicle 2 or from how
the sensor works:

- **Shaft on the kingpin axis**, turning **1:1** with the road wheel. No tolerance has been
  measured. Check that nothing is pushed sideways from lock to lock.
- **Body fixed to the chassis**, not to anything that steers, and rigid.
- **A coupler that cannot slip and has no play.** Vehicle 2's came loose and moved the zero by
  about 5°. Its remaining play still changes the reading at a lock by 0.2–0.6°, depending on how
  hard the wheel is pushed.
- **Both locks clear of the ends of the potentiometer.** The firmware rejects raw readings of 40
  and below or 4055 and above. Clamp the body so that straight ahead reads near the middle of the
  range, 2048.
- **Nothing touches the module, the coupler or the wires** anywhere between the locks.
- **Strain relief on the wires**, so that a pull never reaches the solder joints. A wiper wire that
  comes off may not raise a fault ([safety.md §2, row 9](../design/safety.md#2-failsafe-matrix)).
- **Removable without cutting or drilling stock parts**, so the vehicle can go back to stock.

**Fit it in this order:**

1. Wire the potentiometer to the signal board ([§3.5.2](03-electrical.md#352-sensor-runs-both-are-long-both-pass-a-motor-neither-is-5-v)) and run the `pot_check` bench sketch.
2. Set the front right wheel straight. Turn the potentiometer until it reads near 2048, then fix
   the coupler.
3. Fix the body to the bracket and the bracket to the chassis.
4. Turn the steering slowly from lock to lock and back. The reading must change smoothly, without
   a jump, and return to the same values.
5. Push the wheel against each lock and let go. Note how much the reading changes: that is the
   play in the coupler.
6. Record both lock readings below. **Measure both locks and the zero again whenever anyone has
   touched the mount.**

**Record sheet — steering sensor mount** · [how to read the Reference column](index.md#reference-and-yours)

| Item | Reference | Yours |
|---|---|---|
| Potentiometer: maker, part number, resistance, travel | — *(not recorded on any vehicle as of 2026-12-31)* | *Not recorded (vehicle 2)*; about 303° over 0–4095, calculated |
| Raw reading, straight ahead | near **2048** *(target)* | **3503** (zero stored 2026-12-20) |
| Raw reading at full left lock | **41 to 4054** *(limit)* | **3709** |
| Raw reading at full right lock | **41 to 4054** *(limit)* | **3223** |
| Change when the push on a lock is released | **0** *(target)* | 0.2–0.6° |
| Spread at rest, `pot_check` | — *(not built on #1)* | 2–4 counts |

*The values in the last column are vehicle 2's. They describe one potentiometer on one kingpin and
must not be copied.*

Route the cable away from the steering motor's leads
([03-electrical §3.5.2](03-electrical.md#352-sensor-runs-both-are-long-both-pass-a-motor-neither-is-5-v)).

### 2.5.1 The magnetic encoder (superseded, kept as an option)

> [!IMPORTANT]
> **Skip this section if you are building the vehicle.** This was the design until 2026-12-31. All
> three teams of Fall 2026 tried it and none got it working: the signal was too weak, and the gap
> between magnet and sensor was hard to keep constant
> ([dbw.md §6](../design/dbw.md#61-decision-2026-12-31-a-potentiometer-on-the-kingpin)). It also
> needs different wiring and a firmware setting (`SteerSensor::kAs5600`).

The magnetic encoder is two parts: a **cap** that carries the magnet on the kingpin bolt head,
and a **bracket** that holds the AS5600 over it.

[![Steering sensing: the magnet cap on the kingpin bolt head, and the AS5600 on a chassis bracket
facing it across a small air gap](../images/steering-sensing.svg)](../images/steering-sensing.svg)

**The cap** is [`cad/steering_magnet_cap.scad`](https://github.com/jrkwon/mrider/blob/main/cad/steering_magnet_cap.scad).
It locates on the six flats of the hex head, so it centers itself and nothing on the vehicle is
drilled.

1. **Measure the bolt head.** `HEAD_AF` is the distance across the flats. `STACK_H` is the height
   from the **top face of the washer** to the very top of the bolt, including the small raised
   pip. Too shallow and the cap rocks on the pip; too deep and it pushes past the washer onto
   something that may not turn with the wheel.
2. **Set both in the model and print it**, magnet face down: PETG, 0.2 mm layers, 4 perimeters,
   40% infill, no supports.
3. **Bond the magnet** from the AS5600 kit into its pocket with thin cyanoacrylate, after
   degreasing with isopropyl alcohol. It is a slip fit: do not press a 1.6 mm neodymium disc into
   a tight pocket, because it chips. The magnet is diametric, so its orientation does not matter.
4. **Push the cap onto the bolt head by hand.** It should need a push and come off with a pull.
   No adhesive on the bolt, ever: the cap comes off to return the vehicle to stock.

**The bracket has no model** *(as of 2026-11-29)*. What it must do:

- hold the AS5600 breakout with the chip **on the kingpin axis**, within about 0.25 mm;
- face the magnet across **0.5 to 3 mm**;
- be fixed to the **chassis**, not to anything that steers;
- be rigid. A sensor body that can move under vibration produces a slow calibration drift, which
  is the failure the absolute sensor was chosen to avoid.

**Set the air gap by reading the sensor, not by eye.** With the `as5600_check` bench sketch
running, adjust the gap until the AGC value sits near mid-scale, which is about 64 on a 3.3 V
board. Then turn the steering lock to lock and confirm the angle never wraps.

**Record sheet — magnetic encoder mount (option only)** · [how to read the Reference column](index.md#reference-and-yours)

| Item | Reference | Yours |
|---|---|---|
| Bolt head across flats, `HEAD_AF` | 13.3 mm *(vehicle #1, an M8 head)* | *Not measured (vehicle 2)* |
| Washer top to bolt top, `STACK_H` | — *(not measured on #1; the model's 8.0 is a placeholder)* | *Not measured (vehicle 2)* |
| Magnet diameter × thickness | 4.04 × 1.63 mm *(the kit's magnet, 2026-10-26)* | *Not recorded* |
| Air gap at mid-scale AGC | — *(not built on #1)* | *Not measured*; no gap gave a mid-scale AGC |
| AGC reading at that gap | **40 to 90** *(target, 3.3 V supply)* | **128** (saturated, magnet weak), session median 96, I²C 100%, 2026-12-10 → **AS5600 replaced by a potentiometer** ([report §4.2](../course/reports/vehicle2.md)) |

## 2.6 Mount the drive-shaft encoder

> [!WARNING]
> **This section used to describe the mrover shaft-adapter method. You cannot do it on this
> vehicle, and following it will waste a teardown.** It called for a 3.15 mm → 5 mm adapter onto
> the drive-motor shaft with the encoder bracketed to the motor mount. This vehicle's motor has a
> **2 mm shaft carrying a pinion straight into a sealed gearbox** — there is no shaft to couple to
> and no face to bracket against. That is exactly why
> [§1.2.3 branches A and B](01-bom-sourcing.md#6-drive-encoder-what-to-actually-buy) were closed and
> **Branch C** taken. *Corrected 2026-10-06.*

Measure at the **gearbox output hub** instead — 1:1 with the wheel, which is better than the motor
shaft was going to be. The buildable form is specified in full at
[§1.2.3](01-bom-sourcing.md#6-drive-encoder-what-to-actually-buy); the mechanical work here is:

1. **Pull the wheel.** The carrier is a one-piece ring and goes on over the hub.
2. **Print the fit mule first** (`PART = "gauge"` in `cad/drive_encoder_carrier.scad`), fit it,
   refit the wheel and **turn one revolution**. Nothing may touch. Do not populate a carrier with
   magnets until a mule has passed on that vehicle.
3. **Fit the carrier** so the three grub screws seat on **lobe crests**, and tighten them in
   rotation, a turn each, so the ring centers itself. The hub diameter is measured across crests
   and the M3 × 8 screw is sized to reach one. A screw that keeps winding in without going tight
   is heading into a valley: back it out, rotate the ring, and try again. *(Until 2026-11-29 this
   step said to seat them in the gaps, which the model withdrew.)*
4. **Bracket the two Hall latches to something that does not turn**, with both sensors in one
   printed part so their **6.80 mm** spacing is fixed by construction rather than by assembly.
5. **Route the encoder cable away from the motor leads.** Encoder lines next to a PWM'd motor pick
   up noise that reads as phantom ticks.

**Concentricity still matters, and the mount now supplies it** rather than asking the builder for
it: the carrier is centered by three screws on a round hub, and the bracket clamps the gearbox
housing nose, which is concentric with the axle. A carrier that runs out produces periodic tick
errors that alias into odometry — the same failure the old shaft-adapter note warned about, from a
different cause.

**Direction comes from quadrature, so the two sensors are not optional** and neither is the
**latch** type — [§1.2.3](01-bom-sourcing.md#6-drive-encoder-what-to-actually-buy) explains why a
Hall *switch* cannot do this job.

> [!NOTE]
> **You are instrumenting one motor of a paralleled pair**
>
> This is a known, documented limitation, not a mistake. Motor-shaft measurement inherits
> gearbox backlash, wheel slip, and differential wheel speed in turns. The EKF fuses it
> with the IMU to bound drift, and step 6's roll-out calibration bounds the scale error.
> See [ADR C consequences](../design/dbw.md#8-adr-c-drive-distance-encoding) — this is
> worth understanding now, because it is why nobody should expect raw wheel odometry to
> close a loop.

## 2.7 Mount the sensor mast and compute

Camera and LiDAR mounting geometry comes from
[sensors.md §5](../design/sensors.md#5-mounting-mast-concept). Two mechanical constraints
matter at this stage:

- **Rigidity.** Extrinsics calibrated in step 6 are only valid while the mast holds its
  geometry. A mast that flexes under acceleration invalidates the camera↔LiDAR projection.
- **Reachability.** You will re-seat USB connectors more often than you expect during
  bring-up. Do not bury them.

The laptop rides on its own battery and is not wired into the 12 V system in v1
([safety.md §5](../design/safety.md#5-power-rail-isolation-and-brownout-protection)) —
mechanically, it just needs a secure, ventilated place to sit.

### 2.7.1 What this stage actually builds

> [!IMPORTANT]
> **The seat is a lid over the battery bay. Build a better lid.**
>
> ![Seat removed: the traction battery and stock controller sit in an open bay whose walls finish in a continuous flat rim; the plywood equipment plate becomes its lid, bearing on that rim rather than on four molded bosses, with the mast on top and vent slots cut through](../images/cockpit-zones.svg)
>
> [vehicle.md §3](../design/vehicle.md) records that this chassis has **no flat deck** — the seat is
> the only flat area, it comes out, and an **equipment plate** takes its place. What it does not say
> is what the seat was sitting *on*, and this section guessed twice before the teardown photograph
> of 2026-10-19 settled it.
>
> **Lift the seat and the traction battery and the stock controller are sitting in an open bay whose
> walls finish in a continuous flat rim.** The contour that looked like a molded plinth belonged to
> the seat pan, not to the vehicle.
>
> ![The photograph that settled it: the seat lifted off, looking down into the open bay. The traction battery sits on the floor of the bay with the stock controller beside it and the charge pigtail running between them; the bay walls rise to a continuous flat rim all the way round, with no molded bosses standing up out of it, and the steering wheel and footwell are visible at the right](../images/photos/battery-bay-under-seat.jpg)
>
> *Vehicle #1, 2026-10-19 — the photograph this paragraph cites
> ([provenance](../images/photos/MANIFEST.md)). The bay's dimensions were measured separately and
> are in the record sheet below; do not scale them off this.*
>
> **So the equipment plate is simply that bay's lid — and that is both simpler and stronger.** One
> rectangle, one cut, one measurement, and the four individually-measured printed standoffs
> disappear, because the rim is already one flat plane.
>
> **The structural reason is the better one.** A plate carried on four molded bosses takes the
> whole mast moment as **pull-out on two of them**, which is the failure this chassis invites. A
> plate **bearing on a continuous rim** takes one side of that moment as **compression along a
> plastic edge — which is where plastic is strong** — and only the lifting side reaches a fastener
> at all. Simpler and stronger at the same time is rare; take it.
>
> **Keep the base rail.** The rim fixes the anchoring; the rail stops the post foot crushing
> a local patch of 12 mm plywood. Its length is set in [§2.7.2](#272-the-layout-and-the-cut-plan).
>
> **Three rules, from what the bay turned out to contain.** *(D8, D9 and D10, answered 2026-10-19.)*
>
> 1. **The lid stops AT the rim on every edge — no overhang.** There is an **external charge port
>    on the wall between the bay and the footwell**, so the bay never has to be opened to charge —
>    *as long as nothing covers that port*. Overhang the footwell edge and the charge port ends up
>    buried under a plate with a mast bolted to it. The same applies on the floor: **do not park the
>    MDDS30 in the plug's approach.** The full set of charging rules, including *never splice the
>    pack's leads*, is in
>    [vehicle.md §3.1.2](../design/vehicle.md#312-charging-the-traction-pack-and-keeping-it-chargeable).
> 2. **Put the vent opening directly over the controller.** The bay is now a thermal enclosure and
>    needs venting anyway — and the **controller's top is flat and flush with the rim**, which would
>    otherwise mean the lid lands on it. A controller is an electronic part, not a structural one.
>    **One cut solves both**, and it puts the venting exactly where the heat is made. The battery
>    has spare depth above it and needs nothing. **Keep the base rail over the battery side**, so no
>    load path reaches the controller at all.
> 3. **Build the loom with connectors, not splices.** There is **no breaker or switch inside the
>    bay**, so with the charge port external the bay needs no routine opening and **the mast on the
>    lid is confirmed**. This is now good practice rather than a requirement — but
>    [§2.8](#28-confirm-reversibility) already forbids cut stock wiring, so it costs nothing.
>
> **The footwell keeps one job: the MDDS30.** 102 × 97 × 42 mm, 260 g, wants open air, and is
> awkward to enclose anywhere — while the footwell is flat, low and otherwise empty.

Five parts, in this order. **Nothing is cut or printed before
[V4](../order-log.md) is filled in** — the drive encoder cost four wasted
prints and 20 g of filament by designing to a hub diameter nobody had measured across.

| Order | Part | Made from | Gated on |
|---:|---|---|---|
| 1 | **Bay lid** — the equipment plate | 12 mm birch plywood, rim to rim, **vent opening over the controller** | V4 **D3**, **CC** |
| 2 | **Mast + base cross + 4 pillars** | 2020 T-slot profile on the lid; pillars printed PETG | V4 **D2**, **D11a–c**, **D12**, **D13** |
| 3 | **LiDAR mount** | printed PETG, clamps to the 2020 T-slot | V4 **L1–L3** |
| 4 | **Camera mount** | printed PETG, clamps to the 2020 T-slot, ~10–15° down | V4 **C1–C3** |
| 5 | **Two enclosures** | printed PETG, heat-set M3 inserts from [#14](../order-log.md) | V4 **E1–E8**, plus #7 and #8 in hand |

**The mast is extrusion, not a print.** A 0.65 m printed tube delaminates along its layer lines
under exactly the bending load a mast sees, and that flex lands straight in the camera↔LiDAR
extrinsics the bullet above calls load-bearing. The T-slot earns its place twice over: sensor height
becomes adjustable **without reprinting a bracket**, which matters over sixteen weeks.

**The plate is plywood, not aluminum or print.** A 30–40 cm span is past most printer beds, and a
split plate puts a glue joint directly under the mast base. Plywood also takes the **vent slots**
the bay now needs with a jigsaw rather than a milling setup. Plywood is re-drillable on the bench
with a cordless drill, which is what a cohort of thirteen moving the layout actually needs, and it
damps better than aluminum — relevant because vibration is an IMU and camera problem here, not a
comfort one.

**Two enclosures, not one** — power (contactor, relay MUX, fuses, XT60, logic battery, UBECs) and
logic (Teensy, RC signal MUX, receiver). The rail isolation in
[safety.md §5](../design/safety.md#5-power-rail-isolation-and-brownout-protection) is currently a
claim in a document; two boxes make it something you can see without a meter, and they keep a 30 A
PWM harness out of the box students open every week.

> [!WARNING]
> **The motor driver goes in neither box.**
>
> The MDDS30 dissipates into a heatsink. Enclose it and the heatsink does nothing. It mounts in
> **open air on the plate**, under a vented guard that stops a dropped spanner reaching the
> terminals — a guard, not a case.

### 2.7.2 The layout and the cut plan

![Sensor mast layout: a 500 mm 2020 post on a 250 mm fore-aft base rail bolted through the plywood plate, the LiDAR on a printed cap at the top of the post so the scan plane is clear of the mast, and the camera on a 150 mm forward boom pitched 12 degrees down; alongside, how one 900 mm length is cut into post, rail and boom, and why a post beside the LiDAR leaves a permanent blind sector](../images/sensor-mast-layout.svg)

**A 700 mm and a 600 mm length of T-slot profile per vehicle. Three cuts, ₩9,100.**

**This table is the cut list.** The figure above and the two fit-check notes below it were drawn
for earlier plans (one 900 mm length, a 250 mm rail, then a 210 mm rail) and still show those
numbers. They record how the sizes were reached. Cut to the table.

| Piece | Length | From | Job |
|---|---:|---|---|
| **Post** | 500 mm | the 700 | vertical; carries everything |
| **Camera boom** | 150 mm | the 700 | horizontal, forward, at ~380 mm |
| **Fore-aft rail** | **165 mm** | the 600 | **continuous**; the post stands on it, **T-slot up** |
| **Lateral stubs ×2** | **125 mm** | the 600 | **butted against the rail's left and right faces** at mid-length |

> [!IMPORTANT]
> **Re-derived for the 320 × 215 lid — do not cut to the older 190/140 figures**
>
> Those were sized when the seat screws were believed to be a **300 × 190 rectangle**. They are not:
> there are **two fixings, both at one edge**, at (10, 25) and (310, 25). So the base is set by the
> **lid's edges** instead, at **25 mm of edge distance for every bolt** in 12 mm plywood:
>
> - lateral: bolts at **±135** → span **270** → stub = (270 − 20) ÷ 2 = **125**
> - fore-aft: bolts at **±82.5** → rail = **165**
>
> **±82.5 lands the rail's ends on the same line as the two seat screws**, which is luck rather
> than design, but take it. **415 mm of the 600 is used; 185 spare.**

That leaves **235 mm spare per vehicle** — 50 off the 700 and 185 off the 600, enough for a second
stub if a cut goes wrong.

> [!IMPORTANT]
> **Fit check against the measured bay — the first numbers did not fit**
>
> ![The measured bay, 370 by 210, drawn to scale with the proposed 250 by 250 base ghosted over it showing 20 mm hanging off each fore-aft edge, and the corrected 210 by 300 base whose lateral tie-downs land exactly on the existing seat screws](../images/bay-fit-check.svg)
>
> **Measured 2026-10-20: the bay is 370 × 210 × 130 deep**, the body rim sits **130** above it, the
> **seat screws are 300 apart laterally**, and the **spare battery holes 100 apart**.
>
> ![The bay photographed from above with the measurements drawn on in yellow: 37 cm along its length and 21 cm across, 30 cm between the seat screws, 10 cm between the spare holes, and 13 cm twice for the depth of the bay and the height of the body rim above it. The stock controller lies flat at the left, the traction battery stands at the center with its red connector, and the steering wheel is at the lower right](../images/photos/battery-bay-measured.jpg)
>
> *Vehicle #1, 2026-10-20, with the measurements marked at the time
> ([provenance](../images/photos/MANIFEST.md)). **Your bay is one of three** — check yours against
> the figures rather than assuming them.*
>
> **A 250 mm fore-aft rail does not fit a 210 mm bay** — 20 mm hangs off each edge and the end bolts
> land on nothing. **Rail 210, stubs 140: a 210 × 300 base.**
>
> **The rotation pays twice.** The lateral span goes **up** from 250 to 300, and at 140 the stubs
> put their tie-down bolts **exactly on the existing seat screws** — no new holes in that direction.
> The rail's ends then land on the bay rim, where the lid is supported anyway. **The purchase does
> not change**; only the cuts move.
>
> **The lid was never oversized.** It is the size of the opening it covers, ~390 × 230 with the rim.
>
> **At these spans:** a 1 g curb strike is **±13 N fore-aft, ±9 N lateral** — nothing. A 10 kgf lean
> is **±257 N and ±180 N**. The short direction is also the loaded one, which is why the continuous
> rail stays fore-aft — and why **NOT A HANDLE** still earns its label.

> [!CAUTION]
> **Buy only from the listing titled `DF2020 … 프로파일`. The same seller also lists `앵글 DAB 2020`.**
>
> The second is an **L-angle**, not a T-slot extrusion. It is cheaper per millimeter, carries the
> same `DF2020-xxxmm` part numbers, and appears in the same search results — and it is **useless
> here**: no T-slot means no T-nuts, no sliding brackets, and no way to clamp the boom.
>
> **This caught us.** The first sourcing pass quoted ₩6,460 for 1000 mm and ₩1,690 for 200 mm and
> built an argument on the "non-linear price ladder" those implied. Both were the angle. The ladder
> was not irregular; it was **two different products read as one**.
>
> The profile lengths actually listed are **50 · 80 · 100 · 300 · 600 · 700 · 900 mm**. The 200, 400,
> 500 and 1000 mm entries are **angle only**, which is why the cut list above uses 700 + 600.

Aluminum 2020 cuts with a hacksaw and a miter box. **File each cut square** — a post that meets
the rail out of square puts the whole mast out of plumb, and the camera pitch is then wrong by
whatever the error is.

> [!IMPORTANT]
> **The base is a cross, not a rail — because one rail is stiff fore-aft and floppy sideways**
>
> ![Plan comparison: a single fore-aft rail gives a 250 mm base front-to-back but only the 40 mm of its corner-bracket arms side-to-side, against a coplanar cross of one 250 mm rail plus two 115 mm stubs that gives 250 mm in both directions, with four corner brackets at the post foot instead of two](../images/mast-base-cross.svg)
>
> A single rail ties the post to the lid at two points **250 mm apart fore-and-aft** — a proper
> base. Sideways it ties it to nothing: the post is held only by the **~20 mm arms of its corner
> brackets**, which against a 500 mm post is a **25 : 1 lever**.
>
> **The fix is two 115 mm stubs butted against the rail's left and right faces at mid-length.** All
> three pieces stay **coplanar** at 20 mm, so the post still stands on the rail and the two extra
> corner brackets land on the stubs' top slots exactly as the fore-aft pair land on the rail's. The
> base becomes **250 × 250 mm, four tie-downs, four brackets at the foot.**
>
> **115 is `(250 − 20) ÷ 2`** — the span, less the rail's own 20 mm width, halved.
>
> **One 250 and two 115s, not two 250s. That is not a shortfall in the cut list.** Two continuous
> 20 × 20 bars **cannot occupy the same 20 mm layer where they cross** — they would have to be
> stacked, which lifts the post 20 mm and strands the lower pair of brackets 20 mm below the post's
> foot. **Exactly one of the two directions has to be split**, which is why the cut list reads
> `250 · 115 · 115`.
>
> **So the base is symmetric in SPAN but not in CONSTRUCTION, and the softer direction is chosen
> rather than inherited.** Both directions reach their tie-downs 125 mm from the post axis, so the
> lever arms match. But fore-aft the post stands on **unbroken metal**, while sideways the load
> passes through **two bracket joints**. The brackets are strong enough — 216 N through a pair of M5
> is nothing — but a bolted joint is never quite as stiff as a continuous beam.
>
> **The continuous member goes fore-aft because that is where the loads are:** braking and curb
> strikes act front-to-back, and the camera boom overhangs forward, so its mass is a *standing*
> fore-aft moment. Cornering is the only lateral case, and this vehicle corners at walking pace.
>
> **Four 115 mm arms would be perfectly symmetric — and strictly worse**, because then all four
> joints are brackets. This arrangement makes two of them unbroken metal for the same part count
> and the same price.
>
> **Symmetry is the point, not elegance.** This mast exists to hold the camera↔LiDAR geometry
> still, and **vibration is omnidirectional** — a ride-on drivetrain buzzes in every axis at once.
> A base stiff in one plane and soft in the other does not halve the problem, it **hides** it: the
> image smears more in one direction than the other, which reads as a lens or calibration fault
> rather than as a loose mast. That is a miserable thing to debug in week eleven.
>
> The whole fix costs **₩8,550 across three vehicles.**

#### Fastener schedule — the whole mast, per vehicle

**The AL brackets never touch the plywood.** They join **profile to profile**; the profile is bolted
to the lid **directly**, through a T-nut in its own bottom slot. Those are two different joints with
two different bolts, and conflating them is what the question below kept catching.

| Joint | Fastener | Into | Qty |
|---|---|---|---:|
| Post ↔ rail / stubs — **4 corner brackets** | **M5 × 10** | T-nut in each slot | 8 |
| Stub ↔ rail — **2 brackets** | **M5 × 10** | T-nut | 4 |
| Boom ↔ post — **2 brackets** | **M5 × 10** | T-nut | 4 |
| **Rail and stub ends → lid**, from below | **M5 × 20** | T-nut in the profile's **bottom** slot | 4 |
| **Lid → pillars**, from above | **M5 × 20** | nut captive in the printed pillar | 2 |
| | | **T-nuts in slots** | **20** |
| | | **M5 × 10** | **16** |
| | | **M5 × 20** | **6** |

**The ×10s come out of the set already bought** — its M5 bolts are fine, only its nuts were the
wrong family. **Only the ×20s had to be ordered**, because that set stops at 12 mm.

> [!TIP]
> **If the blind nut annoys you, brackets are the alternative at the lid too**
>
> Bolting from below into a T-nut means **driving a bolt into a nut you cannot see**, because the
> rail is sitting on the lid. It is standard practice and a screwdriver through the hole lines the
> nut up — but **four more brackets per vehicle (₩1,600) makes both ends of that joint visible**:
> one leg into the profile's side slot, the other flat on the lid with a nut on top.
>
> It costs ~20 mm of lid width beside each rail end. **Decide it at the first build, not on paper.**

> [!NOTE]
> **Every bolt on the mast base is M5 × 20 — and the length is counted, not guessed**
>
> Measured **under the head**: penny washer ~1.5 + plywood 12 + the profile's slot lip ~2 + nut
> engagement ~2 = **17.5 mm**. ×20 leaves 2.5 mm protruding into a slot cavity ~10 mm deep, so it
> cannot bottom out. **A ×12 does not even cross the lid.**
>
> **The pillar bolts are the same length, because the pillars stand BESIDE the rail.** The battery's
> spare fixing holes are three per *side*, so the bolt drops from **above** — through the lid into a
> nut captive in the pillar's printed top, 12 + 4 = 16 mm. *An earlier note here worried about a
> 100 mm run through rail, lid and pillar; that only existed because the pillars were drawn under
> the rail, where no bolt could have reached them from either direction. The geometry was wrong,
> not the fastener.*
>
> **Six per vehicle:** four tie-downs at the rail and stub ends, driven from below, and two pillar
> bolts driven from above.

> [!TIP]
> **Load spare T-nuts into every slot at assembly — they are ₩40 each**
>
> A slide-in nut slides freely along its slot once it is in. **That is the adjustability this build
> bought extrusion for**: raising the camera is *loosen, slide the bracket with its captive nuts,
> re-tighten* — no new nut is ever introduced. **But a nut cannot be added to an assembled joint**,
> so put in more than the drawing needs: **about 30 per vehicle against the ~20 in use.**
>
> **And a loose nut in a vertical slot falls out of the bottom.** Load the post's nuts, then
> immediately snug the lowest bracket to trap them.

**Eight corner brackets per vehicle.** Four at the post foot — **front, rear, left and right** —
two tying each lateral stub to the fore-aft rail, and two at the boom joint, above and below, which
is what stops the camera drooping and twisting. The rail and the stubs need no brackets to the lid:
they bolt **down through the plywood into T-nuts** in their upward slots, four tie-downs in all,
which is both stronger and easier to move later. The LiDAR needs none either — a printed cap slides
onto the post's top end and carries its bolt pattern.

> [!IMPORTANT]
> **Stand the mast on the four spare battery-fixing holes**
>
> ![Bay interior: the battery held by a strap that uses only one of the three screw holes molded into each side, leaving four spare that form a rectangle; a section showing printed pillars standing on those holes and reaching the lid's underside, through-bolted so the load runs bolt, pillar, boss, chassis](../images/battery-bay-layout.svg)
>
> *(An earlier revision of this section claimed the bay had two fore-aft supports. **It does not** —
> that was misread from a photograph. What it has is better.)*
>
> **Three screw holes are molded into each side of the battery recess, and the retaining strap uses
> only one of them per side. Four are spare**, and they form a rectangle straddling the battery.
>
> **These are the only points inside the bay engineered to hold something against vehicle motion**,
> and they sit where the mast actually stands. So use them: **printed PETG pillars rise from the
> spare holes to the underside of the lid, and the base rail is through-bolted** — one bolt from the
> top runs rail → lid → pillar → boss.
>
> **But they are local support, not the mast's couple — corrected 2026-10-20.** The spare holes
> measure **100 mm apart**, and a 54 N·m moment across 0.1 m is **540 N a side**, which would strip
> a molded boss. What the pillars actually buy is that **the lid cannot dish under the post** and
> the post gets a hard footing straight onto chassis. **The couple that resists the mast is still
> the rim in compression plus the perimeter bolts in lift** — which is what §2.7.1's lid-on-a-rim
> argument said before the pillars were ever proposed. Claiming the load path ran through them was
> wrong, and the measurement is what showed it.
>
> **D12 — depth from the rim plane to each boss face**: the pillar heights, and they need not be
> equal. Measure all four.
>
> **Do not disturb the strap's own screw, and check the battery can still come out.** A pillar that
> blocks the battery's lift-out path has traded one problem for a worse one.
>
> **Cover the vent opening with a printed louvre, not a bare hole.** This vehicle goes outdoors, and
> the opening sits directly over the stock controller.

> [!IMPORTANT]
> **The LiDAR goes on TOP of the post, and the camera below it on the boom — the reverse of
> [sensors.md §5](../design/sensors.md#5-mounting-mast-concept)'s ordering**
>
> That section puts the camera at the top and the LiDAR below it. **It also gives the reason — the
> body and mast tube should "occlude as little as possible" — and the reason beats the ordering.**
>
> A post running past the side of a LiDAR subtends a **permanent blind sector of roughly 20°**: a
> 20 mm post at ~55 mm from the scan center. It is in every scan, every map and every costmap, and
> it points backwards, which is where you most want to see while reversing. Put the post **under**
> the scan plane instead and the occlusion is **zero** — the mast simply ends below the sensor.
>
> The price is camera height: **~390 mm instead of ~550 mm.** That is acceptable because the
> camera's height only has to be **fixed and recorded**, not maximized — §5's own warning is that a
> policy trained at one height does not transfer, which is an argument for writing the number down,
> not for making it large. At 390 mm and 12° down the optical axis meets the ground at ~1.8 m, so
> the 2–8 m band §5 asks for is still well inside the frame.
>
> **Record the final heights in [calibration.md](../design/calibration.md)** before the first
> behavior-cloning dataset is captured.

> [!WARNING]
> **The seat bolts thread into body plastic — confirmed 2026-10-19. Label the mast NOT A HANDLE.**
>
> Run the numbers rather than guessing. 0.5 kg of sensors at 0.555 m hitting a curb at 1 g is
> **2.7 N·m**; across the 250 mm base rail that is **±11 N, about 1 kgf per end** — a molded boss
> shrugs it off. One adult leaning **10 kgf** on the mast top is **54 N·m**, which is **±216 N or
> 22 kgf of pull-out per end**, and that is what tears a boss out of a molding.
>
> **Driving is not the hazard. Handling is.** So the response is three cheap changes rather than a
> heavier mast — the **250 mm base rail** (a couple, not a point load), a **plate that extends past
> the seat bolt pattern** so it bears on the tub shell in compression, and **large backing washers**
> under the plastic. Then the rule that follows from the second number: never lift, push, drag or
> park the vehicle by the mast, and put a label on it saying so where a student will read it.

### 2.7.3 The lid

![The lid drawn to scale at 320 by 215 mm with the two existing seat screws at 10,25 and 310,25, the mast base of a 165 mm fore-aft rail and two 125 mm lateral stubs, four bolts in the rail whose middle pair pass through into printed pillars on the spare battery bosses, and sections showing why two fixings along one edge let the lid hinge up at the other](../images/lid-design.svg)

**The lid is a plain rectangle: 320 × 215 mm, 12 mm plywood.** The 370 × 210 measured earlier
included the body's **curved raised ends**; excluding those, a 320 × 215 rectangle drops straight in
and covers the opening. No template, no tracing — a saw cut.

**Cut four, not three.** Thirteen students, sixteen weeks, and one lid will be ruined. Four stack in
a 320 × 860 column of a 600 × 1200 board, so 280 × 1200 of offcut survives for enclosure backing and
test pieces.

> **If a cut comes out a millimeter proud, sand it.** A millimeter undersize is harmless — the rim
> is 10–20 mm wide, so the lid still bears. **Oversize is the only error that stops it dropping in.**

> [!WARNING]
> **The vehicle gives only TWO fixings, and both are on one edge**
>
> They sit at **(10, 25)** and **(310, 25)** — 300 apart, along a single edge. That is **half a
> hold-down**, and it matters because of how a lid on a rim actually works: it needs **compression
> on one side and tension on the other**. The rim supplies compression everywhere. **Tension needs a
> fastener**, and there are two, both at one end.
>
> Lean the mast **away** from them and the screws take it. Lean it **toward** them and the far edge
> **hinges up with nothing there.**
>
> **The fix costs nothing: the two spare battery bosses become the second anchor pair.** The rail
> takes **four bolts** — its **ends** into the lid, 165 apart, which is the couple that resists the
> mast; and its **middle pair** down through the lid into printed PETG pillars standing on those
> bosses, which is what stops the hinge. That finally gives the bosses a job their 100 mm spacing
> can actually do: **holding a lid down, not resisting a moment.**

> [!IMPORTANT]
> **Orientation is load-bearing: fit the lid with the two screws at the REAR**
>
> The camera boom overhangs forward, so the mast carries a **permanent forward-tipping moment**.
> Forward lean presses the front edge onto the rim and **lifts the rear** — which is exactly where
> the two screws are. Fitted the other way round, that standing load rides on the pillars all day,
> every day, instead of on steel-threaded fixings the vehicle already provides.

**Base, re-fitted to the lid: rail 165, stubs 125 — a 165 × 270 base**, which keeps **25 mm of edge
distance** for every bolt in 12 mm plywood. Penny washers under all of them.

**Mast centered, both ways**, and the reasons still agree: laterally centered keeps the LiDAR on the
vehicle centerline rather than as a lateral offset in every transform forever; fore-aft centered puts
the rail over the battery bosses so the pillars have something to stand on; and it is clear of the
controller at the right rear where the vent must go.

> [!NOTE]
> **Birch rather than plain plywood, and the reason is edge distance**
>
> The hold-down screws sit **10 mm from the lid's edge** — the vehicle chose that, not us. **무절
> birch has no voids**; a plain veneer sheet can easily put one directly under a bolt, and a bolt
> bearing on a void is a bolt that pulls through. At 10 mm there is no margin to spend.

### 2.7.4 Before the first cut

- [ ] [V4 **D2**, **D3**](../order-log.md) — the seat screw thread and the lid opening rim to rim. *Metal or plastic is already settled: molded plastic, 2026-10-19 — what is missing is the thread size and the rim-to-rim rectangle*
- [ ] [V4 **L1–L3**, **C1–C3**](../order-log.md) — LiDAR and camera bodies; both parts are already in hand. *`S1`/`S2` on the sheet are the STEERING rows, not these*
- [ ] [V4 **E1–E8**](../order-log.md) — every item destined for the two boxes, measured **and weighed**
- [ ] Build **vehicle 1 only**, fit it, drive it, then repeat for 2 and 3

## 2.8 Confirm reversibility

Before moving to electrical, satisfy yourself that this is still a stock vehicle underneath:

- [ ] No stock harness wire has been **cut** — all interception is at inline connectors
- [ ] Nothing is spliced onto the traction pack's leads or the charge-port lead, and the charge
      port and the plug's approach are clear, so the pack still charges in place
      ([vehicle.md §3.1.2](../design/vehicle.md#312-charging-the-traction-pack-and-keeping-it-chargeable))
- [ ] All removed trim and fasteners are bagged, tagged, and photographed
- [ ] The stock steering path still functions mechanically if the gearmotor is unbolted
- [ ] You can describe, out loud, how to return this vehicle to factory condition

## 2.9 Gate to step 3

- [ ] Teardown record sheet complete — every **Yours** cell filled, including the ones whose Reference is a dash
- [ ] Kingpin travel measured, and well inside the potentiometer's travel
- [ ] Steering gearmotor mounted; ≥2× torque margin confirmed against measured `τ_column`
- [ ] Steering potentiometer coupled to the front right kingpin without slip or play, near mid-range straight ahead, body rigid on the chassis, wires strain-relieved
- [ ] Both lock readings recorded, and clear of the potentiometer's ends
- [ ] Drive-shaft encoder mounted concentric, cable routed away from motor leads
- [ ] Full steering travel checked for interference, lock to lock
- [x] Wheelbase, track, and loaded rolling circumference recorded for
      [software.md §3.2](../design/software.md#32-ackermann-kinematic-parameters)
- [ ] Reversibility checklist (§2.8) passes

> **Vehicle 2 (2026-12-21):** wheelbase 0.535 m, track 0.44 m, rolling circumference 0.643 m (2026-10-30). The steering sensor is a
> potentiometer on the right front kingpin, on a temporary mount. The teardown sheet, column travel, torque margin
> and reversibility were not recorded; the stock ECU was destroyed on 2026-12-13, so §2.8 cannot pass. Gate summary: [validation report](validation-report.md).

---

**Previous:** [1. BOM & sourcing](01-bom-sourcing.md) · **Next:** [3. Electrical & wiring](03-electrical.md)
