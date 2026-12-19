# Grading & Rubrics

| Component | Weight | When |
|---|---:|---|
| [Individual labs 1–5](#individual-labs-30) | **30%** | W1–W5, due weekly |
| [Mid-semester presentation](#mid-semester-presentation-15) | **15%** | W12 — 11/30 |
| [Team deliverable](#team-deliverable-25) | **25%** | W15 — 12/21 |
| [Final demo & presentation](#final-demo-presentation-20) | **20%** | W15 — 12/21 |
| [Participation & documentation](#participation-documentation-10) | **10%** | Continuous |

---

## The standard everything is graded against

This project holds itself to one rule, and so does this course:

> **"Honest failure outscores a lucky success."** — [M8 capstone rubric](../learn/m8-capstone.md)

A subsystem that does not work, accompanied by a correct, evidenced diagnosis of why, scores **above**
one that works for reasons you cannot explain.

That is not generosity. It is the actual professional standard. A result you cannot explain is a
result you cannot reproduce, extend, or trust — and this vehicle's three predecessor generations
failed on exactly that. The design documents record those failures by name. Yours will be read the
same way.

**Concretely, in every rubric below:** evidence outranks outcome. Measured numbers outrank
screenshots. "It worked when we demoed it" is not a claim; it is an anecdote.

---

## Individual labs (30%)

Five labs, 6% each, Weeks 1–5. Graded individually — **your** work, **your** submission.

### Rubric (per lab, 10 points)

| | Points | |
|---|---:|---|
| **Correctness** | 4 | The task works, and the expected output is actually observed |
| **Evidence** | 3 | Terminal output, plots, or recordings that show it working — not assertions that it did |
| **Understanding** | 2 | Written answers to the lab's "Check yourself" questions, in your own words |
| **Reproducibility** | 1 | Someone else can follow your submission and get your result |

### What each grade looks like

| | |
|---|---|
| **9–10** | Works, evidenced, explained. The "break it on purpose" step was done and the failure correctly diagnosed |
| **7–8** | Works and is evidenced. Explanations are thin or one step was skipped |
| **5–6** | Partially works, or works with no evidence that it did |
| **3–4** | Substantial attempt with a documented, correctly-diagnosed blocker |
| **0–2** | Not attempted, or submitted without evidence of having run anything |

> [!TIP]
> **The 'break it on purpose' step is not optional**
>
> Every lab ends by deliberately breaking something and diagnosing the result. That step is worth
> more of the grade than getting the happy path working, because the happy path is the part you can
> copy from a classmate and the diagnosis is not.

### Submission

One report file per lab, generated and checked by the course tooling:

```bash
bash scripts/lab.sh new 1        # generate labs/lab1/REPORT.md
bash scripts/lab.sh check 1      # validate it
bash scripts/lab.sh submit 1     # commit, push, and build the archive
```

The full procedure is in [Submitting Labs](submission.md). Universally required, and enforced:

- **Terminal output**, as text, in the report's evidence blocks. Not a photo of your screen.
- **Your code**, if the lab asked for any — `submit` includes it.
- **Written answers** to the lab's questions, in your own words.
- **Measurements**, as numbers, in the block the report reserves for them.
- **An AI-assistance declaration** — what tool, for what. See the syllabus.

Due before the next class. Late: −10%/day, floor 50%, up to one week; zero after that. The **LMS
timestamp** is what that is read from, so a pushed commit alone is not a submission.

> [!NOTE]
> **Half of this rubric is checked automatically, and it is not the interesting half**
>
> `check` verifies the objective facts: that the placeholders are gone, the evidence blocks are not
> empty, the required files exist, and the numbers do not contradict the lab they came from. Drift
> grows between one square and three. Two steering commands past the 22.5° limit clamp to one
> radius. A rear-facing camera sits at yaw ±π.
>
> That covers **Correctness (4)** and **Reproducibility (1)**. What it cannot judge is whether your
> evidence shows what you say it shows, and whether you understood it — **Evidence (3)** and
> **Understanding (2)**, which are read by a human, along with the "break it on purpose" diagnosis
> that is worth more than the happy path.
>
> A number outside the expected band is a *warning*, not a failure. Machines differ, and a result
> that surprised you and which you can explain is the best thing you can submit.

### How the two human scores are decided

**Evidence (3).** One question: *does the pasted output actually show what the report claims?*

| | |
|---|---|
| **3** | Every block carries real, complete output, and it **corroborates the Measurements block** |
| **2** | Present but thin — trimmed to the one good line, or summarized instead of pasted |
| **1** | Present but does not support the claim: the output disagrees with the report's own numbers, or has clearly been retyped |
| **0** | Assertions only |

The automated check validates measurements against *each other* — never against the pasted text. So
the cross-check that matters is between the two: if the evidence block shows one thing and the
Measurements block says another, that is the gap no script can see.

**Understanding (2).** One question: *are these their own words, and do they reach the point?*

| | |
|---|---|
| **2** | Correct, in their own words, and arrives at what the lab flags as the point |
| **1** | Correct but mechanical — describes what happened, not why it matters |
| **0** | Wrong, or lifted from the lab page |

Every lab marks which of its questions is the interesting one. Lab 1's is `twist_mux`: naming the
node is the *1*; the priorities, the arbitration, and *"this is not the safety system"* is the *2*.

**Score the "break it on purpose" write-up separately, and let it dominate.** A report with thin
question answers and a sharp diagnosis is worth more than the reverse, because the diagnosis is the
part that cannot be copied.

### The grading loop

Collecting submissions, recording marks, and exporting for the gradebook are documented separately:
**[Grading Workflow](grading-workflow.md)**. Marks live in `course/scores-<term>-lab<N>.tsv` and
nowhere else — the per-student files under `dist/` are regenerated on every run.

> [!TIP]
> **Reading order, when there are twelve of them**
>
> Measurements → the diagnosis → the flagged question. Thirty seconds gets you most of a defensible
> score; the rest of the report confirms it rather than changing it.
>
> And take seriously a report that **disagrees with the lab page and explains why**. It happens —
> Lab 1 shipped a wrong expected output in 2026, and the whole cohort reported the true number
> against a page telling them otherwise. That is the standard working, not a deviation from it.

---

## Mid-semester presentation (15%)

**Week 12, 11/30.** Each team presents for 12 minutes plus 5 minutes of questions. Moved from Week 8 (11/02) on 2026-11-20: the vehicles reached the teams that week, so there was nothing yet to demonstrate.

The presentation **carries your Merge 2 demonstration**: show the Merge 1 result and the
[Merge 2 claim](weeks/w12.md#mid-semester-presentation-and-merge-2) inside your 12 minutes, with their numbers. There is no
separate merge slot that day.

This is the first checkpoint where the three teams have to explain themselves to each other — and
that is its real purpose. Present to your classmates, not to me.

### Rubric (100 points)

| | Points | |
|---|---:|---|
| **Subsystem demonstrated** | 30 | Something works, live or recorded. Partial is fine and expected: the vehicles have been with you four weeks |
| **Evidence quality** | 25 | Numbers, plots, logs. Measured, not asserted |
| **Interface clarity** | 20 | What you need from other tracks and what you will give them, concretely and with dates |
| **Risk honesty** | 15 | What is going wrong, what you will do about it |
| **Delivery** | 10 | Clear, on time, everyone speaks |

> [!WARNING]
> **The most common way to lose points here**
>
> Presenting a plan instead of a result. By Week 12 you are six weeks into track work and four weeks
> into having a vehicle. "We
> researched the options" is a Week 6 answer. Show what you built, even if it is small and broken.
>
> The second most common: a team that has not talked to the track it depends on. Interface clarity
> is 20 points precisely because it is the thing that fails silently until Week 13.

---

## Team deliverable (25%)

**Due Week 15.** The subsystem your track owns, in the repository, with its evidence.

One submission per team on Canvas by 12/21, 13:00 (KST): a text entry with your fork URL and the
commit hash your report describes. What is graded is the fork as it stands at that time.

### Rubric (100 points)

| | Points | |
|---|---:|---|
| **Functionality** | 30 | Does it do what [your track's deliverable table](teams.md#the-four-tracks) says it owns? |
| **Acceptance evidence** | 25 | The gates your track owns, measured, with numbers recorded in `docs/build/` |
| **Code & documentation quality** | 20 | Readable, tested where testable, documented so the next cohort can build on it |
| **Integration** | 15 | It merged. It works with the other tracks' work, not only alone |
| **Failure analysis** | 10 | What did not work, why, and what you would do differently |

**Adjusted by peer evaluation, up to ±15%** on your individual share. This is the only component
with that adjustment; [how it is computed](teams.md#peer-evaluation). The three team components are
graded per team, but an individual may be given a different score where the
[evidence warrants it](teams.md#effect-on-grade).

### On acceptance evidence

Your track's gates are named in [software.md §8](../design/software.md) and in
[Teams & Tracks](teams.md). "The gate passes" is not evidence. Evidence is:

- the number you measured
- the procedure you used to measure it
- the raw data, committed
- the conditions it was measured under

Recorded in `docs/build/`, because — as the design documents put it — **the report *is* the
replication claim**.

---

## Final demo & presentation (20%)

**Week 15, 12/21.** 15 minutes of presentation, 5 of questions, plus the live vehicle demo.

Each team submits its slides (PDF) on Canvas by 12/21, 13:00 (KST), and still presents from its own
laptop.

### Rubric (100 points)

| | Points | |
|---|---:|---|
| **Autonomous performance** | 25 | What the integrated vehicle actually does on demo day |
| **Technical depth** | 20 | Do you understand the system you built, under questioning? |
| **Failure analysis** | 20 | The heart of it. What broke, what you learned, what the evidence says |
| **Reproducibility** | 15 | Could another team rebuild this from what you wrote down? |
| **Safety discipline** | 10 | Staged bring-up followed; failsafes demonstrated, not assumed |
| **Presentation** | 10 | Clear, well-structured, within time |

These weights are inherited deliberately from the
[M8 capstone rubric](../learn/m8-capstone.md) — the same standard the project applies to itself.

> [!CAUTION]
> **Safety discipline is a hard gate, not just 10 points**
>
> The [staged bring-up protocol](../design/safety.md) is: **bench before vehicle; wheels-off before
> wheels-on; walking pace before anything faster.** No stage begins until the previous one passes.
>
> A team that skips a stage does not lose 10 points. **It does not drive.** It presents, and it
> demonstrates on stands ([Week 15](weeks/w15.md#the-demo)). This vehicle is heavy enough
> to hurt someone, and the protocol exists so that a class can work on it safely without an
> instructor watching every single action.

### Final report

Committed to your fork before class on 12/21; the skeleton is on the [Final report](final-report.md)
page. Structure — again inherited from M8:

1. **Approach** — what you set out to build and why
2. **Implementation** — what you actually built
3. **Results** — measured, with the conditions stated
4. **Failure analysis** — *the heart of the report*
5. **Reproduction** — how someone else repeats your result

---

## Participation & documentation (10%)

Not attendance. Assessed from evidence:

| | |
|---|---|
| **Standups** | Did you report honestly, including blockers? Did you flag a slip early? |
| **Git history** | Commits that show sustained work, with messages someone can read |
| **Documentation** | Design notes, measurements recorded, build pages updated |
| **Helping** | Debugging someone else's problem, answering questions, reviewing a teammate's work |

> [!NOTE]
> **Work with no commits still counts**
>
> Measurement, debugging, documentation review, and asking the question that saved the team a week
> are all real work that leaves little git trace. That is exactly what the free-text section of the
> [peer evaluation](teams.md#peer-evaluation) is for — tell me what your teammates did that I
> cannot see.

---

## Grade scale

| | |
|---|---|
| **A** | The vehicle works, the evidence is real, and you can explain every part you touched |
| **B** | Solid subsystem, decent evidence, some gaps in depth or integration |
| **C** | Subsystem partially delivered; understanding is present but thin |
| **D** | Minimal contribution, or claims that the evidence does not support |
| **F** | Did not participate, or submitted work that is not yours |

> [!TIP]
> **The vehicle does not have to fully work for the class to earn A grades**
>
> Full autonomy on real hardware in one semester, with a car that has not been ordered yet, is
> genuinely ambitious. It may not happen.
>
> What is graded is **engineering**: measured, evidenced, honestly reported, and reproducible by
> the next cohort. A track that documents exactly why the steering loop could not hold 1° — with
> data — has done better work than one that got a lucky demo and cannot say why it worked.

---

## See also

- [Submitting Labs](submission.md) — the tooling, and what it checks
- [Syllabus](syllabus.md) — schedule, policies, academic integrity
- [Teams & Tracks](teams.md) — track deliverables and peer evaluation
- [M8 — Capstone](../learn/m8-capstone.md) — the rubric this course inherits
