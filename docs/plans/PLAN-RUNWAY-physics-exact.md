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

First-hit query, probe `probes/first-hit-query-1`, BASE `5a7271aa7`:

- 1.48 million paths on six maps: no contact later than 0.01 mm, no wrong normal.
- A whole rope leg: mean 0.1 to 7 µs, worst 99 µs; sampled 26 to 1105 µs, worst 12 ms.
- One tick of a round or agent: about as fast as sampling or faster, up to twice as slow for an agent among pipes (2.2 against 1.2 µs).

Re-profile on `5a7271aa7` with `perf`, 10 s per scenario, machine not idle, inclusive shares of `stepWorld`:

- Rope scenario of PX-4 (16 agents), 2.5 ms per step, about 0.35 ms for the same number of agents without ropes: `updateRopePivots` 93 %, in it `sweepLeg` 72 % and the terrain samples 20 %. With 16 hooks in flight at once over the channel single steps took 11 to 34 ms.
- Firefight, 0.33 ms: `stepProjectile` 63 %, in it `sweepBoundaries` 36 %; the laser's `clearanceAlong` 26 %.
- Laser, 0.12 ms: `clearanceAlong` 76 %.
- A lone skiing agent, 2 to 5 µs: ski surface queries about 40 %.

Rounds and ropes on the query, probes `probes/rounds-first-hit-1` and `probes/rope-first-hit-1`, BASE `086386a30`, machine busy:

- Ticks in which a shockwave part's path runs through solid, four maps: 2205 -> 23 of about 560,000.
- `skatepark_rope`: mean step 2.97 -> 0.86 ms. 16 hooks in flight at once: worst step 17.4 -> 2.7 ms.
- Terrain along a rope: the exact test is slower than the samples (53 against 33 µs per leg) with the same answers, so the samples stay.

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
| PX-2 | `PLAN-energy-remainder.md`: medium regeneration, shield comment | E5 | moves | normal | - | **merged** |
| PX-3 | `PLAN-aim-rounds-as-round.md`: ballistic aim flies the stored round | X1 | identical | normal | - | **merged** |
| PX-4 | `PLAN-rope-bench.md`: a rope scenario for the perf gate | R1, 26-10-25-07 | - | low | PX-1 | **merged** |
| PX-5 | `PLAN-first-hit-query.md`: the exact first-hit query, a leaf with no user yet; pipe overlaps exact at mouths and lips | X3, X4 (lips), 26-10-11-10, 26-12-13-01 | identical | high | PX-1 | **merged** |
| PX-6 | `PLAN-rounds-first-hit.md`: a round answers the first surface on its path | E1, E3, E4 (rounds), 26-09-28-14 | moves | high | PX-5 | ready |
| PX-6b | `PLAN-rounds-set-back.md`: touched solids as a unit; a round follows a curved wall across a joint | review of PX-6 | identical | high | PX-6 | ready |
| PX-7 | `PLAN-rope-first-hit.md`: rope legs and the hook's cast on the query | R1, X3 (cast), 26-10-25-05, -07 | moves | normal | PX-4, PX-5 | **merged** |
| PX-8 | Agents on the query; push-outs | E2, E4 (agents), X2, X3, 26-10-18-15, 26-12-16-06 | moves | high | PX-6b | planned |
| PX-9 | Rope behaviour, split in two: pivots and rims (R2, R3, R4, R5, R7, 26-10-25-08); the deployable target (R6, wire) | R2, R3, R4, R5, R6, R7 | moves | normal | PX-7 | planned |
| PX-10 | Lean step: region boundaries of rounds, then ski queries | W4, re-profile | identical | normal | PX-8 | planned |
| PX-11 | `PLAN-physics-exact-cleanup.md` | leftovers | - | low | all | at the branch end |

PX-6 and PX-7 share only `kernel_identity_test.cc` and can run in parallel; the second to merge pins the hash again.

What the planner of each later piece starts from:

- **PX-8.** Start from PX-6's rule for solids touched at the start: judge them 0.01 mm behind the start, slide along them (one face, then the crease of two), sweep the rest from a start lifted 1 mm off them, and give the map the last word over the push at the end. PX-6b adds the set-back at joints of curved walls and moves the rule into `physics/touched_solids`: call it, do not copy it; extend it to an upright capsule. Two plans if it passes a dozen files: first E2 (a horizontal fallback normal by agent order; the push swept against terrain and structures, the other agent takes the rest) with X2 (depth per face over the whole axis), then the agent sweep. Acceptance: two agents at the same x, y on `flatFloor` both end at or above the floor. Look at 26-12-16-04 and -05 while there. X2 also closes ISSUE 26-12-22-32: on `ubd_cave` 141 of 8000 random light-suit poses across a pipe's cut are reported clear, and exact lips and cuts (PX-5) opened some poses that the older, inexact distance caught.
- **PX-9.** ISSUE 26-12-22-35 (ropes snap on tapered towers, `frustumSide`'s one radius) belongs here; the coder's trial is in `probes/rope-tapered-tower-trial`. R5 (a rope jumps over thin bars between two ticks) is not solved by the query: it needs a test of the area the leg swept. Low priority. R2: `updateRopePivots` takes the capsule centre as the owner end, so the band's two owner ends become one and a view turn no longer moves a pivot; the hook still leaves the muzzle when cast. The drawn rope adds a last leg from the point nearest the owner to the muzzle, in every view that draws it. R7's storage is worked out in the report: `k_edge` on the arc, one feature per sweep end, `admits` unchanged. R6 adds a `k_deployable` target: snapshot version, kernel hash and replays together.
- **PX-10.** Allocations (W5) do not show in the profile and are dropped. In a firefight the largest single cost is a round's sweep against region boundaries (`sweepBoundaries`, 36 % of the step). Its candidate regions are already filtered by cell, but `shapeBoundary` measures every edge of a candidate polygon (up to 710 on `ubd_skatepark`) at three points of the path: give the edges boxes, so far ones are skipped with the same result. Then W4: re-read it against the code after PX-8. The closed form for the ledge top moves the hash and is left out unless the developer wants it.

Follow-up, not planned (the orchestrator files an issue for each group that has none, when the branch merges):

- X4: vertical terrain contact, no swept terrain test for agents, regions sampled at three points, the tick's rest dropped after a contact, contacts in index order, fixed-step line marches (`clearanceAlong` is 76 % of the laser scenario's step, about 0.1 ms).
- W5, W6 and W7: the re-profile shows no gain worth a piece of its own.
- Section 7: in-tree sin, cos, atan2 and exp, only if routes are trained on one CPU type and replayed on another.
- For the route rework (ISSUE 26-12-16-03): W3, whose resume rules are in the report's section 5, and the follower asking for the surface height once per leg. The unmerged branch `route-pass-clusters` changes the same files.

## Branch state (orchestrator)

- Forked from `main` at `4d03cd921`; `main` last merged in at e7b2db4e3 (spectating, version 2652B, snapshot 88, the licence notices, the repaired cloud gate).
- Branch head after the last merge: 2363342f6 (PX-2). Main hash `0x6c1e7486e128f5a6`, ski-lock hash `0x6abd0aaed07055e8` (the medium's regeneration; `main` keeps the older values).
- Open issue files the branch filed: low 26-12-22-31, -32, -34, -35. Closed: 26-10-11-10, 26-12-13-01, 26-12-11-63, 26-10-25-05, 26-10-25-07.

## In flight (orchestrator)

- PX-6 on `worktree-agent-a152e16e4a70d8e38` (b680e05c1, 1125 unit): both fix rounds are done, the re-review leaves one must-fix, stage 3's ground (the plan is amended for it). It needs a third round, which waits for the developer's go. After it: tester, reviewer. The main hash conflicts at the merge: pin it from the merged code, naming every cause.
- To file as low issues with links in `projectile.cpp` when PX-6 merges:
  - rail slugs that cross ground between two open end points (a hilltop, a floor or a ceiling thinner than the tick): 104 and 108 of 12,000 shots started near regions on `ubd_skatepark` and `ubd_cave` pass newly, none through a wall (X4); of the 215 newly missed ticks the older sweep stopped the slug in 201;
  - a non-convex region is left out for the whole tick after one crossing (read, not reproduced);
  - an already passed region can stop a round at another region's open boundary (read, not reproduced);
  - a flag works its way between a pipe and a box on `ubd_skatepark`, 28 ticks up to 155 mm deep: the last push goes from one into the other, and the "gap too small" test runs only after a map clamp;
  - a ball between two solids closer than its diameter is thrown to and fro every tick (`arx_novena_ta`, solids 553 and 555, near (213200, -13700, 62400), older than the branch);
  - a region wall touched at the start is left out of the sweep; a touched hollow solid is skipped whole (`ubd_tutorial`'s 2 m pipes with 300 mm walls, from about 77 m/s for a part, parts launch at 69.4).
  - on hills a solid buried a few mm under the ground can still be hit between start and end (72 and 80 of 600 parts, up to 228 of 600 grenades changed; before the piece 0 for parts, 8 to 187 for grenades);
  - the second query's offset (0.5, 0.4, 0.3) lies in the plane of some faces, for example normals (0, -0.6, 0.8) or (4, -5, 0) normalized, and then returns the stand-in normal;
  - a ball that starts a tick exactly touching a step's edge moves past the edge for one tick while its velocity points back.
- Drivers: `probes/rounds-first-hit-coder`, `probes/rounds-first-hit-3`, `probes/rounds-ground-rise-1`.

## Resume here (orchestrator)

PX-1, PX-3, PX-4, PX-5 and PX-7 are merged. `skatepark_rope` has no `dev` baseline yet, and until it has one `perf_gate.py check dev` stops with exit 2 before it judges any scenario. On a quiet machine: build `//tools/bench`, `perf_gate.py record dev --no-build --baselines <scratch>`, copy only `dev/skatepark_rope/summary.json` into `tools/bench/baselines/dev/` (a plain `record` rewrites all six).
PX-6 and PX-7 are ready and can run side by side. The `skatepark_rope` baseline from before PX-7 can still be measured at 6a4da8237; both need a quiet machine.
Next: the planner writes PX-8 after PX-6.
PX-2 is merged.
Next free issue number: 26-12-22-36.

## Leftovers for the cleanup plan (orchestrator)

- PX-3 nits: `ballisticFlight`'s `k_none` loop is a second unrounded integration beside `freeFlightStep`, and no test ties the two; rounding to stored units is written in `projectile.cpp`, `free_flight.cpp` and `ballistic_aim.cpp`; `closest_mm` and `range_mm` have no test with `k_stored`; `free_flight_test`'s step comparison passes when a round leaves the map early; `TheStoredMortarShellPassesAReachableMarkWithinCentimetres` asserts "never below the mark", which a retuned mortar can break for a rare mark although the code is right (`ballisticLaunchDirection`, "No midpoint above").
- PX-1 nits: `ABodySphereTouchingABoundingSphereAndOneMillimetreFartherMatch` (`surface_contact_test.cc`) probes the edge of the old box; `structure_grid_test`'s random layouts leave out `k_capsule`. The planned speed-up was not measured on the merged code.
- PX-4 nit: `skatepark_rope.sh` says `UNTIL_MS` may be 1000, but the ropes' step back ends at 2700 ms and lengthens a shorter run; say 2700.
- PX-5 nits: `readSection` (`first_hit.cpp`) repeats the shell radii and limits of `arcSectionOf`, only a comment and the march test tie them; `capsuleArcOverlap`'s Doxygen does not state the +z normal of an axis on the surface within the arc's length (`capsuleBendOverlap`'s does); a point in `ubd_rabbit_hole` takes 1.3 us against 0.43 sampled, unexplained; commit b22c3f3f6 does not build alone.
- PX-7 nits: `updateRopePivots`' step 4 says "clip slightly", it is up to the difference of the end radii less 15 mm, and "the leg cannot cross it" holds for spheres, capsules and straight cylinders only; no test has a far leg behind a round pivot meet a different structure, nor a solid against a flag in `grappleCast`; `SolidSet::single` has no production caller left.
- PX-2 nits: `authored_actions_test.cc:723-730` allows one tick of regeneration and computes it truncated (7, a medium tick can add 8).

## Held playtest steps (orchestrator)

PX-1 to PX-4 need none; their effects are asserted by tests.

- P-MOV-44 (provisional id) Bowls and thick pipe walls. `./play --host`, 3D first person, `speed_unit kmh`, light then heavy.
  - `ubd_skatepark`: ski the half pipe at y = 132 m along its length into the round bowl at an end, up its wall and back; then walk and ski along the rim where the bowl's edge meets the pipe.
  - `arx_novena_ta`: walk against the 4 m thick end face of the large half pipes on the axis y = 0, x from -245 m to -40 m, and slide along it.
  - Correct: the bowl carries you round without a stop; at the rim and at the end face you stop at the drawn surface and slide along it.
  - Wrong: a hard stop or a kick in the middle of a bowl; you sink into the end face and are pushed out sideways.
  - Over-corrected: you hang on an edge that is drawn smooth, or stop in the air in front of a face.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches", plus:
- `perf_gate.py` re-recorded for `dev` on `main` after the merge (costs are meant to move).
- Every replay and capture recorded before the merge stops matching: a new game version is cut, as usual.
- Merge into `main` on the developer's word.

## Open decisions for the developer

None.
