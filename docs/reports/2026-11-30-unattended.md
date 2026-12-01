# Unattended run 2026-11-30

Next: D4, O1

## Decisions
- D1: PLAN-tutorial-prompts runs before PLAN-tutorial-legs (both edit `src/unbound/tutorial/steps.hpp`; sequential avoids a conflict resolution the orchestrator may not write).

- D2: tutorial-prompts merged without art critic: the scene viewer cannot show a tutorial phase; popups go to P-MOD-87.
- D3: tutorial-legs and backside-leftovers-skin run in parallel (disjoint files); backside-leftovers-deep waits for skin (shared `suit_mesh.cpp`).

## Open points

## Plans

### PLAN-tutorial-prompts
Map and loadout steps raise MAP SCREEN / LOADOUT SCREEN popups, the name prompt is panel-only, and the mouse-wheel hint moved to the walk-right step. Low pair, no fix rounds, reviewer nits only; no screenshots (viewer cannot show a tutorial phase).
MERGED 91aeab3, 899 unit + 17 smoke.
Checklist: STATUS unchanged (summary still holds); status/modes.md touched: tutorial bullet; issues unchanged (none filed or closed); PLAYTEST touched: P-MOD-87; KEYS unchanged (no binding); MAP unchanged (no header added/moved); plan deleted; worktree removed; no journals.

### PLAN-tutorial-legs
Leg A's wall now runs from the roof onto pillar A's opened rim, B has a disc-jump catch tube, the rubber pads are grey and leg E has one orb hookable from D's centre. Normal pair, no fix rounds; reviewer nits only (two Python lines over 100 chars, a docstring wrap in `signs()`, a stale "east face" comment in `director_test.cc` `rideFirstWall`, criterion 5's 1 mm tolerance). No art critic: the plan asked for no scene shots.
MERGED 6290587, 899 unit + 17 smoke.
Checklist: STATUS unchanged (summary still holds); status/modes.md touched: tutorial bullet; issues unchanged; PLAYTEST touched: P-MAP-114; KEYS unchanged; MAP unchanged (no header); plan deleted; worktree removed; no journals.
