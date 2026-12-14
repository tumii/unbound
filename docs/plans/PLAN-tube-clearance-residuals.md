# PLAN-tube-clearance-residuals: tube switch residuals cleared or accepted with their depth

Status: draft (refreshed findings only; not planned. The sections from Scope onwards are still to be written with the developer.)
Pair: normal (to confirm when planned)
Backlog source: docs/backlog/clear-arm-ready-paths.md (split off: the tube switch is its own motion, not the arm ready path)
Concept sources: none yet (presentation only)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Each tube clearance residual of issue 26-10-19-02 is cleared, or accepted with its depth recorded in `measureTubePaths`' Doxygen (the issue's done-when).

## Current state

- Issue 26-10-19-02 (Tube clearance residuals), items (a), (b), (d), (e), (f); code links in `unbound/modelling/suit/tube_arms.hpp` and `src/unbound/animation/tube_layout.hpp`.
- PLAYTEST P-ARM-23 (its known part is (a)) and P-REN-59 (settles (b)).
- Probe `probes/clear-arm-ready-paths-1/` (BASE 09e8079) ran `tube_switch_test` and `tube_layout_test` at HEAD (both pass); their full `[measured]` logs are in its `output.txt`. In the per-suit, per-slot, per-gun lines at pitch 0 (`gun clearance body ... main ... waist ...`, from `measureTubePaths`), the switching gun's least clearance against body, main orbs and waist orbs is never negative: least body 0.0, main 0.0 (medium slot 0), waist 48.1.
  - So P-ARM-23's "small slot dips about 5 cm into the main and waist orbs" and the per-slot figures in `measureTubePaths`' Doxygen may be stale. Check them against these logs first, and check that 0.0 is a real contact at the stow (time 0 ms) rather than a floor.
  - The `shape_step_mm` excess of (a), and the tube-into-gun and tube-into-body depths of (b) and (f), are in the same logs; not yet compared with the issue's figures.
- `tube_layout.cpp` changed after the issue's last refresh (2026-11-28), so the issue's figures predate the code.

## Open questions

1. Which residuals are accepted as drawn (the tube roots inside the ridge, item (b) body) and which must clear?
2. (d) needs a stow-against-stow measuring report first: in this plan or before it?
3. P-ARM-23: rewrite its known part from the refreshed numbers, or drop it if the dip is gone?
