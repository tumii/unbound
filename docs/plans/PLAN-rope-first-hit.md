# PLAN-rope-first-hit: rope legs and the hook's cast on the exact query

Status: ready
Branch: feature/physics-exact
Pair: normal
Backlog source: none; `docs/reports/2026-12-22-physics-review.md` R1 and X3 (grapple cast), ISSUES 26-10-25-05 and 26-10-25-07, piece PX-7 of `PLAN-RUNWAY-physics-exact.md`
Concept sources: none
Owner of the plan: planner + developer.

## Goal

Ropes stop being the most expensive thing in the simulation, and no leg passes through a structure when a bend shifts.

## Scope

- In: `sweepLeg`; the far leg of a rope anchored to the world; the solids part of `grappleCast`.
- Out: the terrain samples along a rope and in the cast (see Evidence); hook against agents and flags; the owner's end, rims, thin bars and deployable targets (R2 to R7, PX-9).

## Current state

- `physics/grapple_step.cpp`, `sweepLeg`: sweeps a 3.75 mm sphere (`k_leg_sweep_radius_mm`) along a leg, per solid in pieces of 500 mm with up to 64 samples each.
- `updateRopePivots`, step 4: the far leg is swept only when the far end moves. A pivot can shift while the anchor stands still (ISSUE 26-10-25-05).
- `physics/grapple.cpp`, `searchSegment`: `grappleCast` splits its range into 1 m segments and in each tests solids with `sweptStructureContacts`, then agents and flags.
- `physics/first_hit.hpp`: `firstHit` and `firstSolidHit` give the exact first contact.

## Design

No new package edge, thread, config key, wire or map format; no public signature changes.

1. **`sweepLeg`** keeps its signature and its `keep` predicate. Its body becomes: candidates of the leg's box grown by the sweep radius plus `k_solid_query_pad_mm`; skip a candidate that `keep` refuses, or, with a grid, a static one whose grid box grown by the same margin the leg misses (`segmentMeetsBox` up to the best t so far); then `firstHit` with a sphere of `k_leg_sweep_radius_mm` and `t_max` = the best t so far. The least t wins, the lower index on a tie. `k_leg_sweep_piece_mm` goes. `firstSolidHit` is not used because the callers choose solids by predicate.
2. **Far leg**: step 4 runs whenever there is a pivot. For a rope anchored to a structure that structure is left out of the sweep, as in step 3; step 5 handles it.
3. **`grappleCast`**: one `firstSolidHit` over the whole range with a sphere of `k_hook_radius_mm`. The segment loop keeps agents and flags and ends early once a segment starts at or beyond the solid's distance. The solid wins when its distance is at most the agent's or flag's. The anchor is the hook centre at the contact, rounded to whole mm.

Doxygen to change: `updateRopePivots` ("exact to within a fraction of that radius" becomes exact; step 4's condition and the anchor's structure left out), `grappleCast` (only agents and flags are split into segments).

### Evidence

Probe `probes/rope-first-hit-1` (BASE `086386a30`), a working version as patches, on a busy machine:

| Scenario, 16 agents in `ubd_skatepark` | Mean step | p99 | Worst |
|---|---|---|---|
| 12 swinging, 4 casting, today | 2.97 ms | 4.7 | 7.3 |
| with this plan | 0.86 ms | 1.6 | 2.3 |
| all 16 casting at once, today | 1.18 ms | 13.4 | 17.4 |
| with this plan | 0.38 ms | 2.5 | 2.7 |

- The swinging agents keep all 12 ropes to the end, as today, with about 1 % more bends (9.08 against 8.98 on average).
- Terrain: the exact segment test takes 53 µs per leg against 33 µs for the samples, and agreed with them on all 41,314 legs. The samples stay.
- All 57 linkable `physics` test files that use rounds or `stepWorld` pass, the grapple tests included; only `kernel_identity_test`'s main hash moves. Tests in `server` and `client` were not run.
- The far leg of an anchored rope never met a second structure in this scenario, so step 2 has its proof only from the test below.

### Blast radius

Files: `grapple_step.{hpp,cpp}`, `grapple.{hpp,cpp}`, `kernel_identity_test.cc` (hash), two issue files deleted; one module; roughly 30 coder turns.

### Derived data

- Main kernel hash: moves; re-pinned in this plan. The ski-lock hash must not move.
- Snapshot version, baked maps: unchanged. Replays with ropes diverge; a new game version is cut at the branch end.
- The `skatepark_rope` baseline of the perf gate improves; the orchestrator records it again after the merge.

## Acceptance criteria

- Neither `grapple_step.cpp` nor `grapple.cpp` calls `sweptStructureContacts`.
- `updateRopePivots` sweeps the far leg on every call that has a pivot.
- `skatepark_rope` for 20 s: 12 ropes attached to the end, and `sim.step_world`'s mean at most half of the same machine's value before the plan, measured back to back.
- The files and links of ISSUES 26-10-25-05 and 26-10-25-07 are gone.
- `kernel_identity_test` passes with one re-pinned hash.

## Test contract

`updateRopePivots`:
- A rope anchored to the world, bent round an edge, whose bend shifts along that edge until the far leg would cross a second structure: it bends there as well or snaps; no leg crosses the structure.
- The same rope with nothing in the way: the anchor's own structure never adds a bend by itself.
- A 20 mm thin box anywhere along a 40 m leg is met, from many offsets.
- Same result with and without a structure grid, on a baked map.

`grappleCast`:
- A thin plate at the near end, middle and far end of the range: attached at the plate, anchor at the hook radius from its face to within 1 mm.
- An agent before a solid, a solid before an agent, and terrain before both: the nearest wins.
- Start touching a solid: attaches there.

Smoke: a hook fired at a structure in a loaded map attaches and pulls.
Do not test: timings, the number of candidates.

## Playtest steps

None. The rope behaves as before; PX-9 changes how it feels.

## Sequencing

1. `sweepLeg`. 2. The far leg. 3. `grappleCast`. 4. Doxygen, hash, issues.

Runs beside PX-6: only `kernel_identity_test.cc` is shared. The second to merge pins the hash again.

## Open questions

None.
