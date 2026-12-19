# Final Demo and Presentations: What to Do on Monday 12/21

*Posted Monday, December 14, 2026. A plain-text copy for Canvas is
[`2026-12-21-final-demo.canvas.txt`](2026-12-21-final-demo.canvas.txt).
Updated 12/18: two [Canvas submissions](2026-12-18-canvas-submissions.md) added (§5).
Updated 12/19: individual scores (§2).*

Several of you asked two things: **how far does the vehicle have to get**, and **what format is
the presentation**. This page answers both and lists everything else you need for next Monday. It
summarizes [Week 15](../weeks/w15.md), [Week 14](../weeks/w14.md),
[Grading & Rubrics](../grading.md), the [Final report](../final-report.md) page, the
[Syllabus](../syllabus.md) and [Teams & Tracks](../teams.md). If this page and one of those pages
ever disagree, the source page wins. Tell me about the disagreement.

---

## The short answers

**How far must the vehicle get?** As far as you can show **with evidence**, and no further. The
demo is a three-step ladder: **teleop, then a map, then a Nav2 goal**. You show the highest
step you passed in rehearsal, with the steps below it shown first. You do not have to reach step 3
to do well. *"Honest failure outscores a lucky success"*: a team whose vehicle maps its area,
cannot yet reach a Nav2 goal, and shows with evidence exactly why, has done better work than a
team that reached a goal once and cannot say why it worked.

**What format is the presentation?** **15 minutes, then 5 minutes of questions. Everyone on the
team speaks.** The structure is the final report's five sections, with fixed minutes (below).
Questions go to individuals and may be about a part of the system that is not yours.

**What should we do this week?** Measure, record and write. As Week 14 put it, nothing new should
be built after 12/14.

---

## 1. Schedule for Monday 12/21

**Class starts at 13:00 (KST)** and runs 3 hours.

- **Presentations:** Engineering Building II (제2공학관), Room 311
- **Demo:** Chung Mong-Koo Future Automotive Research Center (정몽구미래자동차연구센터), 1st-floor lobby

| Order | What happens | Length |
|---|---|---|
| 1 | **Laptop setup, in Room 311** | 20 min |
| 2 | **Presentations, in Room 311:** Team 1, then Team 2, then Team 3 | 15 min + 5 min of questions each (60 min) |
| 3 | Break | 10 min |
| 4 | **Everyone walks to the lobby.** The two buildings are 2–3 minutes apart | 3 min |
| 5 | **Vehicle checks, in the lobby:** the checks before any vehicle moves, all three vehicles | 5 min |
| 6 | **Demos, in the lobby:** Team 1 (vehicle 1), then Team 2 (vehicle 2), then Team 3 (vehicle 3) | 15 min each (45 min) |
| 7 | Across the teams: what differed between three builds of one design | 25 min |
| 8 | What goes to `main`, and close | 12 min |
| | **Total** | **180 min** |

- **Team *n* is the team on vehicle *n*.**
- **The order is fixed.** All three teams present first, in Room 311. Then everyone walks to the
  lobby together, and the three teams demo in the same order. Teams do not choose the order.
- **Your vehicle is charged before the demos begin and checked in the lobby, in step 5, right
  before the demos.** It is not checked during your demo.

---

## 2. What you are graded on

Two rubrics are applied on 12/21, and they ask different questions
([Grading & Rubrics](../grading.md)).

| | Weight | Asks | Read from |
|---|---:|---|---|
| **Final demo & presentation** | 20% | What does the integrated vehicle do, and do you understand it? | The room, on 12/21 |
| **Team deliverable** | 25% | Is each track's subsystem in the repository, with its evidence? | **Your fork, as it stands at the start of class** |

**Final demo & presentation, 100 points:** autonomous performance 25 · technical depth 20 ·
failure analysis 20 · reproducibility 15 · safety discipline 10 · presentation 10.

**Team deliverable, 100 points:** functionality 30 · acceptance evidence 25 · code and
documentation quality 20 · integration 15 · failure analysis 10. The peer-evaluation adjustment
applies to this component only, by up to ±15% of your individual share.

**Both are graded per team**, but I may give an individual a different score where the evidence
warrants it, for example answers under individual questioning
([Teams](../teams.md#effect-on-grade)).

**Overclaiming costs points** under Presentation. *"It navigates autonomously"* after one
successful goal in one room is not a finding. *"One goal reached in four attempts; the three
failures were …"* is.

---

## 3. The presentation

**15 minutes, then 5 minutes of questions. Everyone speaks.** Use this structure and these times:

| Part | Time | What it contains |
|---|---:|---|
| 1. **Approach** | 2 min | What you set out to build |
| 2. **Implementation** | 3 min | What you actually built, and **what differs from the design documents** |
| 3. **Results** | 4 min | The acceptance gates: number, procedure, conditions, trials |
| 4. **Failure analysis** | 4 min | **The heart of it.** What broke, which subsystem, what evidence |
| 5. **Reproduction** | 2 min | What another team needs in order to repeat your result |

**What the content should look like:**

- **Results:** one entry per acceptance gate (§6 below). A gate you did not reach shows the number
  you did reach. A gate you did not measure says why. *"Missing a gate is a result"*; a blank is
  not.
- **Failure analysis:** for each significant failure, five lines. **Observed** (what a sensor or
  a log showed, not "it crashed") · **Subsystem** · **Evidence** (the bag, plot or log line, or the
  experiment that ruled the others out) · **Change** · **Outcome** (with the number before and
  after; "not fixed" is an outcome). Include failures you did not fix.
- **Reproduction:** the fork commit and firmware commit, the files, the exact commands (with
  `vehicle:=<n>` and `use_sim_time:=false` written out), the saved map and how the vehicle was
  placed on it, and anything set by hand on one laptop: a udev rule, an exported variable, a
  parameter changed in a terminal.

**Slides:** each team presents **from its own laptop**, in Room 311.

### Questions, and "an arrow that is not yours"

Questions go to **individuals**, and may be about a part of the system you did not build. *"The AI
wrote it"* and *"that was the other track"* are not answers
([Syllabus: academic integrity](../syllabus.md#academic-integrity)).

Expect to be asked about **an arrow in this diagram that is not yours** ([Week 14 §4](../weeks/w14.md#4-the-architecture-once-as-a-whole)).
Every arrow is an interface one track gave another. Before Monday, trace one command through all of
it, out loud, as a team.

```
F710 pad or Nav2 ─▶ twist_mux ─▶ ackermann controller ─▶ mitt_hardware ─▶ micro-ROS agent
                                                                              │ USB
   EKF ◀─ odometry node ◀─ DbwStatus ◀──────────────────────────────── Teensy firmware
    │                                                                         │
    ▼                                                              motor driver, relay MUX
 SLAM / AMCL ─▶ Nav2                                                 RC receiver, E-stop
```

---

## 4. The demo: 15 minutes at the vehicle

### Safety comes before the rubric

> [!CAUTION]
> **No driving on the floor without Stage 5 passed. No autonomy without the E-stop shown on the
> move.**
>
> - The [staged bring-up](../../design/safety.md#6-bring-up-protocol-staged-wheels-off-first) is
>   bench before vehicle, wheels off before wheels on, walking pace before anything faster. **A
>   team that skipped a stage does not drive.** It presents, and demonstrates on stands.
> - **Autonomy engages only after Stage 5 has passed**: on the ground, at walking pace, operator
>   alongside, **E-stop tested under motion**. A team that has a map and a Nav2 goal working but has
>   not shown the E-stop on the move **does not run step 3**.
> - **A step your vehicle has not passed in rehearsal is not attempted for the first time in front
>   of the class.**
> - Everything from [build step 7](../../build/07-manual-drive.md) still applies under autonomy:
>   walking speed at most, and a clear area sized by your measured coast-down distance.

### Roles

Decide these before Monday. One person per role for the whole run.

| Role | Job |
|---|---|
| **Operator** | Holds the RC transmitter, thumbs on the sticks, for the whole run |
| **Spotter** | Hand on the E-stop. Watches the vehicle and the people, not the screen |
| **Engineer** | At the laptop. **The only one who sends commands** |

### The ladder: what to show at each step

Show the highest step you have evidence for, **with the steps below it first**.

**Step 1. Teleop on the floor** ([build step 7](../../build/07-manual-drive.md))

- Drive with the **F710 gamepad** at walking pace.
- **RC takes the vehicle back**: the operator takes the sticks while the gamepad is commanding, and
  the RC preempts on both axes.
- **E-stop on the move cuts traction** and the vehicle reverts to STOCK.

Step 1 is not optional and not a formality. It is what allows steps 2 and 3 at all.

**Step 2. A map of your zone of the demo lobby** (the "hallway map" step; [build step 8, Phase A](../../build/08-autonomous.md#82-phase-a-slam-mapping))

- **Where:** the demo lobby, the **Chung Mong-Koo Future Automotive Research Center (정몽구미래자동차연구센터), 1st-floor lobby**. Each team chooses a suitable zone within that
  lobby. **Pick your zone in advance, during the week, and note it.** Choose it with the
  **≥ 30 m closed-loop gate** in mind: the zone has to give you room to drive a loop that long.
  **Record the zone** in your SLAM gate entry in `docs/build/` and in your final report.
  No dimensions or route are set: the zone is yours to choose.
- **The zone is a test area, and a lobby has people in it.** It must meet the
  [build step 7 test-area checklist](../../build/07-manual-drive.md): open and flat, no downhill
  run-out, nothing fragile within your measured coast-down distance. Clear it and mark it before
  each session. Drive it only after Stage 5, with the operator, spotter and engineer all in place.
  Nothing on the vehicle sees an obstacle lower than the LiDAR's scan plane, so low furniture and
  bags are invisible to it. *Choosing* the zone during the week does not need the vehicle.
- **What the map must have:** a `slam_toolbox` map that **closes a loop of at least 30 m**. The
  same wall seen twice agrees within **10 cm** (single-thickness walls, not doubled). It is
  **saved**, and it **loads in Nav2 unedited**. The start point returns to itself.
- **Start SLAM** (in every terminal: `MITT_VEHICLE=<n> source ros2_ws/setup_env.sh`):
  `ros2 launch mitt_bringup real.launch.py vehicle:=<n>`, then
  `ros2 launch mitt_navigation slam.launch.py use_sim_time:=false`, and RViz with Map, LaserScan
  and TF displays.
- **How to make it:** drive it manually with the gamepad (you are not navigating yet), slowly and
  smoothly, and close the loop deliberately by returning along a path you have already driven.
  Watch the EKF, not only the map.
- **Save it:**
  `ros2 run nav2_map_server map_saver_cli -f config/maps/test_course`
- **On the day:** the map may be **built live or loaded**. Either way, show the loop it closed.
  **A map built before 12/21 may be used**, if it is **your team's own saved map of its zone**,
  loaded **unedited** in Nav2 as the SLAM gate requires.

**Step 3. A Nav2 goal** ([build step 8, Phases B–C](../../build/08-autonomous.md#83-phase-b-localization-on-the-saved-map))

Placing the vehicle on the saved map:

1. Stop SLAM. Start localization on the saved map, with an **absolute** path:
   `ros2 launch mitt_navigation localization.launch.py use_sim_time:=false map:=/absolute/path/to/test_course.yaml`
2. In RViz, give AMCL a **2D Pose Estimate before you start Nav2**. Until AMCL has a pose there is
   no `map` frame, and Nav2 waits for it without reporting an error.
3. Drive a little manually and confirm the pose stays locked. **Write down how you placed the
   vehicle on the map**: the reproduction section needs it.

Then start Nav2, after `real.launch.py` and after localization:
`ros2 launch mitt_navigation nav2.launch.py vehicle:=<n> use_sim_time:=false`

It refuses to start on a real vehicle unless `vehicle:=` is 1, 2 or 3, `ROS_DOMAIN_ID` is 10 + *n*,
and your `vehicle<n>.yaml` has a **measured** `min_turning_radius`. Read the first screen of output
for a `WRONG VEHICLE` block.

**Which goal:** **the instructor chooses the goal or goals on the spot.** Your engineer sends
them. To be ready for that:

- goals are sent with RViz **2D Goal Pose**
- in rehearsal, start with a **short straight-line goal** (the record sheet uses 5 m), and only
  then a goal that needs a turn
- choose goals with **at least 1 m of clearance**, because the footprint reaches about 0.8 m ahead
  of `base_link`
- "reached" means within the goal tolerance of **0.6 m and 0.6 rad**, not exactly on the point
- the only recovery behavior is `wait`. A vehicle that noses into an obstacle is finished until
  the operator takes the RC sticks
- **reverse has been driven in the twin only.** Before any goal that may need reverse, check in
  RViz that `/scan` has returns **behind** the vehicle. Treat the first reverse as a first run:
  clear area behind, walking speed, the operator's thumbs on the sticks, and the spotter's hand
  on the E-stop. Nothing on the vehicle sees an obstacle lower than the scan plane, ahead or behind

### Before the first run

- [ ] Clear area marked; everyone not in a role is behind the line
- [ ] E-stop pressed once: traction cuts and the vehicle reverts to STOCK. Sticks centered, hands
      off, then reset
- [ ] RC override taken once under a laptop command: it preempts on both axes
- [ ] `MITT_VEHICLE=<n>` sourced in every terminal; `vehicle:=<n>` on every launch;
      `use_sim_time:=false`
- [ ] No `WRONG VEHICLE` block in the Nav2 terminal
- [ ] `/mitt/dbw/status` at ≥ 50 Hz
- [ ] Map loaded and localization converged, if you are showing step 2 or 3
- [ ] For a goal that needs reverse: `/scan` shows the space behind the vehicle in RViz

### Each run

- [ ] Course clear, said aloud
- [ ] Call and response: *"Commanding." / "Ready." / "Clear." / "Go."*
- [ ] Afterwards, before anything else: the outcome written down (time, interventions, anomalies)
- [ ] Vehicle to STOCK between runs

**When it goes wrong**, and it may: **stop, say what you saw, and say what you think it is.** A team
that halts a run with the E-stop at the right moment has demonstrated what the safety rubric is
for. A team that lets a run continue to see whether it recovers has not.

### Teardown

- [ ] E-stop latched, MUX de-energized, pack disconnected
- [ ] Bags and logs copied off the laptop **before** it leaves the room

---

## 5. Deliverables and deadlines

| What | Due | Where |
|---|---|---|
| **Final report**, one per team | **Monday 12/21, before class (13:00 KST).** This is the deadline. 12/22 is only the date by which I finish all course grading, not a later deadline | Committed to your fork at `docs/course/reports/vehicle<n>.md`, using the [skeleton](../final-report.md#skeleton) |
| **Fork state** (the Team deliverable) | **The start of class on 12/21.** That is the state that is graded | Your team's one fork: `firmware/`, `ros2_ws/src/mitt_hardware/`, `ros2_ws/src/mitt_bench/`, the report, and the gate entries in `docs/build/` |
| **Fork URL and commit hash**, one per team | **Monday 12/21, 13:00 KST** | [Canvas](2026-12-18-canvas-submissions.md), *Team deliverable*: text entry with the hash your report describes |
| **Slides (PDF)**, one per team | **Monday 12/21, 13:00 KST** | [Canvas](2026-12-18-canvas-submissions.md), *Final demo & presentation*: file upload |
| **Presentation and demo** | 12/21, in the fixed order of §1 | Presentations in Room 311, then demos in the lobby |
| **Peer evaluation 2** | **Held in class on 12/14 (Week 14).** It is the only one that adjusts a grade | Confidential. **A student who missed it receives the lowest adjustment factor, 0.85** (the floor of the ±15% adjustment) ([Teams](../teams.md#effect-on-grade)) |

**Final report sections:** 1. Approach (~1 page) · 2. Implementation (~1–2 pages, naming who
built what) · 3. Results (~2 pages, one row per gate, plus the merge ladder as it happened) ·
4. Failure analysis (~2 pages, the heart of it) · 5. Reproduction (~1 page) · plus an
**AI assistance** section (`none` is a complete answer if it is true).

**Fork checklist** ([Week 14](../weeks/w14.md#before-1221), [Teams §1](../teams.md#1-one-fork-per-team-all-your-code-goes-there)):
merged with `upstream/main`, builds from a clean clone, no squash merges, and every member's
commits under their own name. A parameter set with `ros2 param set` is not in your repository:
restart the stack from a clean terminal and confirm it still behaves.

**After 12/21**, for each deliverable the implementation with the strongest acceptance-gate
evidence is merged to `main` with its history. **Which one is merged is not a grade.**

---

## 6. Evidence to bring

Bring evidence, not descriptions. For every claim you make on Monday, you should be able to point at
a file.

- **An entry for every acceptance gate** in your fork's `docs/build/`: the number **with its
  spread**, the number of trials, the procedure, the conditions, and where the raw data is.

  | Gate | Target |
  |---|---|
  | `colcon build && colcon test` | Clean; the tests assert something that is not a linter |
  | `/mitt/dbw/status` rate | ≥ 50 Hz; zero USB session dropouts over ≥ 30 min |
  | F710 gamepad to wheel-motion latency | ≤ 100 ms at p95 |
  | Same launch in sim and on hardware | Differs only in the plugin |
  | Twin against vehicle | Steering range, rate limit, wheelbase, command latency within 10% |
  | Odometry | Drift ≤ 2% over 20 m straight; heading error ≤ 5° after a closed 20 m figure-8 |
  | SLAM | Closes a ≥ 30 m loop; the same wall agrees within ≤ 10 cm; the map loads in Nav2 unedited |

- **Bags and logs** behind those numbers, committed or with their location stated.
- **The saved map** (`config/maps/test_course.{pgm,yaml}`), the lobby zone it covers, and how the
  vehicle is placed on it.
- **The failure analysis**: five lines per failure, each pointing at its evidence.
- **The merge ladder as it happened** (Merges 1–4: what was shown, and what was not and why).
- **Your run log** from rehearsal and from the day.

---

## 7. The night before: checklist

- [ ] [Final report](../final-report.md) committed to your fork
- [ ] Every acceptance gate has an entry: a number, or the reason there is none
- [ ] Fork merged with `upstream/main`, and it builds from a clean clone
- [ ] Someone outside the track has followed the README without help
- [ ] The stack restarts from a clean terminal using only the files in the fork
- [ ] Mapping zone in the lobby chosen and noted, and recorded in your SLAM gate entry and report
- [ ] Map saved, and you know how you will place the vehicle on it
- [ ] Slides done, on the laptop you will present from; each person knows their part and the time
      limit
- [ ] Each person can explain one arrow in the architecture diagram that is not theirs
- [ ] Roles decided: operator, spotter, engineer
- [ ] Both Canvas submissions made before 13:00 Monday: fork URL and hash, and the slides PDF
- [ ] Batteries charged: **vehicle pack, logic battery, laptop, RC transmitter**
- [ ] Vehicle pack charged **in place, through the external charge port, with the vehicle safed**
      ([how](../../design/vehicle.md#312-charging-the-traction-pack-and-keeping-it-chargeable)).
      If your team spliced into the pack's leads, follow the
      [remediation steps](../../build/03-electrical.md#if-your-team-already-spliced-into-the-packs-leads)
      and tell me **before** Monday. **If the pack will not charge with the vehicle safed, do not
      release the E-stop or bridge the XT60 to make it charge.** Stop and tell me before Monday
- [ ] The demo-day procedure rehearsed once, as it will run

**If your team has a problem, tell me now, not on Monday.**

---

## See also

- [Week 15 — Final demo](../weeks/w15.md)
- [Week 14 — Validation, Merge 4, and the dress rehearsal](../weeks/w14.md)
- [Final report](../final-report.md)
- [Grading & Rubrics](../grading.md)
- [Teams & Tracks](../teams.md)
