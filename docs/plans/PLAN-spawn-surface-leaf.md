# PLAN-spawn-surface-leaf: spawnSurfaceHeight in a target of its own

Status: ready
Pair: low
Backlog source: none (developer request: remove the architectural debt of `src/unbound/world`; second of the series, after `overview-terrain-data`)
Concept sources: none (build structure only; no game behaviour changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`map_data.hpp` is the map's data header, included by about 90 headers, but it also declares `spawnSurfaceHeight`, whose body calls `solidIntervals`.
That one function is why `map_data.cpp` includes `volume_sample.hpp` while `volume_sample.hpp` includes `map_data.hpp`, and why the map data cannot become a target below the solid-volume queries.
This plan moves the function, its helpers and its tolerance constant into a leaf target above `:world`, like `:top_surface` and `:layer_pair`.

## Scope

- In: `spawnSurfaceHeight` and `k_buried_tolerance_mm` are declared in `world/spawn_surface.hpp`, defined in `world/spawn_surface.cpp`, target `//src/unbound/world:spawn_surface`.
- In: every file that uses either name includes the new header, and its target lists the new target.
- In: `map_data.hpp` and `map_data.cpp` no longer hold either name, nor the helpers only `spawnSurfaceHeight` used.
- Out: any change to what the function returns, to its Doxygen text, to a signature or to the constant's value.
- Out: moving the existing `spawnSurfaceHeight` tests out of `map_data_test.cc`, `tapered_box_test.cc`, `pipe_bend_test.cc` and the map tests. They keep their place and get the new include.
- Out (follow-ups, in this order):
  1. `PLAN-world-data-query-split`: split `:world` into `:map_data` and `:volume_sample`; needs this plan merged.
  2. One plan per module group that moves each dependent of `:world` to the target it needs, then removes the forwarding target.

## Current state

- `src/unbound/world/map_data.hpp:256` declares `spawnSurfaceHeight(GameMap const&, MilliMeterF64 x_mm, MilliMeterF64 y_mm)` with a 37-line Doxygen block (lines 219 to 255) that ends in `\todo ISSUE 26-07-31-03`; line 261 defines `inline constexpr double k_buried_tolerance_mm = 1.0;` with its Doxygen (lines 258 to 260).
- `src/unbound/world/map_data.cpp:879` defines the function. Lines 784 to 877 are an anonymous namespace holding `TaperRange`, `narrowTaperRange`, `taperedBoxTopMm` and `structureTopMm`; `structureTopMm` is called only at line 911, inside `spawnSurfaceHeight`. The function also calls `pointInOrOnPlanShape` and `solidIntervals` (`volume_sample.hpp`), `sampleGround` (stays in `map_data`), `boxIsTapered` (`box_section.hpp`) and `bendMeridianAt` (`pipe_bend.hpp`).
- In `map_data.cpp`, `boxIsTapered` and `bendMeridianAt` appear only in those helpers, so its includes of `box_section.hpp` and `pipe_bend.hpp` serve nothing else. Its include of `volume_sample.hpp` is still needed afterwards: `regionShapeReachesSquare` (line 1068) calls `pointInOrOnPlanShape`.
- `k_buried_tolerance_mm` is used in `map_data.cpp:893` and `render/spawn_zone_mesh.cpp:42` only.
- Files that call `spawnSurfaceHeight`:
  - code: `render/spawn_zone_mesh.cpp`, `render/renderer3d_impl.cpp`, `app/model_shot.cpp`, `rules/spawn_state.cpp`, `tools/scene_viewer/scene_runner.cpp`;
  - tests: `render/slice_ground_test.cc`, `render/spawn_zone_mesh_test.cc`, `tutorial/director_test.cc`, `tutorial/map_test.cc`, `app/model_shot_test.cc`, `rules/spawn_state_test.cc`, `world/drop_map_test.cc`, `world/map_data_test.cc`, `world/skatepark_map_test.cc`, `world/pipe_bend_test.cc`, `world/viewer_stage_test.cc`, `world/tapered_box_test.cc`, `tools/course_dims/maneuvers_test.cc`, `tools/scene_viewer/scene_runner_test.cc`.
- Headers that name the function in a comment only and need no include: `render/spawn_zone_mesh.hpp`, `render/spawn_zone_renderer.hpp`, `app/model_shot.hpp`, `rules/spawn_state.hpp`, `world/spawn_zone.hpp`, `world/viewer_stage.hpp`, `tools/scene_viewer/scene_runner.hpp`, `tools/scene_viewer/scene_script.hpp`.
- `src/unbound/world/BUILD.bazel`: `:world` holds `map_data.cpp`; the leaf targets `:top_surface` and `:layer_pair` (`deps = [":world", ...]`, public) are the pattern to follow.
- `scripts/unused_deps.py` reports a dep whose headers no file of the target includes, so each switched target must really include `spawn_surface.hpp`. `scripts/dependency_rules.txt` holds edges between modules only; no rule changes.
- `docs/issues/low-26-07-31-03-spawn-surface-height-gaps.md` stays open; its `Where:` line names `world/map_data.cpp:spawnSurfaceHeight` (orchestrator updates it at merge).

## Design

- New `world/spawn_surface.hpp`: includes `map_data.hpp` and `unbound/common/units.hpp`; holds the function's declaration with its Doxygen block and the constant with its Doxygen, both moved unchanged, the issue link included.
- New `world/spawn_surface.cpp`: the anonymous-namespace helpers and the function body, moved unchanged; includes `spawn_surface.hpp`, `box_section.hpp`, `pipe_bend.hpp`, `volume_sample.hpp` and the standard headers the moved code needs.
- New target `:spawn_surface` in `world/BUILD.bazel`, public, `deps = [":world", "//unbound/common:units", "//unbound/structure:structure_primitive"]`. Comment: the surface a spawn stands on, a column query over terrain, solid runs and structure tops.
- `map_data.hpp`: both declarations removed. `map_data.cpp`: the helpers, the function and the two includes it no longer needs removed.
- Callers: each file listed above includes `src/unbound/world/spawn_surface.hpp`; its target adds `//src/unbound/world:spawn_surface` (`:spawn_surface` inside `world`). A file keeps `map_data.hpp` when it names anything else from it.
- Dependency direction inside `world`: `spawn_surface -> world`. No edge between modules is new: `render`, `app`, `rules`, `tutorial` and the two tools already depend on `world`. No cycle.
- No thread, config, key, wire or map format change. The constant keeps its value, 1.0 mm.

### Public API sketch

`world/spawn_surface.hpp`. The two Doxygen blocks are the ones in `map_data.hpp` today (lines 219 to 255 and 258 to 260), copied verbatim; only the declarations are shown here.

```cpp
/// \brief The surface a spawn at world (x, y) should stand on: the climbed ground or a higher
///   structure top.
/// (\detail, \pre and \todo ISSUE 26-07-31-03 exactly as in map_data.hpp today)
MilliMeterF64 spawnSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm);

/// \brief How far below the top of a solid run a height must lie to count as buried in it, in
///   millimetres: `spawnSurfaceHeight`'s climb rule, and the tolerance within which a spawn
///   surface counts as layer 0's own.
inline constexpr double k_buried_tolerance_mm = 1.0;
```

### Blast radius

- `world/map_data.hpp`, target `//src/unbound/world:world`: 593 dependent targets. The edit removes one declaration and one constant, in the last step, alone with `map_data.cpp`.
- New files are leaves. The new target's dependents are the targets of the 19 files above.
- Expected size: 4 world source files (2 new), 5 calling code files, 14 test files (include line only), 7 BUILD files (`world`, `render`, `app`, `rules`, `tutorial`, `tools/scene_viewer`, `tools/course_dims`). Seven modules, each by include and `deps` lines; over the three-module limit and not divisible further, because a declaration has one home. About 60 coder turns.

### Derived data

None: no computed value changes, so baked maps, kernel hash, snapshot version and STATUS's version block are untouched.
`docs/MAP.md`'s world section and the `Where:` line of issue 26-07-31-03 name the function's home (orchestrator, at merge).

## Acceptance criteria

- `grep -n 'spawnSurfaceHeight\|k_buried_tolerance_mm' src/unbound/world/map_data.hpp src/unbound/world/map_data.cpp` prints nothing.
- `map_data.cpp` includes neither `box_section.hpp` nor `pipe_bend.hpp`.
- `spawn_surface.hpp` carries both Doxygen blocks unchanged, including `\todo ISSUE 26-07-31-03`; `git diff -M` shows no changed line inside the moved function, the moved helpers or the Doxygen.
- Every file that calls `spawnSurfaceHeight` or reads `k_buried_tolerance_mm` includes `src/unbound/world/spawn_surface.hpp`.
- `bazel query 'deps(//src/unbound/world:world)' | grep spawn_surface` prints nothing (the leaf sits above `:world`).
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- The diff of every `*_test.cc` is include lines only.

## Test contract

No behaviour changes, so no new test is needed.
`spawnSurfaceHeight` is already pinned by `world/map_data_test.cc` (ground, buried ground, structure tops, `z_span` zones), `world/tapered_box_test.cc`, `world/pipe_bend_test.cc`, `world/viewer_stage_test.cc` and the map tests; all must pass with their assertions untouched.
The tester confirms that and adds nothing: no test of the target graph and no test of the constant's value.

## Playtest steps

None. Nothing a player can see changes.

## Sequencing

Each step builds and passes on its own.

1. Add `world/spawn_surface.hpp` with the Doxygen block and the declaration of `spawnSurfaceHeight`, and the `:spawn_surface` target with that header only (`deps` as above). The definition stays in `map_data.cpp`; `map_data.hpp` keeps a bare declaration without Doxygen, and keeps the constant.
2. Switch the 19 calling files to include `spawn_surface.hpp` and their targets to list `:spawn_surface`. `render/spawn_zone_mesh.cpp` still takes the constant from `map_data.hpp` in this step.
3. Create `spawn_surface.cpp` with the helpers and the body; move the constant and its Doxygen to `spawn_surface.hpp`; remove the function, the helpers, the constant and the two unused includes from `map_data.hpp` / `map_data.cpp`. This is the step that edits the shared header.

Cannot run in parallel with a plan that edits `map_data.hpp`, `map_data.cpp` or `world/BUILD.bazel`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (moved verbatim).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; module count exceeded and stated.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
