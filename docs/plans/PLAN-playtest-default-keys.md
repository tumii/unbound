# PLAN-playtest-default-keys: name the current default keys in the playtest steps

Status: ready
Pair: low
Backlog source: none (developer, bookkeeping audit docs/reports/2026-10-31-debt-critic.md, finding 2.4)
Concept sources: none
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`docs/PLAYTEST.md` still names keys from before the defaults changed, so a tester following a step presses the wrong key and reports a false failure. After this plan every key a step names is the key the game binds by default.

## Scope

- In: key names in `docs/PLAYTEST.md`; the prose under the tables in `docs/KEYS.md` where it disagrees with the tables and with `configs/default.input.cfg`.
- Out: code, configs, tests, the meaning of any step, and the steps' verdicts. On-screen tutorial text and its map data are out; a mismatch found there becomes a line in the report, for an issue file. P-MOV-05's ski lock wording is out (separate draft).

The developer lets this plan write `docs/PLAYTEST.md` and `docs/KEYS.md`, which the orchestrator normally owns.

## Current state

`configs/default.input.cfg` is the truth. Its current defaults:

| Action | Bind key | Default | Steps wrongly say |
|---|---|---|---|
| Marker laser | `bind_marker_laser` | Mouse Middle | V (V opens the voice menu) |
| Trajectory preview, hold | `bind_trajectory_preview` | Left Alt | C (C cycles the view) |
| View cycle | `bind_toggle_view` | C | Z |
| Slice/side view | `bind_toggle_slice_view` | unbound | X |
| Direct views | `bind_view_first`, `bind_view_third_1..3` | unbound | Z, X or digits |
| Loadout screen | `bind_loadout_screen` | L | N (N is the match summary) |

Known places, from the audit; treat the list as a start and grep the whole file:

- V as laser: P-WPN-14, -16, P-ARM-13, P-REN-14, P-VIS-04, P-COLOR-05, P-PERF-01, -02, -04, -06.
- C as trajectory hold: P-REN-14.
- N as loadout: ARM section settings, P-REN-28, P-HUD-10, -17, P-CFG-03, -06.
- Z, X for views: ARM and REN section settings, P-REN-03, -15, -18, P-HUD-13, -18, P-MOD-07, P-SHELL-01.
- `docs/KEYS.md` prose: line 125 (Z, X), line 135 (`bind_toggle_view` (Z)), lines 157-158 (Z, X in the tutorial), the Z in the F5 row.

## Design

Rewrite each mention by what the game does today, checked against the config file and, for a mention whose context is unclear, the binding's code. Mentions that are correct, such as a letter inside the voice menu or a key in the tutorial's own legs, stay. A step that needs an unbound action says so: name the setting to bind it in the step's settings line (for example `bind_toggle_slice_view`) rather than a letter. Where a step means "whichever view key", use "the view key (C)".

Keep each step's ID, order and wording otherwise.

### Blast radius

Two markdown files, no build target. No rebuild beyond the docs check.

## Acceptance criteria

- Every key in `docs/PLAYTEST.md` and the prose of `docs/KEYS.md` matches `configs/default.input.cfg`, or the step binds the action itself.
- No step ID is added, removed or reordered.
- The diff touches only those two files.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

No tests; the tester is skipped for this plan.

## Playtest steps

None. The next playtest session uses the rewritten steps.

## Sequencing

One commit per file. Runs alongside any plan that does not touch these two files.

## Open questions

(none)
