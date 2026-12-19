# Canvas Assignments, Fall 2026 (instructor)

Paste-ready settings and text for the Canvas gradebook. Rubrics are copied from
[Grading & Rubrics](grading.md); if the two ever differ, that page wins. All times are KST.

## Gradebook setup

Turn on **Assignments → ⋮ → Assignment Groups Weight → Weight final grade based on assignment
groups**, then create these five groups.

| Assignment group | Weight | Assignments in it | Points | Already on Canvas? |
|---|---:|---|---:|---|
| Labs 1–5 | 30% | Lab 1 to Lab 5 | 10 each | Probably: labs are [uploaded to the LMS](submission.md). Check |
| Mid-semester presentation | 15% | Mid-semester presentation | 100 | Check |
| Team deliverable | 25% | Team deliverable | 100 | New |
| Final demo & presentation | 20% | Final demo & presentation | 100 | New |
| Participation & documentation | 10% | Participation & documentation | 10 | Check |
| **Total** | **100%** | | | |

For an assignment that already exists, do not make a second one. Check its points and move it into
the right group.

For the group assignments, first create a **group set** (*People → + Group Set*) named `Teams`,
with `Team 1`, `Team 2` and `Team 3`, and put each student in their team.

Publish the two new assignments **before** posting the
[student notice](announcements/2026-12-18-canvas-submissions.md).

---

## Team deliverable

| Setting | Value |
|---|---|
| Title | `Team deliverable` |
| Points | 100 |
| Assignment group | Team deliverable (25%) |
| Submission type | Online: **Text Entry** |
| Group assignment | **Yes**, group set `Teams` |
| Assign grades to each student individually | **On** (peer-evaluation adjustment; individual scores) |
| Due | Mon 12/21/2026, 13:00 |

**Description**

```text
One submission per team, by any member. Due Monday 12/21, 13:00 (KST).

Submit a text entry with two lines:
Fork: https://github.com/<owner>/<fork>
Commit: <hash>

The hash is the one in your final report's header table, "Fork commit this report describes". What is graded is your fork as it stands at 13:00 (KST) on 12/21. The final report stays in your fork at docs/course/reports/vehicle<n>.md and has no weight of its own.

The deliverable is the subsystem your track owns, in the repository, with its evidence.

Rubric (100 points)
- Functionality (30): does it do what your track's deliverable table says it owns?
- Acceptance evidence (25): the gates your track owns, measured, with numbers recorded in docs/build/
- Code & documentation quality (20): readable, tested where testable, documented so the next cohort can build on it
- Integration (15): it merged. It works with the other tracks' work, not only alone
- Failure analysis (10): what did not work, why, and what you would do differently

Adjusted by peer evaluation, up to ±15% on your individual share. This is the only component with that adjustment.

Full rubric: https://jrkwon.github.io/mrider/course/grading/#team-deliverable-25
```

**Entering grades.** Each student's score is the team score times that student's
[peer multiplier](grading-workflow.md#team-rubrics-and-the-course-total), capped at 100, unless an
[individual score](teams.md#effect-on-grade) applies. Canvas does not compute it. Do not put anything about peer evaluation in a comment sent to the whole group.

---

## Final demo & presentation

| Setting | Value |
|---|---|
| Title | `Final demo & presentation` |
| Points | 100 |
| Assignment group | Final demo & presentation (20%) |
| Submission type | Online: **File Uploads**, restricted to `pdf` |
| Group assignment | **Yes**, group set `Teams` |
| Assign grades to each student individually | **On** (graded per team; individual scores possible) |
| Due | Mon 12/21/2026, 13:00 |

**Description**

```text
One submission per team, by any member: your presentation slides as one PDF. Due Monday 12/21, 13:00 (KST), before class.

You still present from your own laptop: 15 minutes of presentation, 5 of questions, plus the live vehicle demo. Questions go to individuals.

Rubric (100 points)
- Autonomous performance (25): what the integrated vehicle actually does on demo day
- Technical depth (20): do you understand the system you built, under questioning?
- Failure analysis (20): the heart of it. What broke, what you learned, what the evidence says
- Reproducibility (15): could another team rebuild this from what you wrote down?
- Safety discipline (10): staged bring-up followed; failsafes demonstrated, not assumed
- Presentation (10): clear, well-structured, within time

Safety discipline is also a hard gate: a team that skips a bring-up stage does not drive. It presents, and demonstrates on stands.

Full rubric: https://jrkwon.github.io/mrider/course/grading/#final-demo-presentation-20
```

> [!NOTE]
> **Individual scores**
>
> The three team components are graded per team, and the instructor may give an individual a
> different score where the evidence warrants it
> ([Teams & Tracks](teams.md#effect-on-grade)). That is why individual grading is on for all three.
> Without such evidence, every member gets the team's score. `course_grade.py` keeps
> [one row per team](grading-workflow.md#team-rubrics-and-the-course-total), so it does not see a
> different score entered here.

---

## Mid-semester presentation

| Setting | Value |
|---|---|
| Title | `Mid-semester presentation` |
| Points | 100 |
| Assignment group | Mid-semester presentation (15%) |
| Submission type | **No Submission** |
| Group assignment | **Yes**, group set `Teams` |
| Assign grades to each student individually | **On** (graded per team; individual scores possible) |
| Due | Mon 11/30/2026, 13:00 |

**Description**

```text
Week 12, 11/30. Each team presents for 12 minutes plus 5 minutes of questions, carrying its Merge 2 demonstration.

Rubric (100 points)
- Subsystem demonstrated (30): something works, live or recorded. Partial is fine and expected
- Evidence quality (25): numbers, plots, logs. Measured, not asserted
- Interface clarity (20): what you need from other tracks and what you will give them, concretely and with dates
- Risk honesty (15): what is going wrong, what you will do about it
- Delivery (10): clear, on time, everyone speaks
```

---

## Labs 1–5

| Setting | Value |
|---|---|
| Title | `Lab 1` … `Lab 5` |
| Points | 10 each (6% of the course each) |
| Assignment group | Labs 1–5 (30%) |
| Submission type | Online: **File Uploads** (the archive from `lab.sh submit`; the printed line goes in the comment) |
| Group assignment | No (individual) |
| Due | Lab 1 9/21 · Lab 2 9/28 · Lab 3 10/05 · Lab 4 **10/12** · Lab 5 10/19, at the time used when the lab was set (13:00 if new) |

**Description** (change the number in the first line)

```text
Lab <N>. Graded individually: your work, your submission. Upload the archive from "bash scripts/lab.sh submit <N>" and paste the line it prints.

Rubric (10 points)
- Correctness (4): the task works, and the expected output is actually observed
- Evidence (3): terminal output, plots, or recordings that show it working, not assertions that it did
- Understanding (2): written answers to the lab's "Check yourself" questions, in your own words
- Reproducibility (1): someone else can follow your submission and get your result

Late: -10% per day, floor 50%, up to one week; zero after that.
```

---

## Participation & documentation

| Setting | Value |
|---|---|
| Title | `Participation & documentation` |
| Points | 10 |
| Assignment group | Participation & documentation (10%) |
| Submission type | **No Submission** |
| Group assignment | No (individual) |
| Due | None (continuous) |

**Description**

```text
Not attendance. Assessed from evidence; there is nothing to submit.

- Standups: did you report honestly, including blockers? Did you flag a slip early?
- Git history: commits that show sustained work, with messages someone can read
- Documentation: design notes, measurements recorded, build pages updated
- Helping: debugging someone else's problem, answering questions, reviewing a teammate's work
```
