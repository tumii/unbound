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
- Snapshot format: only PX-9b may change it.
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
| PX-6 | `PLAN-rounds-first-hit.md`: a round answers the first surface on its path | E1, E3, E4 (rounds), 26-09-28-14 | moves | high | PX-5 | **merged** |
| PX-6b | `PLAN-rounds-set-back.md`: touched solids as a unit; a round follows a curved wall across a joint | review of PX-6 | identical | high | PX-6 | **merged** |
| PX-7 | `PLAN-rope-first-hit.md`: rope legs and the hook's cast on the query | R1, X3 (cast), 26-10-25-05, -07 | moves | normal | PX-4, PX-5 | **merged** |
| PX-8a | `PLAN-agents-push-apart.md`: agents pushed out of each other and out of solids | E2, X2, 26-10-18-15, 26-12-22-32 | moves | normal | PX-5 | **merged** |
| PX-8b | `PLAN-agent-path.md`: an agent stops at the first surface on its path and slides on along it | E4 (agents), X3, 26-12-16-04, -05, -06, 26-12-22-52 | moves | high | PX-6b, PX-8a | **merged** |
| PX-9a | `PLAN-rope-pivots.md`: a rope bends where the solid is and does not follow the view | R2, R3, R4, R7, 26-10-25-08, 26-11-24-13, 26-12-22-35 | moves | high | PX-7 | **merged** |
| PX-9b | `PLAN-rope-deployable.md`: a rope lets go when its deployable is gone, and follows one that falls | R6 | wire only (version byte) | normal | PX-9a | **merged** |
| PX-10 | `PLAN-lean-step.md` | W4, re-profile | identical | normal | PX-8b | **merged** |
| PX-11a | `PLAN-rope-lip-by-winding.md`: a rope goes on over the lip it left the pipe by | 26-12-22-65 (first half) | identical | normal | PX-9b | ready |
| PX-11 | `PLAN-physics-exact-cleanup.md`: comments and tests | leftovers | identical | low | PX-11a | ready |

PX-6 and PX-7 share only `kernel_identity_test.cc` and can run in parallel; the second to merge pins the hash again.

Follow-up, not planned (the orchestrator files an issue for each group that has none, when the branch merges):

- X4: vertical terrain contact, no swept terrain test for agents, regions sampled at three points, the tick's rest dropped after a contact, contacts in index order, fixed-step line marches (`clearanceAlong` is 76 % of the laser scenario's step, about 0.1 ms).
- W5, W6 and W7: the re-profile shows no gain worth a piece of its own.
- Section 7: in-tree sin, cos, atan2 and exp, only if routes are trained on one CPU type and replayed on another.
- For the route rework (ISSUE 26-12-16-03): W3, whose resume rules are in the report's section 5, and the follower asking for the surface height once per leg. The unmerged branch `route-pass-clusters` changes the same files.

## Branch state (orchestrator)

- Forked from `main` at `4d03cd921`; `main` last merged in at 13857549c (merge 87efb714a: spectator list, scoreboard group, player names).
- Branch head after the last merge: a51f13517 (PX-9b). Main hash `0xb0b95827e35d456c`, ski-lock hash `0x73a55248cd1ff7d8`, snapshot version 89 (`main` has 88).
- Open issue files the branch filed: low 26-12-22-31, -34, -35, -37 to -40, -42, -43, -50, -51, -53 to -56, -58 to -60, -62 to -66, nit -41, -57, -61. Closed: 26-10-25-08, 26-11-24-13, 26-12-22-35, 26-12-16-04 to -06, 26-10-18-15, 26-12-22-32, 26-09-28-14, 26-10-11-10, 26-12-13-01, 26-12-11-63, 26-10-25-05, 26-10-25-07.

## In flight (orchestrator)

- PX-11a (`PLAN-rope-lip-by-winding.md`, `coder`): being coded. PX-11 (`PLAN-physics-exact-cleanup.md`, low) follows once it is merged.

## Resume here (orchestrator)

PX-1 to PX-10 (with PX-6b and PX-8a) are merged. `skatepark_rope` has no `dev` baseline yet, and until it has one `perf_gate.py check dev` stops with exit 2 before it judges any scenario. On a quiet machine: build `//tools/bench`, `perf_gate.py record dev --no-build --baselines <scratch>`, copy only `dev/skatepark_rope/summary.json` into `tools/bench/baselines/dev/` (a plain `record` rewrites all six).
The `skatepark_rope` baseline from before PX-7 can still be measured at 6a4da8237; both need a quiet machine.
On a quiet machine measure PX-10's step too, 5854cf7bd against fe229215a: `skatepark_laser` was not settled on a loaded one (mean 98 % over 72 runs a side, single sets 75 to 114 %; limit 105 %); `skatepark_baseline` 41 % (limit 60) and `skatepark_firefight` 77 % (limit 80) hold.
Next: PX-11a, PX-11, then "Branch end" (its steps 1 and 2 are done as of a7b535b73; repeat step 1 when `main` has moved).
Next free issue number: 26-12-22-67 (-36 and -45 to -49 are on `main`).

## Leftovers for the cleanup plan (orchestrator)

- PX-3 nits: `ballisticFlight`'s `k_none` loop is a second unrounded integration beside `freeFlightStep`, and no test ties the two; rounding to stored units is written in `projectile.cpp`, `free_flight.cpp` and `ballistic_aim.cpp`; `closest_mm` and `range_mm` have no test with `k_stored`; `free_flight_test`'s step comparison passes when a round leaves the map early; `TheStoredMortarShellPassesAReachableMarkWithinCentimetres` asserts "never below the mark", which a retuned mortar can break for a rare mark although the code is right (`ballisticLaunchDirection`, "No midpoint above").
- PX-1 nits: `ABodySphereTouchingABoundingSphereAndOneMillimetreFartherMatch` (`surface_contact_test.cc`) probes the edge of the old box; `structure_grid_test`'s random layouts leave out `k_capsule`. The planned speed-up was not measured on the merged code.
- PX-4 nit: `skatepark_rope.sh` says `UNTIL_MS` may be 1000, but the ropes' step back ends at 2700 ms and lengthens a shorter run; say 2700.
- PX-5 nits: `readSection` (`first_hit.cpp`) repeats the shell radii and limits of `arcSectionOf`, only a comment and the march test tie them; `capsuleArcOverlap`'s Doxygen does not state the +z normal of an axis on the surface within the arc's length (`capsuleBendOverlap`'s does); a point in `ubd_rabbit_hole` takes 1.3 us against 0.43 sampled, unexplained; commit b22c3f3f6 does not build alone.
- PX-7 nits: `updateRopePivots`' step 4 says "clip slightly", it is up to the difference of the end radii less 15 mm, and "the leg cannot cross it" holds for spheres, capsules and straight cylinders only; no test has a far leg behind a round pivot meet a different structure, nor a solid against a flag in `grappleCast`; `SolidSet::single` has no production caller left.
- PX-2 nits: `authored_actions_test.cc:723-730` allows one tick of regeneration and computes it truncated (7, a medium tick can add 8).
- PX-6 nits: inline trailing comments in `round_first_hit_test.cc`, `round_joint_test.cc` and `round_on_deployable_test.cc`; the grenade smoke probes half the radius.
- PX-10 nits: `SkiSurface::distance_exact` and `skiSurfaceWithin` say that a sloped arc's distance reads longer with the range; beside its end face, or where the normal is level, it does not: "can read longer".
- PX-9a, should-fix (issue 26-12-22-65): `shellWithRims` accepts a turned-back contact within 0.1 rad of either sweep end; it must ask for the end it was turned to (one condition; the header's "still lies off the sweep" needs the same change; the issue holds the example for the test). The rim that comes and goes every tick on a rope at rest, and the shell contact of step 3 that belongs on the end line, are in the same issue.
- PX-9a nits: `updateRopePivots` has no sentence on a rope at rest (a test pins 3 mm); "seen up to 26 degrees, 5 on a lip" is an observation: the angle is about acos(r / (r + 1.7 mm)), r the radius the rope wraps the rim at, so 8 degrees on a 300 mm lip; no test separates the 0.1 rad limit or "measured from that end" from the rest; the rim followed by a box edge has no test.
- PX-9b nits: the `hook_velocity` comment in `unbound/state/agent.hpp` reads as mm per tick; it is the velocity at which `anchor` moved with the deployable over the last tick. A mine that detonates and a replaced protector are named in the header as causes of letting go but have no test.
- PX-8b nits: the `\detail` of `endContacts` (`body_contacts.cpp`) is broken mid-sentence by the formatter.
- PX-8a nits: `agent_push_test.cc:162-171` tests determinism by calling twice, which GUIDELINES forbids for state-free functions (the plan asked for it); on a widening frustum's own axis the level exit goes along -x while `collision.hpp:354` says +x; `capsuleSphereOverlap` gives no bound for the number of pushes (three for a 1200 mm axis at a 400 mm sphere).
- PX-6b nits: two comments broken mid-sentence by the formatter (`touched_solids.cpp:57-59`, `touched_solids.hpp:57-59`); `touchedSolids` does not say that a motion parallel to a face within rounding may count either way; `asLengths` stands in `projectile.cpp` and `touched_solids.cpp`, `toLength` in `first_hit.cpp` does the same.

## Held playtest steps (orchestrator)

PX-1 to PX-4 need none; their effects are asserted by tests.
Reconciled against `main`'s `PLAYTEST.md`: none of the five is there twice, and none can be left to a machine as a whole (feel, two screens, the drawn rope). When they move into `PLAYTEST.md`, two old steps go: P-WPN-20 (wrap, unwrap and snaps: tests and P-WPN-108) and P-MOV-04 (no sticking on pipes: tests, P-MOV-44 and P-MOV-46).

- P-MOV-44 (provisional id) Bowls and thick pipe walls. `./play --host`, 3D first person, `speed_unit kmh`, light then heavy.
  - `ubd_skatepark`: ski the half pipe at y = 132 m along its length into the round bowl at an end, up its wall and back; then walk and ski along the rim where the bowl's edge meets the pipe.
  - `arx_novena_ta`: walk against the 4 m thick end face of the large half pipes on the axis y = 0, x from -245 m to -40 m, and slide along it.
  - Correct: the bowl carries you round without a stop; at the rim and at the end face you stop at the drawn surface and slide along it.
  - Wrong: a hard stop or a kick in the middle of a bowl; you sink into the end face and are pushed out sideways.
  - Over-corrected: you hang on an edge that is drawn smooth, or stop in the air in front of a face.

- P-MOV-45 (provisional id) Two players on one spot. `./play --host` and a second client `./play --connect 127.0.0.1`, same team, `ubd_skatepark`, 3D.
  - Walk into each other in a corner of a building, then against a flat wall, then on a steep slope, one of you jetting down onto the other last.
  - Correct: you slide apart along the wall or slope within an instant, on both screens; from above the upper one stands on the other's head.
  - Wrong: one sinks into the floor or wall, pops up onto the other's head, or both jitter.
  - Over-corrected: you are thrown apart, or bounce before you touch.

- P-MOV-46 (provisional id) Walls, pipes and low edges at speed. `./play --host`, 3D first person, `speed_unit kmh`, light then heavy.
  - `ubd_skatepark`: ski the half pipe at y = 132 m along its length at top speed into whatever stands at its end, then slide along the long building walls at a shallow angle. `arx_novena_ta`: walk and ski along the large half pipes on the axis y = 0, inside and on top.
  - `raindance_t1`, clamped side view: on skis over the low edges of the bases, also landing on one.
  - Correct: you slide along every wall without a jerk and keep your speed; what stands on a pipe stops you; you glide up an ankle-high edge and keep your speed.
  - Wrong: a sudden stop or a sideways kick on a flat wall; you come out on the other side of something solid; a dead stop at a low edge.
  - Over-corrected: you stick to a wall you only brushed, or glide up a step higher than your ankles.

- P-WPN-108 (provisional id) Rope at walls, rims, pipes and towers. `./play --host`, 3D first person, light.
  - `ubd_skatepark`: hook a wall about 20 m away, stand with your back to another wall and turn the view all the way round.
    - Correct: rope and pull stay as they are. Wrong: the rope vanishes or the pull jerks. Over-corrected: the rope stands away from the launcher in your hand.
  - `ubd_tutorial`, half pipe with the round lip: hook its inner wall from inside, jet out over the lip and down the outside, then back.
    - Correct: the rope lies over the lip, holds you and comes off again. Wrong: it cuts through the wall or vanishes at the lip. Over-corrected: it stays bent in the air after you are back inside.
  - `/dev_test_map ubdev_rolling_hills`: swing with the rope across the closed straight pipe from outside, and back.
    - Correct: it bends smoothly round the pipe and comes off on the way back. Wrong: a sharp kink that sticks, or a rope through the pipe. Over-corrected: it hovers beside the pipe. Curved and steeply sloped pipes (`ubd_skatepark`) can snap it: known.
  - `ubd_drop`: wind the rope round a tower that narrows upward, then swing back.
    - Correct: the turns lie on the surface and pull you in faster with each lap; it unwinds on the way back. Wrong: turns sunk into the tower, or a snap on a clear line. Over-corrected: turns hovering off the tower.

- P-WPN-109 (provisional id) Rope on a box. `./play --host` and a second client `./play --connect 127.0.0.1`, map `testbed`, 3D.
  - The client places a box high on a structure; the host hooks it and hangs; the client shoots the box with a gun, not with an explosive (a blast that reaches the rope sets the arm's cooldown).
    - Correct: the host drops at once and can cast again without waiting. Wrong: the host keeps hanging in the air. Over-corrected: the rope goes while the box still stands.
  - The client places a box from high in the air; the host stands on the ground a good 10 m to the side and hooks the face turned to them while it falls.
    - Correct: the rope's end stays on the box all the way down. Wrong: the end stays behind in the air, or the rope vanishes although nothing is between host and hook. Not wrong: it snaps when the box itself comes between host and hook.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches", plus:
- `perf_gate.py` re-recorded for `dev` on `main` after the merge (costs are meant to move).
- Every replay and capture recorded before the merge stops matching: a new game version is cut, as usual.
- Merge into `main` on the developer's word.

## Open decisions for the developer

None.
