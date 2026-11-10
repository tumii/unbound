# PLAN-world-migrate-world: the world package's own targets migrate and the forwarding target is removed

Status: ready
Pair: low
Backlog source: none (developer request: remove the architectural debt of `src/unbound/world`; last of five migration plans after `world-data-query-split`)
Concept sources: none (build structure only; no game behaviour changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`//src/unbound/world:world` only forwards to `:map_data` and `:volume_sample`. After the four other migration plans, only targets inside `src/unbound/world` still use it, among them the leaves everything else hangs on (`flat_map`, `structure_contains`, `structure_footprint`, `layer_pair`, `viewer_stage`).
This plan moves those to the target they use and deletes the forwarder, so the label `//src/unbound/world` stops existing and a new dependent has to say whether it needs the map's data or its queries.
It also reports the number the series was for: how many targets a query change still invalidates.

## Scope

- In: every cc target in `src/unbound/world/BUILD.bazel` that lists `:world` gets `:map_data`, `:volume_sample` or both instead, by the rule below.
- In: files in `world` that include `volume_sample.hpp` without using a query include `plan_shape.hpp` instead, or nothing.
- In: the `:world` target and its two allowlist lines are deleted.
- In: the commit message of the last commit states the dependent counts named under "Acceptance criteria".
- Out: any change to behaviour, to a signature, or to a test assertion.
- Out: splitting `:map_data` further (file I/O apart from the data types). If the counts show it would pay, that is a new draft for the developer.

## Current state

Requires `world-migrate-sim`, `world-migrate-net`, `world-migrate-render` and `world-migrate-app` merged: `bazel query 'kind(rule, rdeps(//..., //src/unbound/world:world, 1))'` must list only `//src/unbound/world:` targets before this plan starts. If it lists another package, stop and report it; do not migrate that package here.

- `src/unbound/world/BUILD.bazel`: `:map_data` owns `box_section.hpp`, `map_data.hpp`, `map_sign.hpp`, `pipe_bend.hpp`, `plan_shape.hpp`, `play_bounds.hpp`, `region.hpp`, `spawn_zone.hpp`, `terrain_square.hpp`; `:volume_sample` owns `volume_sample.hpp` and depends on `:map_data`; `:world` has no files and `deps = [":map_data", ":volume_sample"]`. The file lists `":world"` 39 times, the forwarder's own name included.
- Already migrated: `:spawn_surface` names `:map_data` and `:volume_sample` directly.
- Libraries and binaries that list `:world`: `flat_map`, `viewer_stage`, `structure_contains`, `structure_footprint`, `jet_clearance`, `layer_pair`, `top_surface`, `overview_terrain_build`, `map_compile_lib`, `map_export`, `gen_rolling_hills`. The rest are tests.
- Files in `world` that include `volume_sample.hpp`: `top_surface.cpp`, `jet_clearance.cpp`, `map_compile_lib.cpp`, `spawn_surface.cpp`, `volume_sample.cpp`, and the tests `volume_sample_test.cc`, `top_surface_test.cc`, `jet_clearance_test.cc`, `layer_pair_test.cc`, `layer_pair_bounded_test.cc`, `map_compile_normals_test.cc`, `map_compile_bounded_test.cc`, `bounded_pair_mesh_smoke_test.cc`, `drop_map_test.cc`, `skatepark_map_test.cc`, `testbed_map_test.cc`, `cave_map_test.cc`, `rabbit_hole_map_test.cc`. Which of the tests name a query was not checked; rule 1 decides.
- `scripts/unused_deps_allow.txt` lines 142 and 143: `//src/unbound/world:world -> //src/unbound/world:map_data  # forwarding target` and the same for `:volume_sample`.
- Nothing else names the forwarder: `scripts/depgraph.py` names only `map_compile_lib`, `map_compile`, `map_export` and `map_compile_test`; `maps/`, `dist/` and the root BUILD file do not list it; `docs/MAP.md` uses `world` as the module's name, not as a label.
- `scripts/unused_deps.py --check` reports a dep none of whose headers a target's files include. `.bazelrc` has no `layering_check`.

## Design

**The rule**, applied to each target `T` that lists `:world`:

1. *Includes.* For each file of `T` that includes `src/unbound/world/volume_sample.hpp`: it uses a query when it names one of `solidIntervals`, `pointInSolidColumn`, `layerSurfaceAt`, `nearestBoundaries`, `sweepBoundaries`, `bearingFace`, `regionBoundaryLoop`, `FaceOrigin`, `FaceId`, `LayerSurface`, `IntervalBound`, `SolidInterval`, `FootprintCylinder`, `BoundaryContact`, `BoundarySweep`, `FootprintDisc`, `BearingFace`, `BoundaryLoopVertex` in code (not only in a comment).
   - Uses a query: keep the include. If it also calls `pointInPlanShape`, `pointInOrOnPlanShape`, `pointInRegionFootprint`, `pointInCircle`, `pointInWall`, `pointInPolygon` or `distancePointToSegment`, add `#include "src/unbound/world/plan_shape.hpp"`.
   - Uses no query: replace the include by `plan_shape.hpp` when it calls one of those seven functions, otherwise delete it. If the file then lacks a name it got through `volume_sample.hpp`, add that name's own header.
2. *Deps.* Remove `":world"`. Add `":volume_sample"` when a file of `T` includes `volume_sample.hpp`. Add `":map_data"` when a file of `T` includes one of `:map_data`'s nine headers. Keep the list sorted as the file has it.
3. *No include at all.* When no file of `T` includes a header of either target but the build needs one, add `":map_data"` and an allowlist line `//src/unbound/world:T -> //src/unbound/world:map_data  # used without include: <Type> at <file>:<line>`.

Then delete the `cc_library(name = "world", ...)` block with its comment, and allowlist lines 142 and 143.
Update the comments in `world/BUILD.bazel` that say "split from :world" or "kept apart from :world" to name the target they mean (`:map_data` or `:volume_sample`); a comment must describe the file as it is.

`map_compile_lib`'s comment says its stb and json deps "must never enter the game/server graph -- keep them out of :world"; it becomes "keep them out of `:map_data` and `:volume_sample`".

### Public API sketch

None. No declaration changes.

### Blast radius

`world/BUILD.bazel`, the include lines of some of the 18 test and source files above, two allowlist lines. One package. About 50 coder turns.
Deleting `:world` breaks any target elsewhere that still lists it; the precondition above makes that set empty.

### Derived data

None: no computed value changes. Baked maps must stay byte-identical (the bake links the same code); kernel hashes and the snapshot version are untouched.
`docs/MAP.md`'s world section and STATUS get the final target layout and the measured counts (orchestrator, at merge).

## Acceptance criteria

- `bazel query //src/unbound/world:world` fails with "no such target".
- `grep -rn '"//src/unbound/world"' --include=BUILD.bazel .` and `grep -rn 'world:world' --include=BUILD.bazel scripts .` print nothing.
- `bazel query 'deps(//src/unbound/world:map_data)' | grep volume_sample` prints nothing.
- `bazel query 'somepath(//src/unbound/world:flat_map, //src/unbound/world:volume_sample)'` prints nothing, and the same for `:structure_footprint` and `//src/unbound/testing:map_fixtures`.
- The last commit's message states three numbers, each the line count of `bazel query 'kind(rule, rdeps(//..., <target>))'`: for `//src/unbound/world:map_data`, for `//src/unbound/world:volume_sample`, and their difference. Before the series both were 593.
- Every `maps/*.fpsmap` built at the branch tip is byte-identical to the one built at the branch base; the commit message states the command used and its result.
- `python3 scripts/unused_deps.py --check` passes.
- The diff of every `.cc`, `.cpp` and `.hpp` file is `#include` lines only.
- `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No behaviour changes and no public declaration changes, so there is nothing new to test.
The tester confirms the suite passes with no assertion edited, and adds no test of the target graph.

## Playtest steps

None.

## Sequencing

Each step builds and passes on its own.

1. The include edits of rule 1.
2. The libraries and binaries: `flat_map`, `viewer_stage`, `structure_contains`, `structure_footprint`, `jet_clearance`, `layer_pair`, `top_surface`, `overview_terrain_build`, `map_compile_lib`, `map_export`, `gen_rolling_hills`.
3. The tests.
4. Delete `:world` and its two allowlist lines; fix the BUILD comments; build `//...`; compare the baked maps against the base; take the three counts for the commit message.

Cannot run in parallel with a plan that edits `world/BUILD.bazel`.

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
