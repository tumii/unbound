# PLAN-world-migrate-render: render names the world target it uses

Status: ready
Pair: low
Backlog source: none (developer request: remove the architectural debt of `src/unbound/world`; one of five migration plans after `world-data-query-split`)
Concept sources: none (build structure only; no game behaviour changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`//src/unbound/world:world` now only forwards to `:map_data` (the map as data, its I/O and the plan-shape tests) and `:volume_sample` (the column and boundary queries).
While a target still depends on the forwarder, a change to a query invalidates it even if it only reads map data.
This plan moves `render`'s dependents to the target they really use: the terrain and region-wall meshes keep the queries, the sky, the structures, the bounds grid, the HUD side and most renderers end on `:map_data`.

## Scope

- In: every cc target in `src/unbound/render` that lists the forwarder gets `:map_data`, `:volume_sample` or both instead, by the rule below.
- In: files in `render` that include `volume_sample.hpp` without using a query include `plan_shape.hpp` instead, or nothing.
- In: the two allowlist lines of `render` that name the forwarder name `:map_data`.
- Out: any other package; `world/BUILD.bazel`; the forwarder itself (the last migration plan removes it).
- Out: any change to behaviour, to a signature, or to a test assertion.
- Out (the other migration plans, disjoint files, may run in parallel): `world-migrate-sim`, `world-migrate-net`, `world-migrate-app`; then `world-migrate-world`, which needs all four merged.

## Current state

- `src/unbound/world/BUILD.bazel`: `:map_data` owns `box_section.hpp`, `map_data.hpp`, `map_sign.hpp`, `pipe_bend.hpp`, `plan_shape.hpp`, `play_bounds.hpp`, `region.hpp`, `spawn_zone.hpp`, `terrain_square.hpp`; `:volume_sample` owns `volume_sample.hpp` and depends on `:map_data`; `:world` has no files and `deps = [":map_data", ":volume_sample"]`.
- `volume_sample.hpp` includes `plan_shape.hpp`, so a file gets `pointInPlanShape`, `pointInOrOnPlanShape` and `pointInRegionFootprint` through it today.
- `render/BUILD.bazel` lists the forwarder 49 times, as `"//src/unbound/world"` or `"//src/unbound/world:world"`.
- Files in `render` that include `volume_sample.hpp`:
  - name a query (grep count above 0; the coder confirms it is code, not a comment): `layer_clip.hpp`, `region_wall_faces.hpp`, `region_wall_faces.cpp`, `region_wall_mesh.cpp`, `styled_region_wall_mesh.cpp`, `terrain_mesh.cpp`, `slice_ground.cpp`, `camera_arm.cpp`, `spawn_zone_mesh.cpp`, and the tests `terrain_clip_test.cc`, `terrain_shipped_faces_test.cc`, `terrain_bounded_test.cc`, `region_wall_pair_test.cc`, `region_wall_rabbit_hole_test.cc`, `region_wall_faces_test.cc`, `region_wall_mesh_test.cc`, `layer_clip_test.cc`, `slice_ground_test.cc`;
  - names none (grep count 0): `spawn_zone_mesh_test.cc`.
- `scripts/unused_deps_allow.txt` has two `render` lines naming the forwarder: `//src/unbound/render:backend_3d -> //src/unbound/world:world  # used without include: GameMap ...` and `//src/unbound/render:bounds_grid_mesh_test -> //src/unbound/world:world  # used without include: PlayBoundsMm ...`.
- `scripts/unused_deps.py --check` reports a dep none of whose headers a target's files include. `.bazelrc` has no `layering_check`, so the build alone does not prove a dep list is exact; `unused_deps.py` proves there is nothing extra.
- `scripts/dependency_rules.txt` has one `render:<target> -> world` line per render target that may depend on `world`; the rule is per module, so swapping one world target for another needs no rule change.

## Design

**The rule**, applied to each target `T` that lists the forwarder:

1. *Includes.* For each file of `T` that includes `src/unbound/world/volume_sample.hpp`: it uses a query when it names one of `solidIntervals`, `pointInSolidColumn`, `layerSurfaceAt`, `nearestBoundaries`, `sweepBoundaries`, `bearingFace`, `regionBoundaryLoop`, `FaceOrigin`, `FaceId`, `LayerSurface`, `IntervalBound`, `SolidInterval`, `FootprintCylinder`, `BoundaryContact`, `BoundarySweep`, `FootprintDisc`, `BearingFace`, `BoundaryLoopVertex` in code (not only in a comment).
   - Uses a query: keep the include. If it also calls `pointInPlanShape`, `pointInOrOnPlanShape`, `pointInRegionFootprint`, `pointInCircle`, `pointInWall`, `pointInPolygon` or `distancePointToSegment`, add `#include "src/unbound/world/plan_shape.hpp"`.
   - Uses no query: replace the include by `plan_shape.hpp` when it calls one of those seven functions, otherwise delete it. If the file then lacks a name it got through `volume_sample.hpp` (`GameMap`, `Region`, units), add that name's own header.
2. *Deps.* Remove the forwarder entry. Add `//src/unbound/world:volume_sample` when a file of `T` includes `volume_sample.hpp`. Add `//src/unbound/world:map_data` when a file of `T` includes one of `:map_data`'s nine headers. Keep the list sorted as the file has it.
3. *No include at all.* When no file of `T` includes a header of either target but the build needs one (a type named through another header), add `//src/unbound/world:map_data`; its allowlist line reads `//pkg:T -> //src/unbound/world:map_data  # used without include: <Type> at <file>:<line>`. The two existing lines are rewritten this way.

A header's own includes count: `layer_clip.hpp` and `region_wall_faces.hpp` include `volume_sample.hpp`, so their targets get `:volume_sample`; a target that only includes one of those two headers gets neither world target from that include.

### Public API sketch

None. No declaration changes.

### Blast radius

`render/BUILD.bazel` (49 entries), at most the include lines of the files listed, the allowlist. One package. About 50 coder turns.
`layer_clip.hpp` (target `render:layer_clip`) and `region_wall_faces.hpp` (`render:region_wall_faces`, 18 dependents) may gain a `plan_shape.hpp` include; nothing else in a header changes.

### Derived data

None: no computed value changes. Meshes, baked maps and scene shots are untouched; the render tests are the check.

## Acceptance criteria

- `bazel query 'kind(rule, rdeps(//src/unbound/render/..., //src/unbound/world:world, 1))'` prints only `//src/unbound/world:world`.
- `bazel query 'deps(//src/unbound/render:sky, 1)'` and the same for `//src/unbound/render:bounds_grid_mesh` and `//src/unbound/render:skybox_renderer` list `//src/unbound/world:map_data` and not `//src/unbound/world:volume_sample`. (A transitive path may remain until `world-migrate-world` lands: `world:structure_contains` and `world:layer_pair` still use the forwarder.)
- `grep -n volume_sample.hpp src/unbound/render/spawn_zone_mesh_test.cc` prints nothing.
- `grep -n 'world:world' scripts/unused_deps_allow.txt` shows no `render` line.
- `python3 scripts/unused_deps.py --check` passes.
- The diff of every `.cc`, `.cpp` and `.hpp` file is `#include` lines only.
- `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No behaviour changes and no public declaration changes, so there is nothing new to test.
The tester confirms the suite passes with no assertion edited, and adds no test of the target graph.

## Playtest steps

None. No scene script changes and no reshoot is needed: no drawn pixel can change.

## Sequencing

Two commits, each building and passing on its own:

1. The include edits of rule 1.
2. `render/BUILD.bazel` and the allowlist.

Can run in parallel with `world-migrate-sim`, `world-migrate-net` and `world-migrate-app` (disjoint BUILD files); a shared edit of `scripts/unused_deps_allow.txt` merges line by line. It cannot run in parallel with another plan that edits `render/BUILD.bazel`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real: no API.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
