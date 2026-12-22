# PLAN-RUNWAY-physics-exact: contacts that are right and cheap, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/physics-exact`, worktree `.claude/worktrees/physics-exact`
Concept rows: `guidance/unbound - numbers - armors.csv` row "energy-regen [per s],500,750,1000" (PX-2). `guidance/deviation-shield-regen-slope.md` touches the shield and stays as it is. Everything else is engineering, no row.
Source: the developer's request of 2026-12-22, "plan a runway/ feature branch for the physics review findings: 2026-12-22-physics-review.md". Finding ids (E1, X2, W5, R3 ...) are that report's, `docs/reports/2026-12-22-physics-review.md`.
Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

The branch, its worktree and this file are the whole state of the series (docs/ORCHESTRATION.md, "Feature branches").

## Goal of the series

- Rounds, agents and ropes stop at the first solid on their path, at the right place and with the right normal: no tunnelling, no bounce off ground that was never reached, no push through the floor.
- One exact first-hit query replaces the sampled sweeps. It is also what makes a rope cheap.
- A server tick and a route rollout cost less; the bit-identical cuts land first.
- Ropes behave at walls, edges and pipe rims, and let go of a destroyed deployable.

Must not change: the feel of the shield, whole-millimetre state, the purity of `stepWorld`, light and heavy energy.
Budget: no scope of `tools/bench/perf_gate.py` regresses past its thresholds at the branch end.

## Decisions that bind

All by the developer (2026-12-22); the first five are recorded in the report's section 8:

- Hash changes are acceptable; the exact sweep is unparked and belongs to this series.
- The medium suit's energy fraction is fixed (E5). The shield keeps today's behaviour and gets a comment.
- Whole-millimetre positions stay. Only the ballistic aim is aligned with the round (X1, option 1). A finer state is `PLAN-sub-mm-state.md`, parked, not in this series.
- A rope lets go when its deployable is destroyed (R6).
- A rope bends on a round rim and snaps at the second edge (R7, R4).
- An attached rope is solved from the capsule centre (R2): pivots, legs, length and pull. The rope's last stretch to the launcher on the arm is purely visual; nothing in the simulation reads it.
- Routes get a rework in a separate plan. The search checkpoints (W3) go there, and every route check is parked until then.

Planner's choices, open to the developer's veto:

- Energy fraction (PX-2): carried in the existing `jet_drain_millis`, which already means "energy owed". No new field, no snapshot version bump, light and heavy bit-identical.
- Aim (PX-3): only the final bisection rounds; the scan stays unrounded, so a mark out of reach costs nothing extra (ISSUE 26-09-30-32 (c) is about that case).

## Measured facts

From the report, BASE `4d03cd921`; probe code was not kept:

- Tight grid boxes: 7.65 -> 0.37 candidates per agent query on `arx_novena_ta`; 45 baked maps, 150,000 random contact queries each, 0 mismatches; both kernel hashes unchanged; 201 of 202 tests in `physics`, `world` and `route` pass, the one failure being the test that asserts the sphere box.
- W1 + W2, instructions for one probe run (three rollouts, three replays): `arx_novena_ta` 17.2 -> 3.2 G, `raindance_t1` 10.9 -> 4.7 G, `katabatic_ta` 4.9 -> 2.9 G, `dangerous_crossing_t2` 1.8 -> 1.4 G.
- One `updateRopePivots` call near structures: mean 0.17 to 0.46 ms, worst 7.4 ms; `sweepLeg` is 98 % of it. An agent's whole tick is about 4 µs.
- After W1, inclusive shares of `stepWorld` on `arx_novena_ta`: ski surface queries 44 %, volume contact 15 %, body contacts 13 %, grid lookups 12 %.

From planning (standalone models, not the repo's code):

- Energy rule of PX-2 over 100 ticks from empty: 500 / 750 / 1000; a full pool is stable. Medium empty to full: 267 ticks instead of 286.
- Aim, stored round against the mark, moving shooter, mortar at its 100 m/s, 395 reachable marks between 20 and 280 m: mean miss 5.9 mm and worst 53 mm today, 1.6 and 13 mm with a rounded bisection. Rounding costs about 40 % per simulated tick (13.0 -> 18.4 ns).

Dependents (`bazel query 'rdeps(//..., <target>)'`): `world:structure_grid` 1024, `world:map_data` 1022, `//unbound/state:agent` 966, `world:structure_footprint` 661, `physics:solid_set` 447, `physics:sim` 432.

## Branch rules

- Merges from `main`: allowed. `feature/spectating` changes `physics/world_step.cpp`, the snapshot version and the kernel hash; when it reaches `main`, merge `main` here before the next piece that moves a hash.
- Kernel hashes: may change, in pieces marked "moves" only. A piece marked "identical" that moves one is wrong. When a merge conflicts on a pinned hash, neither side's value is right: re-pin from the merged code in the merge commit and name both causes. Snapshot version: the higher side's, plus one when both sides changed the layout.
- Snapshot format: only PX-9 may change it.
- Hash-moving pieces run one at a time, so each re-pin has one cause.
- Route checks are parked: no piece runs `//tools/scene_replay:scene_replay_route_smoke_test`, and a recorded route that no longer captures is not a finding. When the full gate at the branch end fails on one of its cases, that case is disabled with a link to ISSUE 26-12-16-03, as the two disabled ones are.
- Issue ids and playtest ids: taken at the time of filing. Playtest ids are provisional until the merge into `main`.
- Smoke: deferred (`.smoke-deferred`) until "Branch end".

## Pieces

| Id | Plan | Findings | Hash | Pair | Needs | State |
|---|---|---|---|---|---|---|
| PX-1 | `PLAN-structure-grid-tight.md`: tight grid boxes, surface height on the grid | W1, W2 | identical | normal | - | **merged** |
| PX-2 | `PLAN-energy-remainder.md`: medium regeneration, shield comment | E5 | moves | normal | - | ready |
| PX-3 | `PLAN-aim-rounds-as-round.md`: ballistic aim flies the stored round | X1 | identical | normal | - | **merged** |
| PX-4 | Rope bench scenario, then a re-profile of firefight, laser, rope and a lone agent | R1, 26-10-25-07 | - | low | PX-1 | planned |
| PX-5 | The exact first-hit query, a leaf with no user yet | X3 | identical | high | PX-1, probe | planned |
| PX-6 | Rounds on the query; the earliest surface wins | E1, E3, E4 (rounds), 26-09-28-14 | moves | high | PX-5 | planned |
| PX-7 | Rope legs on the query | R1, 26-10-25-05, -07; R5 if cheap | moves | normal | PX-4, PX-5 | planned |
| PX-8 | Agents on the query; push-outs | E2, E4 (agents), X2, X3, 26-10-18-15, 26-12-16-06 | moves | high | PX-6 | planned |
| PX-9 | Rope behaviour, split in two: pivots and rims (R2, R3, R4, R7, 26-10-25-08); the deployable target (R6, wire) | R2, R3, R4, R6, R7 | moves | normal | PX-7 | planned |
| PX-10 | Lean step for one agent and no rounds; shared ski candidates | W5, W4 | identical | normal | PX-4, PX-8 | planned |
| PX-11 | `PLAN-physics-exact-cleanup.md` | leftovers | - | low | all | at the branch end |

PX-1, PX-2 and PX-3 touch disjoint files except `physics/BUILD.bazel`; two of them can run in parallel.

What the planner of each later piece starts from:

- **PX-4.** Several agents swinging on ropes near structures, as `tools/bench/scenarios/skatepark_rope.sh` on `layout.sh`, added to `SCENARIOS` in `perf_gate.py`; the baseline is recorded by the orchestrator. Verify by a run that the hooks attach and hold. The re-profile decides PX-10's content and whether anything of W6 and W7 is worth a piece.
- **PX-5.** Input: a segment or an upright capsule moving in a straight line, a radius (0 for shockwave parts, 7.5 mm for the rope, the body's otherwise), one primitive. Output: the first time of contact in [0, 1], the normal and the contact point there.
  - Planner's leaning for convex solids (box, wedge, frustum, sphere, capsule): the distance between a convex body moving in a straight line and a convex solid is a convex function of time. A Newton step from the start therefore never overshoots the first contact and ends early when the distance stops falling, which is the common case of a rope lying along a wall. The existing overlap functions already return that distance and its normal when asked with a large radius.
  - Arcs and bends are not convex: solve the shells, cuts and lips piecewise, as `segment_solid.cpp` does for radius 0, or bracket each piece and refine. A sloped arc's reported penetration is scaled by the shear; do not take it for a distance unchecked.
  - Probe before ready: iterations, worst time and disagreement against a dense sampled sweep on baked maps, per kind and radius, with grazing and parallel legs over-represented. The decision rule and a sanity line go into the brief.
- **PX-6.** Gather the times of impact of map edge, region faces, ceiling, ground, pinch and solids, respond once to the earliest. Solids touched at t = 0 go into the sweep's `skipped` list and the rest is swept. Acceptance from the report: a part at 69.4 m/s stops at 100, 600 and 1200 mm solids from every start offset; the same shot leaves a wall with the same velocity with and without a floor behind it; a round touching a slab still stops at the wall. `beam_segment_step_world_test`'s 2 m box goes back to a thin one.
- **PX-7.** `sweepLeg` uses the query; the terrain part can use `segmentSolidLength`. The far leg is re-swept when its near point moves. Judge by PX-4's scenario.
- **PX-8.** Two plans if it passes a dozen files: first E2 (a horizontal fallback normal by agent order; the push swept against terrain and structures, the other agent takes the rest) with X2 (depth per face over the whole axis), then the agent sweep. Acceptance: two agents at the same x, y on `flatFloor` both end at or above the floor. Look at 26-12-16-04 and -05 while there.
- **PX-9.** R2: `updateRopePivots` takes the capsule centre as the owner end, so the band's two owner ends become one and a view turn no longer moves a pivot; the hook still leaves the muzzle when cast. The drawn rope adds a last leg from the point nearest the owner to the muzzle, in every view that draws it. R7's storage is worked out in the report: `k_edge` on the arc, one feature per sweep end, `admits` unchanged. R6 adds a `k_deployable` target: snapshot version, kernel hash and replays together.
- **PX-10.** Re-read W4 against the code after PX-8. The closed form for the ledge top moves the hash and is left out unless the developer wants it.

Follow-up, not planned (the orchestrator files an issue for each group that has none, when the branch merges):

- X4: vertical terrain contact, no swept terrain test for agents, regions sampled at three points, the tick's rest dropped after a contact, contacts in index order, fixed-step line marches, sampled arc lips.
- W6 and W7, until PX-4's re-profile says otherwise.
- Section 7: in-tree sin, cos, atan2 and exp, only if routes are trained on one CPU type and replayed on another.
- For the route rework (ISSUE 26-12-16-03): W3, whose resume rules are in the report's section 5, and the follower asking for the surface height once per leg. The unmerged branch `route-pass-clusters` changes the same files.

## Branch state (orchestrator)

- Forked from `main` at `4d03cd921`; `main` last merged in: never.
- Branch head after the last merge: 24b4017d5 (PX-1).
- Open issue files the branch filed: low 26-12-22-31.

## In flight (orchestrator)

Nothing.

## Resume here (orchestrator)

PX-1 and PX-3 are merged. The planner writes PX-4 and probes PX-5; both can start.
PX-2 moves a kernel hash: it waits until `feature/spectating` is in `main` and `main` is merged in here.
Next free issue number: 26-12-22-32.

## Leftovers for the cleanup plan (orchestrator)

- PX-3 nits: `ballisticFlight`'s `k_none` loop is a second unrounded integration beside `freeFlightStep`, and no test ties the two; rounding to stored units is written in `projectile.cpp`, `free_flight.cpp` and `ballistic_aim.cpp`; `closest_mm` and `range_mm` have no test with `k_stored`; `free_flight_test`'s step comparison passes when a round leaves the map early; `TheStoredMortarShellPassesAReachableMarkWithinCentimetres` asserts "never below the mark", which a retuned mortar can break for a rare mark although the code is right (`ballisticLaunchDirection`, "No midpoint above").
- PX-1 nits: `ABodySphereTouchingABoundingSphereAndOneMillimetreFartherMatch` (`surface_contact_test.cc`) probes the edge of the old box; `structure_grid_test`'s random layouts leave out `k_capsule`. The planned speed-up was not measured on the merged code.

## Held playtest steps (orchestrator)

None yet. PX-1 to PX-3 need none; their effects are asserted by tests.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches", plus:
- `perf_gate.py` re-recorded for `dev` on `main` after the merge (costs are meant to move).
- Every replay and capture recorded before the merge stops matching: a new game version is cut, as usual.
- Merge into `main` on the developer's word.

## Open decisions for the developer

None.
