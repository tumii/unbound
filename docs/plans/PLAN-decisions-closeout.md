# PLAN-decisions-closeout: remove the links of issues the developer closed in the open-decisions review

Status: ready (developer: merge it right after the plan now running, match-rules-2-spawn-gate-and-flags, lands; run it alone, see Blast radius)
Pair: low (comment and text edits only, one commit, every edit given literally below; no logic, wire, sim or threading change)
Backlog source: docs/backlog/open-decisions-review.md: "One session with the planner, point by point: each one is either closed (a verdict recorded, the issue deleted or rewritten, …) or turned into a plan that fixes it."
Developer verdicts this plan carries out (planning session):
- 26-07-19-06 (c): "Keep 720 deg/s".
- 26-09-28-21: "Approve, close".
- 26-09-19-10: "Leave it, close".
- 26-10-06-01 and 26-10-21-14: "Close as superseded" (by the armour notes in `playtest-findings-11-02.md`).
- 26-09-19-04: "Accept the tip above, fix the texts".
Concept sources: none (bookkeeping).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Six decided issues still carry code links, so they cannot be deleted without a code edit (`scripts/check_docs_refs.py` requires every link to name an existing issue file). This plan removes those links, corrects the two scene-script texts the railgun verdict contradicts, and deletes the six issue files.

## Scope

- In: the link lines and text below, and deleting the six issue files.
- Out:
  - Any behaviour or value change: the protector keeps 720 deg/s, `mode_changes` stays, the loadout hint stays where it is, the anatomy and optics stay as drawn.
  - The other open-decisions verdicts. Their plans and the orchestrator's bookkeeping are listed in `docs/plans/PLAN-runway.md`.

## Current state

The links, each verified by `grep -rn 'ISSUE <id>'`:

| Issue file | Link locations |
|---|---|
| `docs/issues/low-26-07-19-06-weapon-csv-tuning-pass.md` | `unbound/common/weapon/weapons.hpp:19` `/// \todo ISSUE 26-07-19-06 …` |
| `docs/issues/low-26-09-28-21-decide-mode-changes-wire.md` | `src/unbound/net/messages.hpp:242` `/// \todo ISSUE 26-09-28-21 …` |
| `docs/issues/low-26-09-19-10-decide-loadout-hint-placement.md` | `src/unbound/app/config_menu.cpp:589-590` (a two-line `// ISSUE 26-09-19-10 …` comment) |
| `docs/issues/low-26-10-06-01-anatomy-proportion-decisions.md` | `src/unbound/render/anatomy_mesh.hpp:34` `/// \todo ISSUE …`; `unbound/modelling/suit/anatomy.cpp:45` `// ISSUE …` |
| `docs/issues/low-26-10-21-14-helmet-optics-read-as-a-smile.md` | `unbound/modelling/suit/body.hpp:600` `/// \todo ISSUE …` |
| `docs/issues/low-26-09-19-04-decide-rail-idle-tip-above-capsule.md` | `unbound/kinematics/weapon_pose.hpp:581` `/// \todo ISSUE …`; `tools/scene_viewer/scenes/arm_j_railgun_idle_side.sh:2` and `tools/scene_viewer/scenes/arm_e_railgun_back_idle.sh:3` `# ISSUE …` |

`arm_e_railgun_back_idle.sh` lines 7–8 read "Wrong: a gap between the arm's end and the railgun, the railgun buried in the back or above the helmet."

## Design

Delete each link line listed above (the whole comment line, or both lines of the `config_menu.cpp` comment). Change nothing else on the neighbouring lines, except:
- `arm_e_railgun_back_idle.sh`: "the railgun buried in the back or above the helmet" becomes "the railgun buried in the back. The tip may stand above the helmet top: the idle cap follows the held pose's top".
- `arm_j_railgun_idle_side.sh`: no text there calls a tip above the helmet wrong (its "Wrong:" list is about the side, the grip and the pack), so only the link line goes.
- If a Doxygen block loses its only `\todo` line, the block stays otherwise as it is.

No new code, target or dependency.

### Public API sketch

None. Comment-only edits.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/common/weapon/weapons.hpp` | `//unbound/common:weapon` | 811 |
| `unbound/modelling/suit/body.hpp` | `//unbound/modelling:suit` | 391 |
| `unbound/kinematics/weapon_pose.hpp` | `//unbound/kinematics:weapon_pose` | 315 |
| `src/unbound/net/messages.hpp` | `//src/unbound/net:messages` | 100 |
| `src/unbound/render/anatomy_mesh.hpp` | `//src/unbound/render:anatomy_mesh` | 31 |

The edits are comment-only, but they invalidate most of the tree's compile and test cache once. That is why every hot-header link removal from the review is gathered into this one plan. The orchestrator runs it alone, not beside a plan that needs fast rebuilds.

Size: 9 files edited, 6 issue files deleted, one commit, about 15 coder turns.

### Derived data

None.

## Acceptance criteria

1. `rg -n 'ISSUE (26-07-19-06|26-09-28-21|26-09-19-10|26-10-06-01|26-10-21-14|26-09-19-04)'` over the repo is empty, and the six issue files are deleted.
2. `git diff` shows only removed comment lines plus the one `arm_e_railgun_back_idle.sh` sentence.
3. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

No public function changes; the tester adds nothing. The existing suite passing is the check.

## Playtest steps

None.

## Sequencing

1. All edits and the six deletions in one commit.

## Out of scope / follow-ups

See `docs/plans/PLAN-runway.md`, "Open-decisions review: verdicts".

## Open questions

(none)

## Ready checklist (planner)

- [x] No API; every edit literal.
- [x] Every location cited from `grep` run for this plan.
- [x] No dependency change; blast radius stated, hot-header edits gathered into one plan.
- [x] Simulation invariants untouched.
- [x] Open questions empty.
