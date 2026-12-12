# PLAN-close-stale-arm-issues: close the three pack-clearance issues the drawn pack no longer has, drop two superseded playtest steps

Status: ready
Pair: low
Backlog source: docs/backlog/clear-arm-ready-paths.md (its "Absorbs" list, checked against the code and probe `probes/clear-arm-ready-paths-1/`, BASE 09e8079)
Concept sources: none (bookkeeping only: issue files, two comment lines, PLAYTEST)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Three open issues describe clearances against geometry that is either no longer drawn or no longer in the way. Two playtest steps were kept only because a backlog draft cited them. Closing them keeps `docs/issues/` and `docs/PLAYTEST.md` honest; the live remainder is in PLAN-clear-arm-ready-paths and PLAN-tube-clearance-residuals (both draft).

## Scope

- In: delete three issue files and their code links; edit one sentence of issue 26-11-02-13; delete PLAYTEST steps P-REN-23 and P-ARM-05.
- Out: any code change beyond the three `\todo` lines; retiring the undrawn pack code itself (issue 26-11-02-13 stays open); the tube issue 26-10-19-02 and P-ARM-23 (stay; PLAN-tube-clearance-residuals); the backlog draft `docs/backlog/clear-arm-ready-paths.md` (human-owned; the developer replaces it); history files under `docs/reports/`.

## Current state

- `docs/issues/high-26-10-20-03-light-arm-ready-path-through-bracket.md` and `docs/issues/low-26-10-20-05-ready-paths-graze-brackets.md` measure the ready paths against `packBrackets` and `packWingsOutsideMm` (`src/unbound/animation/pack_shell.hpp`, `pack_wings.hpp`). Nothing draws either; issue `low-26-11-02-13-retire-undrawn-pack-code.md` says so and lists both issues as "resting on this code". The drawn pack is the ridge (`src/unbound/render/pack_ridge.hpp`).
- `docs/issues/high-26-10-20-04-heavy-gun-ready-path-through-pack.md`: the probe finds no floored and no negative pack-body value on any ready path past the arm root. Heavy guns 18 and 21 (side +1) clear the body by 385.00 mm and 250.28 mm. The assertion it asks for moves to PLAN-clear-arm-ready-paths.
- Code links: `src/unbound/animation/pack_shell.hpp` lines 95 and 96 (`/// \todo ISSUE 26-10-20-03 ...`, `/// \todo ISSUE 26-10-20-05 ...`, on `packBrackets`) and line 159 (`/// \todo ISSUE 26-10-20-04 ...`, on `packBodyOutsideMm`). No other code links (`grep -rn 'ISSUE 26-10-20-0[345]' src unbound tools tests`).
- `docs/PLAYTEST.md`: P-REN-23 (its knowns are exactly these three issues) and P-ARM-05. Both are marked DROP-SUPERSEDED in `docs/reports/2026-12-11-playtest-triage-tables.md` (by P-REN-59, P-ARM-58, P-ARM-62, P-ARM-70, P-ARM-57), and kept only because the backlog draft cited them (`docs/reports/2026-12-11-playtest-triage.md`).

## Design

Documents and comments only; no build or test change.

## Acceptance criteria

- The three issue files are gone; `grep -rn '26-10-20-0[345]' src unbound tools tests docs/issues docs/status docs/STATUS.md docs/PLAYTEST.md` prints nothing.
- `docs/issues/low-26-11-02-13-retire-undrawn-pack-code.md`'s "Issues resting on this code" sentence names only 26-10-20-06.
- `docs/PLAYTEST.md` has no P-REN-23 and no P-ARM-05 line; no other P-ID is renumbered.
- `python3 scripts/check_docs_refs.py --check` passes; `bazel build //src/unbound/animation:pack_shell` builds.

## Test contract

None: no public function changes. The tester has nothing to add.

## Playtest steps

None.

## Sequencing

1. Delete `docs/issues/high-26-10-20-03-light-arm-ready-path-through-bracket.md`, `docs/issues/low-26-10-20-05-ready-paths-graze-brackets.md`, `docs/issues/high-26-10-20-04-heavy-gun-ready-path-through-pack.md`.
2. In `src/unbound/animation/pack_shell.hpp`, delete the three `/// \todo ISSUE 26-10-20-0[345] ...` lines (and nothing else).
3. In `docs/issues/low-26-11-02-13-retire-undrawn-pack-code.md`, change "Issues resting on this code, to close or move with it: 26-10-20-03, 26-10-20-05, 26-10-20-06 (its body's sub-cell features may carry into the ridge)." to "Issue resting on this code, to close or move with it: 26-10-20-06 (its body's sub-cell features may carry into the ridge)."
4. In `docs/PLAYTEST.md`, delete the P-REN-23 and the P-ARM-05 bullet.
5. Run `python3 scripts/check_docs_refs.py --check` and `bazel build //src/unbound/animation:pack_shell`.

One commit; message names the three closed issues and the two dropped playtest steps.

## Open questions

None.

## Ready checklist (planner)

- Issue IDs exist (`ls docs/issues`): 26-10-20-03, 26-10-20-04, 26-10-20-05, 26-11-02-13, 26-10-20-06. Yes.
- Every claim cited from the code, the issue files, the triage report or the probe output. Yes.
- `check_docs_refs.py` scans only source suffixes (`SOURCE_SUFFIXES`), not markdown. So the backlog draft's markdown links to the three deleted files do not fail the gate; they dangle until the developer replaces that draft.
