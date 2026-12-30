#!/usr/bin/env bash
#
# check_docs.sh - everything that must pass before pushing documentation.
#
#     bash scripts/check_docs.sh
#
# Push is publish: the site deploys to jrkwon.github.io/mrider automatically on
# push to main, and during term 13 students are reading it. Run this first.
#
# The name is now narrower than the job - checks 5 and 7 are not documentation -
# but it is what everyone types, so it stays.
#
# Each check exists because this repository has already shipped the
# defect it catches, or is one cohort away from it:
#
#  25. one domain rule        - vehicle N is in ROS domain 10 + N, stated in
#                                real.launch.py, setup_env.sh and software.md
#                                3.4. All three must give the same base.
#  24. wiring, said twice    - a harness that runs a +/- PAIR through a fuse
#                                or a contact, and a Teensy pin the board
#                                figure uses that the pin table does not
#                                name. Both shipped; see
#                                check_wiring_consistency.py.
#  23. light is an overlay    - on the `light` branch only: a file that differs
#                                from main outside docs/light/, mkdocs.yml and
#                                two banners. A variant kept as a second copy
#                                of the documents rots - the E-stop alone is in
#                                56 files - so light is main plus a thin
#                                overlay, and this is what holds it to that.
#                                Inert on main, where docs/light does not exist.
#  22. photograph manifest   - a published photograph with no written date,
#                                no stated vehicle, or nothing linking to it.
#                                A drawing carries its date implicitly because
#                                check 17 reproduces it from its generator; a
#                                photograph cannot, and checks 12, 20 and 21
#                                all read TEXT - a photograph of the Sabertooth
#                                that was never fitted would pass every one of
#                                them. Check 14 cannot cover this: it globs
#                                docs/images/*.svg and *.png and never
#                                descends into docs/images/photos/.
#
#   1. mkdocs build --strict   - broken file links, bad nav entries, config errors
#   2. portable Markdown       - MkDocs-only `!!!` blocks, which render as a
#                                literal marker in any generic viewer
#   3. slide freshness         - committed PDFs older than their sources
#   4. check_anchors.py        - broken *heading* anchors, which --strict logs at
#                                INFO and then exits 0 on. See that file for the
#                                three times this repository has shipped one.
#   5. lab_report selftest     - the automatic grading rules, pinned to known
#                                good and bad submissions
#   6. org/term agreement      - docs naming a student repository the tooling
#                                does not build, after a term rollover
#   7. package install dirs    - a package installing a directory that is empty,
#                                therefore untracked, therefore absent from every
#                                fresh clone
#   8. translation figures     - an English document and its Korean translation
#                                quoting different money to different audiences
#   9. student identifiers     - a real 학번 reaching a published page. This site
#                                is public; the roster and the marks files are
#                                git-ignored precisely so they cannot
# 10. order log parses        - the procurement tables still readable by the
#                                script that totals them
# 11. purchase request adds up - an approved total edited after the fact, which
#                                would move the bar silently
#  12. traction pack voltage   - a build page naming the pack voltage. ADR D-R
#                                changed the class on 2026-08-08 and twelve files
#                                kept the old number for seven weeks; one was a
#                                bring-up check that would have failed the
#                                correct vehicle. Build pages name the role
#                                ("the traction pack"), exactly as
#                                architecture.md already does; the number lives
#                                in vehicle.md, bom.md and the order log.
#  21. dated absence claims - "nothing records X", with no date. It stops a
#                                reader looking, and it goes stale in silence:
#                                one such sentence was four days wrong on
#                                2026-11-09 and had already been copied into a
#                                second document.
#  20. motor driver         - a live page naming the Sabertooth 2x32, which was
#                                specified from a listing and never fitted, or
#                                claiming its 32 A rating against the MDDS30's
#                                30 A. Both names were live for six weeks and
#                                the gate was permissive by 2 A the whole time.
#  19. record sheets         - a build page asking for a measurement with no
#                                reference beside the blank, so a reader cannot
#                                tell whether their number is wrong, merely
#                                different, or the first one anybody has taken.
#                                Also catches the old "(measure during
#                                bring-up)" shape coming back.
#  18. lab tooling layering  - the student bundle shipping the grader, or the
#                                reverse: a sibling import added to the
#                                student half and not to the bundle's copy
#                                list, which builds and zips and then dies
#                                with ModuleNotFoundError on their machines.
#                                lab_report.py was one 1,494-line file until
#                                2026-11-07; this is what keeps the split
#                                from quietly reassembling.
#  17. figures are current   - a generator edited and not re-run. Every
#                                generated figure says "edit the script and
#                                re-run it; do not edit the SVG", and nothing
#                                enforced the second half. Could not be
#                                written until four generators stopped writing
#                                their output from top-level code, because
#                                importing one rewrote the documentation.
#  16. vehicle geometry      - wheelbase, track and wheel radius restated in
#                                three packages, and Nav2's turning radii
#                                derived from them. mitt_controllers.yaml said
#                                "mitt_bringup checks the two agree at launch"
#                                and nothing did.
#  15. carrier numbers       - prose and figures quoting the drive-encoder
#                                carrier differently from the model that was
#                                printed. On 2026-11-07 three figures were
#                                moved onto the .scad and every one of them
#                                disagreed with it - and then the PROSE turned
#                                out to carry the same three errors, because
#                                the pages and the figures had been copying
#                                each other rather than the part. Generating a
#                                figure does nothing for a sentence.
#  14. no orphaned figures    - a figure kept up to date that nothing links
#                                to. measurement-sheet.svg was edited three
#                                times, most recently 2026-11-04, while no
#                                document mentioned it at all - a printable
#                                page of every outstanding measurement that
#                                nobody could find. The reverse, a reference
#                                to a figure that was deleted or renamed,
#                                is caught here too.
#  13. request reconciles      - the purchase request's Amendments net
#                                drifting away from what the order log
#                                actually records. Check 11 only verifies
#                                the request against itself, so on
#                                2026-10-01 the two documents disagreed by
#                                143,440 and nothing noticed.
#
# CI runs the same checks (.github/workflows/docs.yml), and because the
# deploy job has `needs: build`, a failure here stops the publish rather than
# putting a dead link in front of students.

set -uo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO"

if [ -t 1 ]; then
    G=$'\033[32m'; R=$'\033[31m'; B=$'\033[1m'; N=$'\033[0m'
else
    G=""; R=""; B=""; N=""
fi

fail() { printf "\n%sFAILED%s  %s\n" "$R" "$N" "$1" >&2; exit 1; }

# ros2_ws/setup_env.sh exports PYTHONNOUSERSITE=1 to keep ~/.local off the ROS
# build path. mkdocs lives in ~/.local, so running this script from a
# ROS-sourced shell otherwise dies with "No module named 'mkdocs'" - a
# confusing failure that says nothing about the docs. Drop the variable for
# this script only.
unset PYTHONNOUSERSITE

# mkdocs is sometimes only importable as a module, depending how it was installed.
if command -v mkdocs >/dev/null 2>&1; then
    MKDOCS=(mkdocs)
elif python3 -c "import mkdocs" >/dev/null 2>&1; then
    MKDOCS=(python3 -m mkdocs)
else
    fail "mkdocs not found. pip install -r requirements-docs.txt"
fi

printf "%s1. mkdocs build --strict%s\n" "$B" "$N"
BUILD_LOG="$(mktemp)"
trap 'rm -f "$BUILD_LOG"' EXIT

if ! "${MKDOCS[@]}" build --strict > "$BUILD_LOG" 2>&1; then
    grep -viE "^\s*$|Material for MkDocs team|git-revision-date" "$BUILD_LOG" >&2 || cat "$BUILD_LOG" >&2
    fail "mkdocs build --strict"
fi

# The git-revision plugin warns on every uncommitted page. That is expected
# while writing and says nothing about correctness, so it is filtered out -
# but anything else that reached WARNING is worth seeing.
OTHER="$(grep -i "warning" "$BUILD_LOG" | grep -viE "git-revision-date|Material for MkDocs team" || true)"
if [ -n "$OTHER" ]; then
    printf "   build warnings:\n%s\n" "$OTHER"
fi
printf "   %sok%s\n\n" "$G" "$N"

printf "%s2. portable Markdown%s\n" "$B" "$N"
# The source uses GitHub alert syntax so it reads correctly outside the site
# (hooks/github_alerts.py converts it back for Material). A `!!!` or `???` block
# would render as a literal marker over a code block in any generic viewer -
# which is the exact defect this convention exists to prevent.
BADSYNTAX="$(grep -rnE '^[[:space:]]*(!!!|\?\?\?)[[:space:]]' docs/ --include='*.md' || true)"
if [ -n "$BADSYNTAX" ]; then
    printf "   MkDocs-only admonition syntax found:\n%s\n" "$BADSYNTAX" >&2
    printf "   Use GitHub alerts instead:  > [!NOTE]\\n> **Title**\\n>\\n> body\n" >&2
    printf "   Types: NOTE TIP IMPORTANT WARNING CAUTION  (see hooks/github_alerts.py)\n" >&2
    fail "non-portable Markdown in docs/"
fi
printf "   %sok%s\n\n" "$G" "$N"

printf "%s3. slide decks up to date%s\n" "$B" "$N"
# The site publishes docs/course/slides/*.pdf, but nothing rebuilds them: they
# are committed artifacts of course/slides/*.md. Edit a deck source, forget
# course/build.sh, and the site serves the old slides indefinitely. That is not
# hypothetical - on 2026-09-11 the published W9 deck read "Merge 1 is 11/16"
# while every other document said 11/23, because a schedule-wide date shift
# updated the sources and only some PDFs were rebuilt. The Markdown pages
# deployed correctly, so nothing else noticed.
#
# Compared by COMMIT TIME, not file mtime: a fresh clone gives every file the
# checkout time, so an mtime test would fire at random in CI.
STALE=""
for src in course/slides/*.md; do
    [ -e "$src" ] || continue
    deck="$(basename "$src" .md)"
    pdf="docs/course/slides/${deck}.pdf"
    if [ ! -e "$pdf" ]; then
        STALE="${STALE} ${deck}"
        continue
    fi
    src_t="$(git log -1 --format=%ct -- "$src" 2>/dev/null)"
    pdf_t="$(git log -1 --format=%ct -- "$pdf" 2>/dev/null)"
    # Uncommitted working-tree edits are newer than anything committed. This
    # has to apply to BOTH sides: after a rebuild the PDF is modified but not
    # yet committed, and judging it by its old commit time would report it
    # stale forever.
    NOW="$(date +%s)"
    if ! git diff --quiet -- "$src" 2>/dev/null; then src_t="$NOW"; fi
    if ! git diff --quiet -- "$pdf" 2>/dev/null; then pdf_t="$NOW"; fi
    if [ -n "$src_t" ] && [ -n "$pdf_t" ] && [ "$src_t" -gt "$pdf_t" ]; then
        STALE="${STALE} ${deck}"
    fi
done
if [ -n "$STALE" ]; then
    printf "   published slides are older than their sources:%s\n" "$STALE" >&2
    printf "   Rebuild:  bash course/build.sh%s\n" "$STALE" >&2
    fail "published slides do not match their sources"
fi
printf "   %sok%s\n\n" "$G" "$N"

printf "%s4. anchors%s\n" "$B" "$N"
python3 scripts/check_anchors.py site || fail "broken anchors (see above)"
printf "   %sok%s\n\n" "$G" "$N"

printf "%s5. lab submission rules%s\n" "$B" "$N"
# scripts/lab_report.py decides part of a grade automatically - whether a
# submission's numbers contradict the lab it came from. A rule that quietly
# stops firing is invisible: every submission passes and nobody is told why.
# The selftest pins each rule to a known-good and a known-bad case.
python3 scripts/lab_report.py selftest || fail "lab_report selftest (see above)"
printf "   %sok%s\n\n" "$G" "$N"

printf "%s6. course org and term agree with the tooling%s\n" "$B" "$N"
# COURSE_ORG and COURSE_TERM in lab_report.py decide where a student's repository
# actually is; submission.md tells them where to look. Next September someone
# changes the constant for the new cohort, and three lines of documentation keep
# quietly naming last year's repository - which exists, is private, and that
# student cannot see. Nothing else would notice.
ORG_TERM="$(python3 -c "
import sys; sys.path.insert(0, 'scripts')
import lab_report as L
print(L.COURSE_ORG, L.COURSE_TERM)
")"
CUR_ORG="${ORG_TERM% *}"; CUR_TERM="${ORG_TERM#* }"
STALE_REFS="$(grep -rnoE '[a-z0-9-]+/mrider-labs-[0-9]{4}-[a-z]+' docs/ --include='*.md' \
              | grep -v "${CUR_ORG}/mrider-labs-${CUR_TERM}" || true)"
if [ -n "$STALE_REFS" ]; then
    printf "   docs name a repository the tooling does not build:\n%s\n" "$STALE_REFS" >&2
    printf "   lab_report.py says  %s/mrider-labs-%s-<student-id>\n" "$CUR_ORG" "$CUR_TERM" >&2
    fail "course org/term drift between docs and scripts/lab_report.py"
fi
printf "   %sok%s  (%s/mrider-labs-%s-<student-id>)\n\n" "$G" "$N" "$CUR_ORG" "$CUR_TERM"

printf "%s7. package install directories%s\n" "$B" "$N"
# On the first day students cloned this repository, a fresh clone could not
# build: three packages installed a `launch` directory that had never held a
# file. Git does not track empty directories, so the folders existed for
# whoever created them and for nobody else - invisible to everyone who already
# had a working build, and breaking every new clone at once.
python3 scripts/check_packages.py || fail "a package installs a directory a fresh clone lacks"
printf "   %sok%s\n\n" "$G" "$N"

printf "%s8. translated documents agree%s\n" "$B" "$N"
# The purchase request exists in two languages because two audiences read it.
# Prose may diverge; the figures may not - a price corrected in one language
# and not the other means the lab and the purchasing office are working from
# different totals, and nobody finds out until an approval is questioned.
python3 scripts/check_translations.py || fail "translated documents quote different figures"
printf "   %sok%s\n\n" "$G" "$N"

printf "%s9. no student identifiers in docs%s\n" "$B" "$N"
# course/roster-*.txt and course/scores-*.tsv are git-ignored because this site
# is public. That protects the files, not the IDs - a student number pasted into
# a worked example on a documentation page is published just as surely, and
# nothing else would notice. Worked examples must use fabricated IDs.
#
# Skipped when no roster is present, which is the case in CI and in any fresh
# clone. This check runs where the data actually is: the instructor's machine,
# before the push.
LEAKED=""
for roster in course/roster-*.txt; do
    [ -e "$roster" ] || continue
    while read -r uniq _rest || [ -n "$uniq" ]; do
        case "$uniq" in \#*|"") continue;; esac
        HITS="$(grep -rl -- "$uniq" docs/ --include='*.md' 2>/dev/null || true)"
        [ -n "$HITS" ] && LEAKED="${LEAKED}  ${uniq} appears in: $(echo $HITS)\n"
    done < "$roster"
done
if [ -n "$LEAKED" ]; then
    printf "   real student identifiers on published pages:\n" >&2
    printf "%b" "$LEAKED" >&2
    printf "   Use fabricated IDs in worked examples - this site is public.\n" >&2
    fail "student identifier in docs/"
fi
printf "   %sok%s\n\n" "$G" "$N"

printf "%s10. order log parses%s\n" "$B" "$N"
# The procurement tables are edited by hand and read by a script. Reformat a
# table - or let an editor prettify it - and the parser silently finds fewer
# line items, under-reporting the spend against an approved budget. Better to
# fail here than to trust a total that quietly dropped a row.
python3 scripts/order_status.py >/dev/null || fail "scripts/order_status.py cannot read docs/order-log.md"
printf "   %sok%s\n\n" "$G" "$N"

printf "%s11. purchase request still adds up%s\n" "$B" "$N"
# order_status.py READS the approved total out of the purchase request, so an
# edit there moves the bar the order log is measured against and nothing would
# notice - the log would keep reporting "under approved" against a figure
# nobody approved. The request is checked against itself: subtotals x 3 must
# equal the stated total.
if python3 scripts/order_status.py 2>&1 | grep -q "does not add up"; then
    python3 scripts/order_status.py 2>&1 | grep -A1 "does not add up" >&2
    fail "the purchase request's own arithmetic is inconsistent"
fi
printf "   %sok%s\n\n" "$G" "$N"

printf "%s12. build pages do not name the traction voltage%s\n" "$B" "$N"
# The durable half of the ADR D-R cleanup. A build page that states the pack
# voltage has to be found and edited every time the chassis class changes, and
# in 2026-08 it was not: four pages still said 24 V seven weeks later, one of
# them a bring-up check reading "Battery is genuinely 24 V - the whole power
# tree assumes it", which would have failed the vehicle that was actually
# bought.
#
# The convention instead: build pages name the ROLE ("the traction pack", "the
# traction rail"), which architecture.md already does throughout - it contains
# no voltage at all. The number is stated once, where a part is selected or a
# check is performed: vehicle.md, bom.md, the order log, and 01-bom-sourcing.md.
#
# 01-bom-sourcing.md is exempt because it is the sourcing page: it quotes
# component ratings (a 6-24 V driver input window, a 12 V contactor coil, DC
# derating) where the number IS the content.
VOLTS=""
for f in $(find docs/build -name '*.md' ! -name '01-bom-sourcing.md' | sort); do
    # 24 V under docs/build/ is always wrong now - the class is 12 V.
    HIT="$(grep -nE '\b24 ?V\b' "$f" || true)"
    [ -n "$HIT" ] && VOLTS="${VOLTS}  ${f}: superseded 24 V\n$(echo "$HIT" | sed 's/^/    /')\n"
    # And no voltage literal on the same line as the traction pack or rail,
    # whichever number it happens to be - that is the line that goes stale.
    HIT="$(grep -nEi '(traction (pack|rail)|pack|battery pack)[^|]*\b[0-9]+ ?V\b|\b[0-9]+ ?V\b[^|]*traction (pack|rail)' "$f" || true)"
    [ -n "$HIT" ] && VOLTS="${VOLTS}  ${f}: traction voltage named\n$(echo "$HIT" | sed 's/^/    /')\n"
done
if [ -n "$VOLTS" ]; then
    printf "   build pages naming a traction-pack voltage:\n" >&2
    printf "%b" "$VOLTS" >&2
    printf "   Name the role - \"the traction pack\" - as architecture.md does.\n" >&2
    printf "   The voltage belongs in vehicle.md, bom.md, and the order log.\n" >&2
    fail "traction voltage named on a build page"
fi
printf "   %sok%s\n\n" "$G" "$N"

printf "%s13. purchase request reconciles with the order log%s\n" "$B" "$N"
# Check 11 verifies the request against ITSELF - subtotals x 3 equal the
# stated total. It cannot see the order log, so the Amendments section can
# drift away from what was actually bought and still "add up".
#
# It did. On 2026-10-01 the request projected 3,348,570 and the log
# projected 3,513,310: three divergences had never been written down (an
# item bought cheaper, an item bought dearer, and a 4th spare unit that the
# "delta x 3" column cannot express). Every one of them was a real purchase.
#
# The two documents are allowed to be structured differently. They are not
# allowed to project different totals.
LOG_PROJ="$(python3 scripts/order_status.py 2>/dev/null | awk '/projected total/{print $NF}')"
REQ_PROJ="$(grep -oE 'Projected total ₩[0-9,]+' docs/purchase-request-2026-fall.md | head -1 | grep -oE '[0-9,]+')"
if [ -z "$LOG_PROJ" ] || [ -z "$REQ_PROJ" ]; then
    printf "   could not read one of the two projections\n" >&2
    printf "     order log: '%s'   request: '%s'\n" "$LOG_PROJ" "$REQ_PROJ" >&2
    fail "cannot reconcile the purchase request with the order log"
fi
if [ "$LOG_PROJ" != "$REQ_PROJ" ]; then
    printf "   the two documents project different totals:\n" >&2
    printf "     docs/order-log.md            %s  (computed from actual rows)\n" "$LOG_PROJ" >&2
    printf "     purchase-request-2026-fall   %s  (approved + Amendments net)\n" "$REQ_PROJ" >&2
    printf "   A divergence was bought and never written into Amendments.\n" >&2
    printf "   Find it, add the row, and update the net AND both languages.\n" >&2
    fail "purchase request does not reconcile with the order log"
fi
printf "   %sok%s  (both project ₩%s)\n\n" "$G" "$N" "$LOG_PROJ"

printf "%s14. every figure is linked, and every link has a figure%s\n" "$B" "$N"
# A figure nobody links to is not a figure, it is a file. And a link to a
# figure that is gone renders as a broken image, which check 4 cannot see
# because it only reads heading slugs.
#
# Two things this must NOT do. It must not search itself, or naming a file
# in the comment above would make that file look referenced. And it must
# only count real image links - the course labs list student deliverables
# like `evidence/rqt_graph.png` in tables, and those are filenames the
# student creates, not figures this repo ships.
ORPHAN=""
for f in docs/images/*.svg docs/images/*.png; do
    [ -e "$f" ] || continue
    b="$(basename "$f")"
    HITS="$(grep -rlF "$b" --include='*.md' --include='*.py' --include='*.yml' \
              --include='*.yaml' docs scripts mkdocs.yml README.md 2>/dev/null \
            | grep -v '^docs/images/' || true)"
    [ -z "$HITS" ] && ORPHAN="$ORPHAN $b"
done
MISSING=""
# A figure lives in docs/images/, or in an images/ folder beside its page (the
# vehicle 2 team's pages, docs/01_development and the rest). Accept either.
while IFS=: read -r page link; do
    [ -n "$link" ] || continue
    rel="$(printf '%s' "$link" | sed -E 's/^(\]\(|src=")//')"
    ref="${rel##*/}"
    [ -e "docs/images/$ref" ] || [ -e "$(dirname "$page")/$rel" ] || MISSING="$MISSING $ref"
done < <(grep -roE '(\]\(|src=")[^")]*images/[A-Za-z0-9._-]+\.(svg|png)' \
             --include='*.md' docs README.md 2>/dev/null | sort -u)
if [ -n "$ORPHAN" ] || [ -n "$MISSING" ]; then
    [ -n "$ORPHAN" ]  && printf "   nothing links to:%s\n" "$ORPHAN" >&2
    [ -n "$MISSING" ] && printf "   linked but absent:%s\n" "$MISSING" >&2
    printf "   Link it from the page it belongs to, or move it to docs/images/archive/.\n" >&2
    fail "orphaned or missing figures"
fi
printf "   %sok%s  (%s live, %s archived)\n\n" "$G" "$N" \
    "$(ls docs/images/*.svg docs/images/*.png 2>/dev/null | wc -l | tr -d ' ')" \
    "$(ls docs/images/archive/*.svg docs/images/archive/*.png 2>/dev/null | wc -l | tr -d ' ')"

printf "%s15. figures and prose quote the carrier as the model computes it%s\n" "$B" "$N"
# Two rules that pull in opposite directions, which is why this is a script
# and not a grep. A SUPERSEDED value must not reappear - it is an old answer,
# and an old answer reads exactly like a current one. But a value someone
# BUILDS TO is deliberately rounded, so a drawing quoting 13.62 or 6.81 is
# wrong the other way. A margin someone CHECKS keeps its digits: 0.05 is not
# rounded to 0.1, because the thinness of it is the whole point.
if ! python3 scripts/check_carrier_numbers.py; then
    fail "carrier figures or prose disagree with cad/drive_encoder_carrier.scad"
fi
printf "\n"

printf "%s16. vehicle geometry agrees across packages%s\n" "$B" "$N"
# A copy that drifts is the hazard, and the Nav2 radii are not copies: they
# are a FLOOR at wheelbase / tan(steer_limit) with margin. Checking them as
# copies would be wrong; checking the inequality is the real contract.
if ! python3 scripts/check_vehicle_dims.py; then
    fail "vehicle geometry disagrees across packages"
fi
printf "\n"

printf "%s17. generated figures match their generators%s\n" "$B" "$N"
# Re-runs every gen_*.py and compares. Generators needing a tool that may be
# absent (openscad, graphviz) are skipped BY NAME and printed - a check that
# quietly tests less than it claims is worse than one that fails.
if ! python3 scripts/check_figures_current.py; then
    fail "a generated figure is stale, or its generator no longer runs"
fi
printf "\n"

printf "%s18. lab tooling layering and the student bundle%s\n" "$B" "$N"
# lab_report.py was one 1,494-line file until 2026-11-07. The split put the
# grader in lab_grading.py, which the bundle deliberately does not copy. Add a
# sibling import to the student half and forget the copy line and the bundle
# still builds, still zips, still looks right - and `lab.sh new 1` dies with
# ModuleNotFoundError on thirteen machines. There is no earlier symptom.
if ! python3 scripts/check_lab_modules.py; then
    fail "lab tooling layering, or what the student bundle ships"
fi
printf "\n"

printf "%s19. record sheets carry a reference, or say why not%s\n" "$B" "$N"
# Every sheet was one blank column reading "(measure during bring-up)" until
# 2026-11-09, which is indistinguishable from an oversight and threw away the
# little that vehicle #1's teardown did produce. A sheet is now either a
# REFERENCE sheet (rows are quantities, each carries #1's value or the limit it
# must clear) or a declared WORKSHEET (rows are samples - calibration points,
# runs, attempts - where a per-row reference is a category error). The third
# shape is what spread to fifteen tables across five pages by default.
if ! python3 scripts/check_record_sheets.py; then
    fail "a record sheet is neither a reference sheet nor a declared worksheet"
fi
printf "\n"

printf "%s20. the motor driver is the one that was bought%s\n" "$B" "$N"
# A Sabertooth 2x32 was specified from a listing in July 2026 and NEVER FITTED;
# a Cytron MDDS30 was bought on 2026-09-29. For six weeks both names were live,
# and the numbers are not interchangeable: 32 A vs 30 A continuous made every
# acceptance gate PERMISSIVE BY 2 A against the board actually on the vehicle,
# and the no-fuse argument on the motor branches rested on a settable current
# limit the MDDS30 does not have. History keeps the old name; live pages may
# not, unless they say in the same block what replaced it.
if ! python3 scripts/check_motor_driver.py; then
    fail "a live page names the Sabertooth, or claims its rating"
fi
printf "\n"

printf "%s21. claims that something is unrecorded carry a date%s\n" "$B" "$N"
# Found twice on 2026-11-09: "No document in this repository records the
# traction pack's chemistry", false since 2026-11-05 when the label was read
# into 03-electrical's switch table - and still sitting in the prose FOUR ROWS
# BELOW that table, from where it was copied into a design document.
#
# An absence claim is the one kind that tells a reader to stop looking, and the
# one kind that goes stale with nothing happening. A date does not make it
# true; it makes it checkable by the reader, which is the next best thing.
if ! python3 scripts/check_absence_claims.py; then
    fail "an absence claim with no date"
fi
printf "\n"

printf "%s22. every published photograph is dated, placed and used%s\n" "$B" "$N"
# The build guide argues from a photograph in sixteen places and, until
# 2026-11-09, showed none of them. Recovering them introduces a hazard the
# drawings do not have: a drawing is reproduced from its generator by check 17,
# so it carries its date implicitly, while a photograph of a superseded part
# reads exactly like one of the part on the vehicle today. Checks 12, 20 and 21
# would all pass a photograph of the Sabertooth that was never fitted, because
# every one of them reads text. The only defence is a written row per file.
if ! python3 scripts/check_photo_manifest.py; then
    fail "a photograph with no manifest row, no date, or nothing linking to it"
fi
printf "\n"

printf "%s23. the light variant is an overlay on main, and nothing more%s\n" "$B" "$N"
# docs/design/adr-light.md states the rule: the light branch differs from main
# only in docs/light/**, mkdocs.yml, and one banner each in README.md and
# docs/index.md. Everything else arrives from main by merge and is never edited
# on light - otherwise every correction to a shared page has to be made twice,
# and the second one is the one that gets forgotten.
#
# Three-dot diff, so this compares against the merge base: commits main has made
# since the last merge are main's business, not a difference light introduced.
if [ ! -d docs/light ]; then
    printf "   %sok%s  (not the light branch - docs/light does not exist here)\n\n" "$G" "$N"
elif ! BASE_REF="$(git rev-parse --verify -q main || git rev-parse --verify -q origin/main)"; then
    printf "   skipped - no main ref in this checkout to compare against\n\n"
else
    STRAY="$(git diff --name-only "$BASE_REF"...HEAD; git diff --name-only HEAD; git ls-files --others --exclude-standard)"
    STRAY="$(printf "%s\n" "$STRAY" | sort -u | grep -vE '^(docs/light/|mkdocs\.yml$|README\.md$|docs/index\.md$|$)' || true)"
    if [ -n "$STRAY" ]; then
        printf "   files that differ from main outside the overlay:\n" >&2
        printf "%s\n" "$STRAY" | sed 's/^/     /' >&2
        printf "   If the change is true of both designs, make it on main and merge.\n" >&2
        printf "   If it is true of light only, it belongs under docs/light/.\n" >&2
        fail "the light branch has drifted from main outside its overlay"
    fi
    BEHIND="$(git rev-list --count HEAD.."$BASE_REF")"
    printf "   %sok%s  (overlay only; %s commit(s) on main not yet merged)\n\n" "$G" "$N" "$BEHIND"
fi

printf "%s24. a wiring claim made in two places says the same thing in both%s\n" "$B" "$N"
python3 scripts/check_wiring_consistency.py \
    || fail "a harness or the pin table disagrees with its other copy"
printf "\n"

printf "%s25. the per-vehicle ROS domain rule is the same in all three places%s\n" "$B" "$N"
# Vehicle N lives in domain 10 + N (docs/design/software.md 3.4). The launch
# files (through mitt_description/config/vehicle_config.py), the environment script and the design page each state it, because each
# is read by someone who will not open the other two. A base that changes in
# one of them puts a laptop in a domain its vehicle is not in - an empty graph
# with no error - or, worse, in a neighbouring vehicle's.
DOM_LAUNCH="$(sed -n 's/^DOMAIN_BASE = \([0-9][0-9]*\)$/\1/p' ros2_ws/src/mitt_description/config/vehicle_config.py)"
DOM_ENV="$(sed -n 's/.*ROS_DOMAIN_ID=\$((\([0-9][0-9]*\) + MITT_VEHICLE)).*/\1/p' ros2_ws/setup_env.sh)"
DOM_DOC="$(sed -n 's/^\*\*Decided .* Vehicle \*N\* uses ROS domain \([0-9][0-9]*\) + \*N\*\.\*\*$/\1/p' docs/design/software.md)"
if [ -z "$DOM_LAUNCH" ] || [ -z "$DOM_ENV" ] || [ -z "$DOM_DOC" ]; then
    fail "could not read the domain base from all three places (launch '$DOM_LAUNCH', env '$DOM_ENV', doc '$DOM_DOC')"
elif [ "$DOM_LAUNCH" != "$DOM_ENV" ] || [ "$DOM_LAUNCH" != "$DOM_DOC" ]; then
    fail "domain base disagrees: vehicle_config.py $DOM_LAUNCH, setup_env.sh $DOM_ENV, software.md $DOM_DOC"
fi
printf "   %sok%s  (vehicle N -> ROS domain %s + N)\n\n" "$G" "$N" "$DOM_LAUNCH"

printf "%sDocs are publishable.%s\n" "$G" "$N"
