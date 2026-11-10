# PLAN-ski-dish-floor: the ski dish sits on the floor the rider is over

Status: ready
Pair: normal
Backlog source: none (developer request: plan `docs/issues/low-26-11-10-05-ski-dish-reads-layer-zero.md`, which this plan closes)
Concept sources: none (display only; no concept row describes the dish's ground read)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The ski dish takes its ground height and normal from `sampleGround`, which is layer 0. On a stacked map layer 0 is often buried under the floor the rider is on, so the dish neither tilts to that floor nor thins or lifts against it.
This plan makes the dish read the floor under each of its sample points from the column's solid runs, with the rule the ski lock already uses, and puts that rule in one function both call.

## Scope

- In: a world leaf function `floorUnder` (the top of the highest solid run that begins at or below a height).
- In: `skiLockBoardClearance` (`physics/ski_field.cpp`) calls it instead of its own loop; its results do not change by one bit.
- In: `render/ski_dish.cpp` reads `floorUnder` wherever it reads `sampleGround` today; `ski_dish.hpp`'s Doxygen says so.
- In: issue 26-11-10-05 is closed (file and code link deleted).
- Out: structures. The dish does not consult them today and still does not (`ISSUE 26-07-19-03` and `26-10-03-01` stay).
- Out: any change to the dish's shape rules, tuning constants, hold or blend behaviour.
- Out: any change of behaviour on a single-layer map without regions.

## Current state

- `render/ski_dish.cpp` calls `sampleGround` in four places: `dishUp` (line 35: the normal when the ground is within `k_ski_dish_ground_tolerance_mm` of the feet), `skiDiscOverGround` (line 187: thinning), `skiDiscRequiredLiftMm` (line 203, 17 samples) and `skiDiscGroundFit` (line 230: the tolerance gate, the rim centre, four rim points per scale step). Line 30 links `ISSUE 26-11-10-05`.
- Per skiing agent and frame, `blendedPose` runs `skiDishPose` twice and `skiDiscGroundFit` once: between 26 samples (flat ground) and 90 (every scale step tried).
- `render/ski_dish.hpp` documents each of the four with "sampleGround" and "layer-0 terrain".
- `physics/ski_field.cpp:50` `skiLockBoardClearance`: after its `map.layers.empty()` guard it walks `solidIntervals(map, edge.x, edge.y)` in order, stops at the first run whose lower bound is above `feet.z` or that has no upper bound, and keeps the last upper bound's height it passed. `ski_field.hpp` lines 86 to 106 state that rule.
- `world/volume_sample.hpp`: `solidIntervals` returns the column's runs ascending and disjoint; `IntervalBound` carries `height_mm`, the face and its outward normal (a layer bound has the layer's baked normal, a region bound exactly +z or -z).
- `world/BUILD.bazel`: `:map_data`, `:volume_sample`; leaves above them follow the pattern of `:top_surface` and `:spawn_surface`.
- `render/BUILD.bazel:1524` `ski_dish`: its comment says "render -> state, kinematics, world, common:suit". `scripts/dependency_rules.txt` has `render:ski_dish -> world`. Dependents of `render:ski_dish`: 22 targets.
- `k_ski_lock_identity_hash` (`physics/kernel_identity_test.cc`) covers a lock on a stacked map, where `skiLockBoardClearance` decides the lock line.

## Design

**`world/floor_under.hpp` / `.cpp`**, new target `:floor_under`, public, deps `:map_data`, `:volume_sample`, `//unbound/common:units` (take the final list from the files' includes). One function, sketch below. Its body is `skiLockBoardClearance`'s loop, returning the bound instead of its height.

**`physics/ski_field.cpp`**: the loop in `skiLockBoardClearance` becomes `floorUnder(map, edge.x, edge.y, feet.z)`; no floor gives `+infinity` as today; the `map.layers.empty()` guard stays. The physics target that lists `ski_field.cpp` gains `//src/unbound/world:floor_under`. `ski_field.hpp`'s Doxygen names `floorUnder` for the floor rule and keeps the rest.

**`render/ski_dish.cpp`**: one file-local helper, `floorAt(map, point, reference_z_mm)` = `floorUnder(map, point.x, point.y, reference_z_mm)`. The reference height is always the top of the lens the function is working on (the feet, or the lifted top), not the sample point's own z: every sample of one lens then asks about the same floor, and a lens bottom that pokes through a thin slab still measures against that slab. Per function:

| Function | Today | With this plan |
|---|---|---|
| `dishUp` | `sampleGround` at the feet | `floorAt(feet, feet.z)`; "near" and the normal from that bound; no floor counts as not near |
| `skiDiscOverGround` | `sampleGround` at the top | `floorAt(top, top.z)`; no floor returns `pose` unchanged |
| `skiDiscRequiredLiftMm` | `sampleGround` at 17 points | `floorAt(point, top.z)` with `top` the pose's top; a point without floor asks for no lift |
| `skiDiscGroundFit` | `sampleGround` at the top, the rim centre, the rim points | `floorAt(·, top.z)` of the unlifted top for the gate, of the lifted top for the rest; a point without floor clears; no floor at the gate returns `skiDiscOverGround(pose, map)` |

A step up beside the rider (a run that begins above the lens top) is never the floor, as for the ski lock; rising ground of the same run is.
`render:ski_dish` gains `//src/unbound/world:floor_under`; it keeps its `world` data dependency for `map_data.hpp`. The BUILD comment stays true (`world` is the module).

**Numbers.** No constant is added or changed.

**Probe** (`generated/probe/ski-dish-floor-1/`, `BASE` 303d6254877f33be977cfa557be5a9e91eef7ba6, optimised build, sanity passed, 200 000 columns per map, two runs):
- Cost of one `solidIntervals` call: skatepark 428 ns, cave 182, tutorial 172, rabbit_hole 171, testbed 158, single-layer maps 92; `sampleGround` 31 to 45 ns. The rule fixed before the run was "at most 500 ns on every map allows a column query per sample"; it holds. Worst case 90 samples x 428 ns = 39 µs per skiing agent and frame on skatepark, typically 26 x 428 ns = 11 µs.
- On the three single-layer maps without regions (katabatic_t2, drydock_ta, rolling_hills), the floor from `solidIntervals` at the ground's height and 400 mm either side equals `sampleGround` exactly: height difference 0, normalised normal difference 0, never missing. So the dish is unchanged there.

No new module edge (`render:ski_dish -> world`, `physics -> world` exist). No thread, config, key, wire or map format change.

### Public API sketch

`world/floor_under.hpp`:

```cpp
/// \brief The floor under a point: of the solid runs of the column at (x_mm, y_mm) that begin at
///   or below `z_mm`, the upper bound of the highest one that has an upper bound; nullopt when
///   there is none.
/// \detail Reads `solidIntervals(map, x_mm, y_mm)` bottom up. A run begins at or below `z_mm`
///   when it has no lower bound or its lower bound's height is <= `z_mm`. The walk ends at the
///   first run that begins above `z_mm` and at the first run without upper bound; the result is
///   the upper bound of the last run passed before that. So:
///   - on a single layer without regions it is that layer's surface at the column for every
///     `z_mm`, above, on or below the surface, with the height and normal `sampleGround` gives;
///   - above a slab it is the slab's top, in the cave under a slab the cave floor, inside a shaft
///     or pit its floor;
///   - at a height inside a solid run it is that run's top;
///   - a run that begins above `z_mm` (a ledge or a slab overhead) is never the floor;
///   - a run without upper bound that begins at or below `z_mm` (an unclosed ceiling) adds no
///     floor: the highest top below it counts, and nullopt when there is none.
///   The bound's normal is the layer's baked normal for a layer face and exactly +z for a region
///   top. A map without layers gives nullopt. Pure.
[[nodiscard]] std::optional<IntervalBound> floorUnder(GameMap const& map, MilliMeterF64 x_mm,
                                                      MilliMeterF64 y_mm, MilliMeterF64 z_mm);
```

`render/ski_dish.hpp`, changed Doxygen only (signatures unchanged). The sentences that replace the `sampleGround` ones:

- `skiDishPose`, `up`: "Otherwise, with `f = floorUnder(map, feet.x, feet.y, feet.z)` (world/floor_under.hpp): `f`'s normalized normal when `f` exists, its height is within `k_ski_dish_ground_tolerance_mm` of the feet z (absolute distance, inclusive) and the normal is non-zero. Otherwise (0, 0, 1)."
- `skiDiscOverGround`: "thinned so that it ends above the floor under its top", `g = floorUnder(map, top.x, top.y, top.z)`; "when `g` is absent, `pose` unchanged"; the rest of the rule reads `g`'s height and normal as before.
- `skiDiscRequiredLiftMm`: "clears the floor"; each sample reads `floorUnder(map, point.x, point.y, top.z)` with `top = pose.bottom_mm + pose.up * pose.height_mm`; a sample without floor contributes nothing.
- `skiDiscGroundFit`: every `sampleGround(p)` becomes "the floor at `p`": `floorUnder(map, p.x, p.y, t.z)`, `t` being `top0` for the first test and `top` (the lifted top) for `need` and the rim points; without a floor at `top0` the result is `skiDiscOverGround(pose, map)`; a rim point without floor clears.
- All four: "Structures are not consulted" stays. "layer-0 terrain" becomes "the floor".

### Blast radius

- `physics/ski_field.cpp`: a `.cpp` in the sim library (248 dependent targets relink; no header of physics changes except Doxygen in `ski_field.hpp`).
- `render/ski_dish.hpp` (22 dependents): Doxygen only.
- New world files are leaves.
- Expected size: 2 new world files, `world/BUILD.bazel`, `ski_field.cpp`, `ski_field.hpp`, `physics/BUILD.bazel`, `ski_dish.cpp`, `ski_dish.hpp`, `render/BUILD.bazel`, the issue file; 3 modules. About 70 coder turns.

### Derived data

- `k_kernel_identity_hash` and `k_ski_lock_identity_hash`: must not change. The second one runs a lock whose line `skiLockBoardClearance` sets on a stacked map; it is the check that the refactor is exact.
- Baked maps, snapshot version: untouched.
- Scene baselines: no scene script shows a skiing agent on an upper floor of a stacked map (not checked beyond the scripts' names); the art critic gets no new shot from this plan, the playtest step below is the visual check.

## Acceptance criteria

- `grep -n sampleGround src/unbound/render/ski_dish.cpp src/unbound/render/ski_dish.hpp` prints nothing.
- `skiLockBoardClearance` contains no loop over `solidIntervals`; it calls `floorUnder`.
- `bazel test //src/unbound/physics:kernel_identity_test` passes with both pinned hashes unedited.
- `src/unbound/render/ski_dish_test.cc` as it is on `main` passes without an edited assertion (single-layer behaviour is unchanged).
- For each suit (light, medium, heavy), on a stacked map with the body skiing on the upper floor, `skiDishPose`'s `up` is that floor's normal and `skiDiscGroundFit` thins and lifts against that floor, not against layer 0; in the cave under the slab both read the cave floor (tests named in the test contract).
- `docs/issues/low-26-11-10-05-ski-dish-reads-layer-zero.md` is deleted and `grep -rn '26-11-10-05' src tools tests` prints nothing.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

**`floorUnder`** (fixtures from `testing/map_fixtures.hpp`):
- Single layer, no regions (`flatFloor`, and one tilted layer built with `buildTiltedLayer`): for z above, on and below the surface the result exists and equals `sampleGround`'s height and normalised normal at the column.
- `flatSlabWithShaft` (floor 0, slab 3000 to 4000, shaft radius 3000 at the origin), at a column outside the shaft: z above the slab top gives the slab top; z inside the slab gives the slab top; z one millimetre below the slab's underside gives the floor at 0; z exactly at the underside gives the slab top (the boundary is inclusive). At a column inside the shaft: every z gives the floor at 0.
- `twoStackedGaps`: z in the upper gap gives the lower slab's top, z above everything the upper slab's top.
- A floor plus one unclosed ceiling (two layers): z below the ceiling gives the floor; z at or above the ceiling also gives the floor (the run without top adds none).
- A bounded pair (`layers[1].pair_bounded` with a solid `k_layer_gap` footprint): above the slab inside the footprint the slab top, outside the footprint layer 0.
- A solid region standing on a floor (`halfHeightDivider`): above the divider at a column inside it, the divider's top with normal exactly (0, 0, 1).
- A map without layers gives nullopt.
- Relation, replacing nothing but pinning the shared rule: for the edge point `E` and feet of `skiLockBoardClearance`'s Doxygen, the clearance equals `E.z` minus `floorUnder(map, E.x, E.y, feet.z)`'s height on `flatSlabWithShaft` above the slab, in the cave and inside the shaft.

**The dish on stacked maps**, each for all three suits:
- On `flatSlabWithShaft`, a skiing body with zero `ski_normal` and feet one ski layer above the slab top: `skiDishPose().up` is the slab's normal; `skiDiscOverGround` of a pose whose top is less than a full cushion above the slab top is thinner than the pose and its top is unchanged; the same body one ski layer above the cave floor under the slab reads the cave floor.
- On `tiltedSlabWithSolidGapWall` or a three-layer fixture with a tilted slab over a flat layer 0, feet on the tilted upper surface away from the regions: `up` is the tilted surface's normal, not (0, 0, 1) and not layer 0's.
- Feet farther than `k_ski_dish_ground_tolerance_mm` above the upper floor: `up` is (0, 0, 1) and `skiDiscGroundFit` returns the pose unchanged, whatever layer 0 holds below. Use distances clearly inside and outside the tolerance (a millimetre either side), expressed through the constant.
- `skiDiscRequiredLiftMm` on a slab whose top has a dip under the lens is positive, and 0 for the same lens over a flat slab with a dip only in layer 0 beneath it.
- A lens half over a shaft's edge: the samples over the shaft ask for no lift and do not shrink the radii.

Smoke: `resolveSkiDish` for a skiing, unlocked body of each suit on the upper floor of `flatSlabWithShaft` returns a dish whose `up` is the slab's normal and whose lowest point is above the slab top.

Not to test: the tuning constants' values, the number of samples, the cost, and anything about structures.
Precondition violations are those the existing Doxygen names; none is added.

## Playtest steps

**P-REN-72: the ski dish on upper floors.** `./play --host`, map skatepark, any suit.
- Ski across the lower floor at 20 m and over the 24 m pads. Correct: the lens lies on the floor under the feet, tilts with a ramp, and thins on a landing as it does on a single-layer map.
- Wrong: the lens stays level on a ramp, floats a full cushion thick through a landing, or flickers between two tilts while skiing at a steady height.
- Over-corrected: the lens jumps up or shrinks when skiing past a ledge or a shaft edge that the feet are not over.
- Repeat on the tutorial's hill above the tunnel and inside the tunnel; then on katabatic_t2 as the unchanged reference.

## Sequencing

Each step builds and passes on its own.

1. `world/floor_under.hpp` / `.cpp` and the `:floor_under` target.
2. `skiLockBoardClearance` calls it; `ski_field.hpp` Doxygen; the physics BUILD dep. Run `kernel_identity_test`.
3. `ski_dish.cpp` and `ski_dish.hpp`; the render BUILD dep; delete the issue file and its link.

`render/BUILD.bazel` is also edited by `PLAN-world-migrate-render`; the two plans touch different lines of the `ski_dish` stanza (that one swaps the `world` entry, this one adds `:floor_under`). Run them one after the other, in either order.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: every input is defined).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
