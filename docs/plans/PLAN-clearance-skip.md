# PLAN-clearance-skip: The solid march skips samples that provably hit nothing, with bit-identical results

Status: ready
Pair: normal
Backlog source: none (planner + developer, from the parked PLAN-laser-mark: the bench showed sim p99 2.9 -> 29.4 ms per tick on `skatepark_laser` once each shown wrist laser was cast in `stepWorld`, against the 0.5 ms bound). Decided with the developer: no cadence, no analytic segment tests; make the march itself cheap, keep its results exactly, and fix the bench so its lasers land.
Concept sources: guidance/unbound - core features.csv rows ",performance optimization,toasters welcome" and ",private server hosting,competition needs maximal performance". No guidance/deviation-*.md touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`clearanceAlong` (the solid march behind every laser, vision, grapple, jet and debris ray) stops testing samples that provably lie outside every solid. In terrain grid squares where the corner heights show that the sample is in air, it skips the column test. It tests each structure only on the stretch of the ray that meets the structure's bounds. Every result stays bit-identical to today's, so the kernel hash does not move, while the cost of a long ray falls from ~0.66 µs per 25 cm sample to a few ns for most samples. The bench's `aim_at` faces its target from the eye, so bench lasers land on their targets and the follow-up PLAN-laser-mark is measured on the case that matters (a laser resting on an enemy).

## Scope

- In:
  - `clearanceAlong` (`src/unbound/world/jet_clearance.cpp`) skips the column test at samples in a clear square, and skips each structure test outside that structure's span (definitions in Design). Same `ClearanceHit` for every input.
  - `clearanceAlong`'s Doxygen states the skip and corrects the solidity rule to the one the code uses (`pointInSolidColumn`).
  - `sceneInputsForTick` (`tools/scene_viewer/scene_runner.cpp/.hpp`) faces an `aim_at` target from `eyePoint(agent)` instead of the feet.
  - Bench numbers before and after the skip, in the step-2 commit message.
- Out (non-goals and follow-ups):
  - Analytic segment-vs-solid tests (exact surface distance, thin walls): ISSUE 26-09-28-20 stays open.
  - Any precomputed index stored on `GameMap` (it would need building at every `loadMap` site and could go stale); the skip reads the heightfield directly.
  - Caching `structureBounds` per map, or a structure grid: only if the bench shows the per-call bounds pass matters (follow-up, with numbers).
  - Changing `castLaserRay`, the laser mark, knowledge or the overlays: they get faster through `clearanceAlong` and nothing else changes.
  - The short-march path (fewer than `k_broad_phase_min_samples` = 3 samples) stays as it is.

## Current state

- `src/unbound/world/jet_clearance.hpp/.cpp` `clearanceAlong(map, start_mm, direction, range_mm, step_mm, probe_mm)`: samples `p_0` at `probe_mm`, then `p_k` at `k * step_mm`, k = 1..floor(range/step). Marches with 3 or more samples first collect candidate structures with `segmentMayMeet` (slab clip against `structureBounds`, `world/structure_bounds.hpp`), then test every sample with `isSolidSampleAmong`: `pointInSolidColumn` plus `structureContainsPoint` for every candidate. Helpers `clipSlab`, `segmentMayMeet` sit in the anonymous namespace.
- `src/unbound/world/volume_sample.hpp/.cpp` `pointInSolidColumn(map, x, y, z)`: if the column's nearest lattice vertex (`columnCellIndex`: `nearestColumnIndex` = round to the nearest vertex, clamped) has no region-index entry (`region_index_offsets.size() > cell + 1 && offsets[cell] < offsets[cell + 1]` is false), the answer is `pointInLayerParity`. Otherwise the full region interval build runs. `pointInLayerParity`: every layer's height comes from `layerSquareAt` (lattice vertex `i` at `x = i * cell_mm - width_m * 1000 / 2`; `gridAxis` floors to the square and clamps) blended by `terrainSquareWeights` (one of the square's two triangles, convex weights). An invalid (empty-grid) layer reads height 0. Ground non-finite -> not solid. `z <= ground` -> solid. For odd `i`, the pair `[h_i, h_{i+1}]` is solid when both are finite and `h_i < h_{i+1}`. A trailing odd layer is solid at `z >= h_i` when finite.
- Callers of `clearanceAlong`: `physics/laser_ray.cpp` (`castLaserRay`: wrist and marker lasers, 1 km at 250 mm), `visibility/knowledge.cpp` (`visionRayClear`, 500 mm), `physics/physics_world.cpp` (jet ground effect), `physics/grapple.cpp`, `physics/deployable_step.cpp`, `render/entity_effects.cpp`, `render/debris.cpp`, `render/contact_shadow.cpp`.
- Cost (bench, STATUS "Bench"): ~0.66 µs per sample; `pointInPlanShape`/`structureContainsPoint` ~45 % of instructions in `skatepark_laser` (ISSUE 26-07-31-02 (b)); `overlays.parts` ~21 ms of laser casts (ISSUE 26-10-28-04 (b)); `knowledge.step` ~19 ms with lasers. Skatepark: 4 m cells (`maps/skatepark_source/gen_skatepark.py` `CELL_M`), two floors, many structures.
- `tools/scene_viewer/scene_runner.cpp` `sceneInputsForTick` (~line 337): `aim_at` sets `view_yaw`/`view_pitch` from `agent.live.body.position` (the feet) to `agentCapsuleCentre(target)`; the laser starts at the eye, so on level ground every bench laser passes over its target's head and the bench only measures misses. Test: `tools/scene_viewer/scene_runner_test.cc` `AimAtResolvesToTheTargetsCapsuleCentreAndFacesIt`.
- Existing tests to keep green unedited: `src/unbound/world/jet_clearance_test.cc` (including `RaysGrazingAYawedArcAndABendMatchThePointMarch`, `ConcurrentCallsOnOneMapGiveTheSingleThreadResults`), `physics/kernel_identity_test.cc`.

## Design

All changes in `src/unbound/world/jet_clearance.cpp` (anonymous namespace) and `tools/scene_viewer/scene_runner.cpp`. No new file, no new dependency edge, no format or version change.

### The skip (marches of 3 or more samples)

A sample `p` at distance `t` along the ray (`t = probe_mm` for `p_0`, `k * step_mm` otherwise, computed exactly as today: `start_mm + direction * t`) is solid iff `pointInSolidColumn(p)` or some structure contains it. Each of those tests is skipped only where it cannot hold:

1. Structure spans. For every structure, clip `t in [0, t_max]` (`t_max` as today) against `structureBounds(s)` grown by `k_span_slack_mm = 1.0` on every face (min - 1, max + 1; engineering choice: one more mm than the bounds' own slack, so float rounding in the clip or in the sample point never drops a containing sample, whatever the direction's components), with today's `clipSlab` per axis. A structure whose clip is empty is not a candidate, as today. Otherwise it is a candidate with its span `[t_enter, t_exit]`. A sample tests `structureContainsPoint` only for candidates whose span contains its `t`. Keep the candidates in a `thread_local` vector as today; sort them by `t_enter` and walk them with a moving start index, or test every candidate's span per sample. Either is fine; do not allocate per call.
2. Clear squares. The column test is skipped when the sample lies in a clear square, all of the following:
   - The map has layers; `cell_mm = cell_size_m * 1000 > 0`; layer 0's grid is at least 2 x 2; every other layer has layer 0's `grid_width`/`grid_height` or an empty grid.
   - The sample's lattice coordinates, computed as `layerSquareAt` does (`gx = (x + width_m * 1000 / 2) / cell_mm`, same for y with `depth_m`), satisfy `0 <= gx < grid_width - 1` and `0 <= gy < grid_height - 1`. The square is `(i, j) = (floor(gx), floor(gy))`. Outside the lattice, the column is always tested.
   - None of the square's four corner vertices `(i..i+1, j..j+1)` has a region-index entry (the same predicate `pointInSolidColumn` uses). The nearest vertex of any point in the closed square is one of these four, so the column then reads `pointInLayerParity`.
   - The sample's z lies outside the square's solid envelope `E`. Per layer `l`, `[lo_l, hi_l]` = min/max in mm of its finite corner heights (empty-grid layer: `[0, 0]`; no finite corner: the layer is absent). `E` is the union of: `(-inf, hi_0 + 1]` when layer 0 is present; `[lo_l - 1, hi_{l+1} + 1]` for each odd `l` with `l + 1 < layer count` when both are present; `[lo_l - 1, +inf)` for a trailing odd `l = layer count - 1` when present. The 1 mm is `k_envelope_slack_mm` (engineering choice, far above the blend's rounding). This is sound because a triangle blend with convex weights lies between its corners' min and max, and a blend that touches a NaN corner is NaN, which removes that term from `pointInLayerParity` (only ever less solid).
   - Compute the square's `E` once when the march enters the square (cache the last square's indices and envelope in locals); consecutive samples in the same square reuse it.
3. The march order, the `p_0` probe rule, the first-solid return and the `hit == false` result stay exactly as today; only tests that cannot hold are dropped. Results therefore equal today's for every input.

Expected effect (estimate, not a gate): a ray in open air costs a few ns per sample; a ground-level ray pays the column test only where terrain within its square reaches its height, and structure tests only inside those structures' bounds.

### Bench aim

`sceneInputsForTick`: with a live `aim_at` target, `(dx, dy, dz)` = `agentCapsuleCentre(target)` minus `eyePoint(agent)` (`unbound/kinematics/weapon_pose.hpp`, the acting agent as it is in `world`, i.e. its committed look), in mm as doubles. `view_yaw = yawToQuantum(atan2(dy, dx))`, `view_pitch = pitchToQuantum(atan2(dz, hypot(dx, dy)))`, `aim_target` unchanged (the capsule centre). Every bench and scene that uses `aim_at` now has its laser on the target. The eye moves a few cm with the new look, which is far inside the capsule radius.

### Public API sketch

`src/unbound/world/jet_clearance.hpp` (signature unchanged, Doxygen replaced):

```cpp
/// \brief Distance from `start_mm` along unit `direction` to the first solid map sample.
/// \pre `direction` is a unit vector; `range_mm > 0`; `step_mm > 0`; `probe_mm >= 0`.
/// \detail Samples p_0 = start + direction*probe_mm, then p_k = start + direction*k*step_mm for
///   k = 1..floor(range_mm/step_mm). A sample is solid iff pointInSolidColumn(map, its x, y, z)
///   holds or structureContainsPoint holds for any map structure. Returns the first solid
///   sample's k*step (0 for p_0); `hit == false` when none is solid. A sample outside the map's
///   horizontal bounds is NOT air: the column reads the nearest edge column's solidity, so a cast
///   marching past the map edge keeps reading the edge column, not empty space. Pure -- a
///   function of (map, start, direction, range_mm, step_mm, probe_mm) only.
///   The result is exactly that of testing every sample against its column and every structure;
///   the march only leaves out tests that cannot hold. A structure is tested only at samples on
///   the stretch of the march that meets its `structureBounds` grown by 1 mm per face. A
///   sample's column is not tested when the sample lies in a clear terrain square: inside the
///   lattice of layer 0's grid, on a map whose layers all share that grid (or have none), with
///   no region-index entry at the square's four corner vertices, and with the sample's z outside
///   the solid envelope its layers' corner heights bound. Safe to call from several threads at
///   once.
[[nodiscard]] ClearanceHit clearanceAlong(GameMap const& map, Vec3<double> const& start_mm,
                                          Vec3<double> const& direction, double range_mm,
                                          double step_mm, double probe_mm);
```

`tools/scene_viewer/scene_runner.hpp` `sceneInputsForTick` `\detail`: replace "(from the acting agent's own position)" with "(from `eyePoint(agent)`, the acting agent as it is in `world`)" and "the target point minus the acting agent's own `position`" with "the target point minus `eyePoint(agent)`"; nothing else changes.

## Acceptance criteria

1. For every input class of the test contract, `clearanceAlong` returns the same `hit` and a bit-equal `distance_mm` as the reference march (every sample tested in order with `pointInSolidColumn` and `structureContainsPoint` over all structures).
2. The kernel identity test passes with its hash unedited; every existing test passes unedited, except the scene-runner facing test, which changes with the facing rule.
3. With `aim_at`, the acting agent's view angles are the quantized angles from `eyePoint(agent)` to the target's capsule centre, and a laser ray from the agent's eye along those angles (`castLaserRay`, the agent excluded) ends on the target at 6 m and at 150 m on level ground, for each suit (light, medium, heavy) as the acting agent and as the target.
4. The step-2 commit message carries `python3 tools/bench/compare.py` output for `skatepark_laser`, `skatepark_knowledge` and `skatepark_firefight` (`bazel build -c opt //tools/bench`): base = the step-1 commit, new = step 2. No row is flagged REGRESSED, and `knowledge.step` and `overlays.parts` on `skatepark_laser` are lower. If either is not lower, or a row regresses, it goes back to the developer before merge.
5. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `clearanceAlong` against a reference march written in the test from the `\detail`: for p_0 then k = 1..floor(range/step), solid iff `pointInSolidColumn(map, x, y, z)` or any `structureContainsPoint(structure, p)`; first solid wins. (Extend the existing `referenceStructureMarch` with the column test.) Compare `hit` and `distance_mm` exactly. Classes, each over a fan of directions (all octants, several pitches including 0, ±90°, and directions with one or two zero components):
  - (a) flat ground: rays parallel to the ground at ground + {-2, -1, -0.5, 0, 0.5, 1, 2} mm and at eye height; rays down onto it; rays up from it.
  - (b) multi-layer columns: `flatSlabWithShaft`, `twoStackedGaps`, `thickSlabWithShaft`; rays between floors, through slabs and up shafts.
  - (c) holes and legacy NaN heights: `twoStackedGapsWithLegacyHole`; rays across the hole's edge.
  - (d) regions: `hillyGroundWithRoundShaft`, `verticalSideCavern`, `halfHeightDivider`, the existing solid-region and carved-region fixtures; rays crossing region footprints and the squares next to them.
  - (e) structures of every kind (box, tapered box, wedge, arc, frustum, sphere, bend corner and bowl), alone and among far boxes (the existing grazing fan stays).
  - (f) the lattice: rays along lattice lines (x or y constant at a vertex coordinate), through lattice vertices diagonally, starting outside the map, and marching past the map edge.
  - (g) a map whose second layer's grid differs from layer 0's (no column skip): still equal.
  - (h) real maps (`//maps:skatepark_fpsmap`, `//maps:cave_fpsmap`, `//maps:testbed_fpsmap` as test data): 500 rays per map from a fixed-seed generator (`std::mt19937`, fixed seed), starts inside the play bounds at heights between the ground and 30 m above it, uniform directions, range up to 300 m, step 250 mm and 500 mm, probe 0 and equal to the step.
- Thread safety: the existing concurrent test stays.
- `sceneInputsForTick` with `aim_at`: view angles equal `yawToQuantum(atan2(dy, dx))` / `pitchToQuantum(atan2(dz, hypot(dx, dy)))` of the target's capsule centre minus `eyePoint(acting agent)`; `aim_target` is the capsule centre. On a level flat map wide enough for 150 m (build one in the test: one layer, 4 m cells, 81 x 81 vertices), with the target at 6 m and at 150 m and every (acting suit, target suit) pair, `castLaserRay(agents, map, acting agent id, eyePoint(agent with the new angles), aimDirFromYawPitch(new angles), k_marker_laser_range_mm, k_marker_laser_solid_step_mm).agent_id` is the target. Add `//src/unbound/physics:sim` to the test's deps if it is absent.
- Smoke: `tools/run_tests.sh` (`//:smoke`) and the kernel identity test with its hash unchanged.
- Do not test: timings, how many samples were skipped, the slack constants, the minimum-sample threshold, which code path ran.

## Playtest steps

None: the results are bit-identical (pinned by the reference tests and the kernel hash), and the bench aim change only touches the scene runner.

## Sequencing

1. Bench aim: `sceneInputsForTick` faces from the eye, its header `\detail`, and the scene-runner test update and the new 6 m / 150 m ray test. Builds and passes on its own. Run the three bench scenarios on this commit with `-c opt` and keep the output directories as the base.
2. The skip in `jet_clearance.cpp`, the header Doxygen and the reference-march tests (all classes). Run the same three scenarios, then `compare.py base new`, and paste the output into the commit message.

Each step builds on its own. Lands before PLAN-laser-mark, which measures its sim gate on the step-1 bench. Files are disjoint from every other open plan except that PLAN-laser-mark depends on this one.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (slack constants: engineering choice, stated; bench rows: STATUS; cell size: skatepark generator).
- [x] No new dependency edge violates MAP.md; no include cycle (changes stay inside `world:jet_clearance` and `tools/scene_viewer`).
- [x] Simulation invariants in GUIDELINES.md hold: `clearanceAlong` stays pure and its results are unchanged; no state, time or version change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
