# PLAN-carve-normals: a body reaches the wall beside a span cut (pinch and normals)

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-11.md ("tutorial: north wall of SW building strange skiing behavior -> ego hangs on it, revisit physics on the cut regions"). Developer in the first planning session: it is the inner face, inside the hall; the lock rules stay as they are. Developer in the replanning session: "we need to understand the bug such that it does not happen anywhere else".
Concept sources: guidance/unbound - movement.csv rows ",on ground: only ski,"omnidirectional friciton minimization, not as effiecient as directional"" and ",on wall: forward + ski,"wallrun/-slide (accelerate up to normal run speed, slide above)"". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer.

This replaces the first version of this plan. Its coder implemented the normal rule as specified (commits `6544e98` and `3ffe69e` on branch `worktree-agent-ac475aee91663c00e`, base `12aa3ca`), but the hall stop remained, because the stop has a second cause in physics that the first plan did not see. Both commits are part of this plan. The orchestrator either continues that branch or cherry-picks both commits onto a fresh one; either way the coder starts with step 3 below.

## Goal

A suit on the tutorial's SW hall floor skis and walks right up to the hall's inner north and east walls. On the belt outside, the ground carries it as the gentle slope it is up to the building's face.

There are two causes, both measured:
- **Physics (the stop).** `pinchDepth` treats terrain that a void region removed as if it still closed a void. A body bearing on the layer is clipped at the last sample row whose raw height is the real floor, 0.7 m before the wall.
- **Bake (the tilt).** The bake differences normals through the removed slope, so the last floor cells report up to 78° of tilt. A fast diagonal approach locks onto that phantom face.

The pinch fix closes the whole bug class. No other sim code reads raw layer heights to decide a block (see "Where else").

## Scope

- In:
  - the span-cut normal rule in the bake, as committed in `6544e98` and `3ffe69e`. This includes the coder's extension to samples a bounded pair does not use: decided to keep, because criterion 3 needs it and the probes show no test failing with it;
  - a new zero case in `pinchDepth`: the floor layer's raw height lies in no solid interval at that column.
- Out, decided:
  - The ski lock's rules. A fast approach that reaches the real wall slides along it unlocked, as at any wall (flat-map control C8 in `generated/probe/playtest-1111-1/`: 8 m/s parallel, not locked); a slow approach locks (control C7). The lectern hang and the lock at rest stay as they are.
  - The booths' positions; the renderer (the mesh picks up the new normals; ISSUE 26-11-10-19 is judged by the art critic).
  - `tutorial/director.cpp:180` (places a presentation point on the top layer's raw height; not a block decision).

## Current state

Read at `5e8ec19` (plus the two commits named above).

- `src/unbound/physics/volume_contact.cpp` `pinchDepth` (line 106):
  - `depth = body_height - (h[k+1] - h[k])` from the raw `layerSurfaceAt` heights of layers k and k+1;
  - zero when `pairOpenOver` (case 3 of the contract, `volume_contact.hpp` lines 55-82) or `bodyOverSlab` (case 4) holds;
  - otherwise the positive depth.

  `pairOpenOver` needs a solid interval holding the raw floor height `h[k]` (within `k_ground_epsilon_mm`, 2 mm) with a finite top within reach. Where a void region removed the floor surface, `h[k]` lies in open air, no interval holds it, so case 3 fails and the full body height comes back.
- Callers: `physics/body_contacts.cpp` line 225 and `physics/projectile.cpp` line 458. Both apply it only while the body's (or round's) bearing face is a layer face, and clip the lateral motion with `clipPinch` when the depth grows from at most 0 to positive.
- `src/unbound/physics/volume_contact_test.cc`: seven `VolumeContactPinch` tests; `ASlabCarvedByAVoidRegionDoesNotPinchInsideItsFootprint` covers a carved ceiling, not a carved floor.
- The tutorial SW hall:
  - the roof box's `carve_terrain` bakes a void `k_z_span` region over x −270..−4 m, y −240..−18 m, from 1000 mm to the sky;
  - inner north face at y = −19.0 m;
  - sample row y = −20 m at 1000 mm, row −18 m at about 20 600 mm. The three layers coincide there.
- The bake side: `world/map_compile_lib.cpp` (one normals pass after the commits), `map_compile_lib.hpp` "Normals" section with the "Span cuts" paragraph and `k_span_cut_slack_mm = 2.0` (commit `6544e98`).

### Probes

`generated/probe/carve-pinch-1/`, BASE `5e8ec19`. Sanity passed: pinch 0 in the hall's middle (y = −30 m), where suits ski freely; the criterion-4 walk stops at −20 000 mm, as the first plan recorded.

- Pinch at x = −100 m, light suit (height 1800 mm), body bottom at 1000 mm:

  | y (mm) | raw floor | pinch | raw floor in a solid interval |
  |---|---|---|---|
  | −20 500..−20 000 | 1000.0 | 0 | yes |
  | −19 950 | 1490.6 | 1800 | no |
  | −19 500 | 5905.7 | 1800 | no |
  | −19 200 | 8849.2 | 1800 | no |

  Raw ceiling = raw floor on every row; the only interval is (−∞, 1000]. The east edge at y = −154 m shows the same from x = −5.9 m on, the cause of the tutorial east-wall regression.
- With the new zero case: pinch 0 on all those rows. The criterion-4 walk reaches feet y −19 300. `kernel_identity_test` passes unchanged, and all 142 physics, tutorial and world tests pass. The only non-zero pinch left in the run is at x = −4.0 m, y = −154 m, where the floor lies in rock: correct.

`generated/probe/carve-pinch-2/`, BASE `5e8ec19`, the two normals commits plus the pinch fix. Sanity passed: bare `HEAD` criterion-5 run at 4000 ms = `-93607 -20441 ... skiing 1 locked 1`, matching round 1.

| Run | light | medium | heavy |
|---|---|---|---|
| Criterion 4: feet y at 4000 ms | −19 300 | −19 500 | −19 700 |
| Criterion 5: feet y at 4000 / 6000 ms | −19 302 / −19 300 | −19 501 / −19 502 | −19 702 / −19 702 |
| Criterion 5: vx at 4000 ms | 8006 | 7997 | 7998 |
| Criterion 5: ski_locked, any sample 0..6000 ms | 0 | 0 | 0 |

Each suit's feet stop at the wall face (−19 000) minus its radius (300, 500, 700 mm). `tutorial_map_test` passes, including `EverySuitWalksIntoTheEastWall...`. `kernel_identity_test` passes; 146 of 146 tests pass.

### Where else (the bug class)

The bug: a block decision reads a layer's raw height without the regions that remove it.

- `grep -rn 'layerSurfaceAt\|heights_m\[' src/unbound --include=*.cpp` outside `render/`, the bake and `volume_sample` itself finds:
  - `physics/volume_contact.cpp` (this fix, the only physics read);
  - `world/jet_clearance.cpp:135`, a conservative broad-phase envelope. Void regions only remove solid, so the raw range is a superset; the real test is `pointInSolidColumn`. Correct.
  - `tutorial/director.cpp:180` and `shell/follow_camera_pose.cpp:47`: presentation, not blocking.
- Every place the fixed bug could strike: a body or round bearing on layer k of a multi-layer map, moving into a column where a void `k_z_span` or `k_layer_offset` region removes layer k's surface above the region's floor.
  - Today: the tutorial SW hall (north and east walls) and any carve on the tutorial.
  - Planned: Rabbit Hole v2's four skate pits (`PLAN-rabbit-hole-v2`). Their pad's raw height (the lip) lies 3.3 m above the pit floor, in the pit's void, so without this fix a suit skiing from the ground into a bowl would be held at the pit's rim.
  - Single-layer maps never pinch, so `carve_slope` was never affected.

## Design

Two files of logic beyond the two kept commits:
- `src/unbound/physics/volume_contact.cpp`, the new case;
- `src/unbound/physics/volume_contact.hpp`, Doxygen only.

No new dependency edge, no format change, no serialized field.

The pinch rule: in `pinchDepth`, after the case-3 and case-4 tests, return 0 when layer `floor_layer`'s raw height at the column lies in no solid interval of `solidIntervals(map, x, y)` (bounds widened by `k_ground_epsilon_mm`). It is a private helper in the anonymous namespace beside `pairOpenOver`, worded as in `generated/probe/carve-pinch-1/probe.patch`:

```cpp
// Whether layer `floor_layer`'s raw height at this column lies in no solid interval: a void region
// removed the floor surface there, so the pair bounds nothing the body could be wedged in.
bool floorInOpenAir(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm, double floor_mm);
```

Why this is safe for a real wedge: where two layers converge and cross, the raw floor beyond the crossing lies inside the merged rock, never in open air. So a converging cavern still encloses (`AConvergingPairStaysPositiveWhateverTheBodysBottom` stays green; probe 1 ran it). Where the floor surface is in open air, a region removed it, and that region's own boundary is the lateral face the sweep already handles (`body_contacts.cpp` comment: "A void bounded by a REGION needs none of this").

### Public API sketch

`pinchDepth` keeps its signature. Its Doxygen (`volume_contact.hpp`) gains a fifth zero case after (4):

```cpp
///   (5) the raw depth is positive and layer `floor_layer`'s own height at this column lies in no
///   interval of `solidIntervals` (each widened by `k_ground_epsilon_mm` at both ends): a void
///   region removed the floor surface there, so the pair encloses nothing the body could be in.
///   A floor surface buried in rock (two layers that converged and crossed) is inside an
///   interval and keeps the positive depth.
```

The summary sentence "Otherwise the positive raw depth" stays last.

`bakeMap`'s "Normals" section is as committed in `6544e98` (the "Span cuts" paragraph and `k_span_cut_slack_mm`). The coder checks that its sentence about samples a bounded pair does not use matches `3ffe69e`'s behaviour (the rule applies to them too) and fixes the Doxygen if it still says they keep their first-paragraph normal.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `physics/volume_contact.hpp` | `//src/unbound/physics:types` | 268 |
| `world/map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 134 (already in the kept commits) |

The `volume_contact.hpp` edit is Doxygen only and is a step of its own. The logic is in `volume_contact.cpp` (`:sim`, 260 rdeps, a `.cpp`, so only the link step of its dependents). Size: 2 files plus the kept commits, about 40 coder turns.

### Derived data

- `tutorial.fpsmap` and `carve_slope.fpsmap` bake different normals (kept commits). Every map without a void `k_z_span` region and without a bounded pair bakes byte-identically.
- Kernel identity hashes: unchanged (probes 1 and 2 ran `kernel_identity_test` without re-pinning). No snapshot or replay version change. Recorded tutorial replays near the hall walls replay differently: the motion changes, as intended.
- Scene shots changing in tone: `map_f_tutorial_sw_walls.sh` and those named in ISSUE 26-11-10-19.

## Acceptance criteria

1. `volume_contact.hpp` carries case (5) as sketched; `volume_contact.cpp` implements it with one private helper; `map_compile_lib.hpp`/`.cpp` are as in the kept commits, with the Doxygen matching the bounded-pair behaviour.
2. On the baked tutorial map, `bearingFace` for a footprint of each suit's radius at z = 1000 mm, at x = −100 m and every 100 mm of y from −23.0 m to the inner face minus the radius, reports height 1000 mm within 1 mm and normal z ≥ 0.999.
3. On the baked tutorial map the top layer's normal on the belt at x = −100 m, from 0.1 m to 2 m north of the wall's outer face, has z ≥ 0.9.
4. For each suit, `scene_trace --out unwritten --map "$PWD/bazel-bin/maps/tutorial.fpsmap" --suit <s> --spawn-xy -100000,-30000,1000 --do "look:90,0@0,move:f:5000@0,ski:5000@300,attach:5000@300" --until 5000 --trace -`: the feet's y at 4000 ms is within 10 mm of −19 000 minus the suit's radius.
5. For each suit, the same with `--spawn-xy -120000,-26000,1000 --do "look:30,0@0,move:f:6000@0,ski:6000@300,attach:6000@300" --until 6000`:
   - at 4000 ms the feet's y is within 10 mm of −19 000 minus the radius, and vx ≥ 7000 mm/s;
   - no sample with `ski_locked` 1 has the feet's y more than 100 mm south of −19 000 minus the radius (no lock onto a phantom face).
6. `//src/unbound/tutorial:tutorial_map_test` passes, including `EverySuitWalksIntoTheEastWallOnTheFloorWhereverTheGroundOutsideLies`.
7. Every map without a void `k_z_span` region and without `carve_terrain` bakes to a byte-identical `.fpsmap` before and after; the commit message names the compared maps. `kernel_identity_test` passes without re-pinning; `tools/run_tests.sh` passes.

## Test contract

`pinchDepth` (public, `volume_contact.hpp`), on hand-built 2- or 3-layer maps:

- **New class, floor in open air.** Layers 0 and 1 coincide, raw height rising across a cell, and a void `k_z_span` region whose floor is the low height removes the rise:
  - pinch is 0 at every column inside the region where the raw floor is above the region's floor + 2 mm;
  - it equals today's result at a column outside the region.
- **Boundary.** Raw floor at an interval's top + 2 mm (inside the widened bound) gives today's result; + 3 mm (outside) gives 0.
- **Unchanged classes.** A converging pair, positive past the crossing (the raw floor is in rock); a merged pair under a top layer; a carved slab; no upper layer. The existing tests stay green unchanged.
- **Projectile.** A round rolling on layer 0 into a carved column like the class above is not clipped (through `projectile.cpp`'s public step function).
- **Smoke.** The baked tutorial map: criteria 2 and 3. A scripted walk into the hall's inner north wall through `course_dims::runScripted` ends with the capsule's feet within 10 mm of the face minus the radius, for each suit.
- The bake's normal rule: the first plan's contract for the span-cut rule stands (the tester checks it against the kept commits), plus one case: a sample a bounded pair does not use, beside a span cut, drops the cut neighbour as well.

Do not test: probe numbers beyond the stated relations; `k_span_cut_slack_mm`'s value; private helper names; pixel tones.

## Playtest steps

`P-MAP-53` Tutorial, SW hall, each suit.
- **(a) Floor to wall.** Ski and walk on the hall floor straight at the inner north wall, and at the east wall. Correct: you reach the wall. Wrong: you stop about a metre short, shake, or attach to thin air.
- **(b) Diagonal approach.** Ski at speed diagonally into the north wall. Correct: you reach it and slide along it. Wrong: you lock a metre before it. Coming in slowly with attach held, you lock onto the wall as on any wall.
- **(c) Belt.** Outside, ski the belt south against the building's north face. Correct: the ground carries you to the wall. Wrong: the last metre pulls or tilts you.
- **(d) Tone.** Look along the hall floor at the walls. Correct: one tone up to the wall (ISSUE 26-11-10-19). Wrong: a darker band.
- **(e) Grenade.** Roll a grenade along the hall floor into the north wall. Correct: it rolls to the wall. Wrong: it stops a metre short.

Known and kept: a wall ride stops at each booth lectern.

## Sequencing

1. (Done, kept) `6544e98`: header constant and the "Span cuts" Doxygen.
2. (Done, kept) `3ffe69e`: the single normals pass.
3. `volume_contact.hpp`: case (5) Doxygen. Commit alone (268 dependents).
4. `volume_contact.cpp`: the helper and the call.
5. Fix `bakeMap`'s Doxygen sentence on unused bounded-pair samples if it disagrees with `3ffe69e`.

`PLAN-rabbit-hole-v2` must merge after this plan, because its skate pits need step 4. It runs in parallel with the terrain-paint plans (disjoint files).

## Out of scope / follow-ups

- ISSUE 26-11-10-19 closes on the art critic's verdict on the hall and belt shots (the orchestrator closes it).
- A general audit rule (any block decision must read region-aware solids) is now true by the grep in "Where else"; a structural check that enforces it would be a debt item for the developer, not this plan.

## Open questions

None.

## Ready checklist (planner)

- [x] The changed contract (`pinchDepth` case 5) is written out with its boundary; the bake contract is the kept commit's.
- [x] Numbers from probes carve-pinch-1/2 (BASE `5e8ec19`, sanity passed in both); criteria recomputed per suit from the face (−19 000) and each radius (300/500/700).
- [x] "Current state" cited from code read at `5e8ec19`.
- [x] The premise (pinch at row −20) and the fix carry probe results; derived data listed.
- [x] P-MAP-53 is free (PLAN-rabbit-hole-v2 moved to P-MAP-54); issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the 268-dependent header edit is Doxygen only and a step alone.
- [x] Simulation invariants: `stepWorld` stays pure and deterministic; the kernel hash is unchanged (measured).
- [x] Acceptance criteria and test contract cover both "In" lines.
- [x] Open questions empty.
