# PLAN-overview-terrain-data: the overview grid's data apart from its builder

Status: ready
Pair: low
Backlog source: none (developer request: remove the architectural debt of `src/unbound/world`; first of the series in "Out")
Concept sources: none (build structure only; no game behaviour changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`OverviewTerrain` is a plain grid of bytes that the net messages, the render API and the shell pass around, but its header also declares the function that builds it from a map, so every one of those consumers depends on the map's solid-volume queries.
This plan puts the struct in a target with no dependencies and the builder in a target of its own.
It is the first step of splitting `//src/unbound/world:world` into a data target and a query target, so that a change to a query stops invalidating targets that only name data.

## Scope

- In: `OverviewTerrain`, its `at` and the three `k_overview_*` constants stay in `world/overview_terrain.hpp`, target `:overview_terrain`, which then depends on nothing in the repository.
- In: `buildOverviewTerrain` moves to `world/overview_terrain_build.hpp` / `.cpp`, new target `:overview_terrain_build`.
- In: every caller of `buildOverviewTerrain` includes the new header and lists the new target.
- Out: any change to what the function computes, to a signature, to a constant or to the wire format.
- Out (follow-ups, in this order):
  1. `PLAN-world-data-query-split`: split `:world` into a data target and a query target, with `:world` kept as a target that forwards to both.
  2. One plan per module group that moves each dependent of `:world` to the target it needs (physics; render; rules, tutorial, overview, visibility; session, server, client, serve; shell, app, ui; tools, tests), then removes the forwarding target.
  Until step 2 is done the number of targets a query change invalidates does not drop; `net:messages` still reaches `:world` through `//src/unbound/overview:overview`.

## Current state

- `src/unbound/world/overview_terrain.hpp` includes `src/unbound/world/map_data.hpp` and declares `k_overview_terrain_cells`, `k_overview_shade_floor`, `k_overview_shade_span`, `struct OverviewTerrain` (with `at`) and `buildOverviewTerrain(GameMap const&, std::uint32_t cols, std::uint32_t rows)`.
- `src/unbound/world/overview_terrain.cpp` defines `OverviewTerrain::at` and `buildOverviewTerrain`; the latter calls `topSurfaceHeight` (`world/top_surface.hpp`) and `toMillimetersF64` (`unbound/common/units.hpp`).
- `src/unbound/world/BUILD.bazel`: `:overview_terrain` has `deps = [":world", ":top_surface", "//unbound/common:units"]`; `:overview_terrain_test` depends on `:overview_terrain`, `:top_surface`, `:world`, `map_fixtures`, units, `quantity_matchers`.
- Files that include `overview_terrain.hpp`: `net/messages.hpp`, `render/view_state.hpp`, `render/renderer.hpp`, `render/hud.cpp`, `render/renderer2d_impl.cpp`, `shell/frame_inputs.hpp`, `shell/frame_assembly.hpp`, `serve/config_server.cpp`, `app/main.cpp`, `session/host_session.cpp`, `session/dedicated_server.cpp`, `tools/scene_viewer/scene_viewer.cpp`, `world/overview_terrain.cpp`.
- Files that call `buildOverviewTerrain`: `render/renderer2d_impl.cpp:91`, `serve/config_server.cpp:975`, `app/main.cpp:605` and `:1220`, `session/host_session.cpp:185`, `session/dedicated_server.cpp:121`, `tools/scene_viewer/scene_viewer.cpp:532`, and the tests `world/overview_terrain_test.cc` and `render/spawn_zone_mesh_test.cc:573`. `serve/config_server.hpp:295` names it in a comment only.
- BUILD files that list `//src/unbound/world:overview_terrain`: `render/BUILD.bazel` (lines 91, 1150, 2051, 2139), `shell/BUILD.bazel:944`, `serve/BUILD.bazel:56`, `app/BUILD.bazel:898`, `net/BUILD.bazel` (131, 198), `session/BUILD.bazel` (494, 630), `tools/scene_viewer/BUILD.bazel:316`.
- Direct dependents of the target (`bazel query 'kind(rule, rdeps(//..., //src/unbound/world:overview_terrain, 1))'`): `app:main`, `net:messages`, `net:messages_test`, `render:api`, `render:backend_2d`, `render:hud`, `render:spawn_zone_mesh_test`, `serve:serve`, `session:dedicated_server`, `session:host_session`, `shell:frame_assembly`, `world:overview_terrain_test`, `tools/scene_viewer:scene_viewer`.
- `scripts/dependency_rules.txt` holds edges between modules (`net -> world`, `render:api -> world`), not between targets of one module, so no rule changes.
- No issue is opened or closed. `ISSUE 26-09-05-02` is linked from `struct OverviewTerrain` and stays there.

## Design

- `world/overview_terrain.hpp`: remove the `map_data.hpp` include and the `buildOverviewTerrain` declaration with its Doxygen. Keep everything else, including the file comment and the issue link. Its includes are `<cstdint>` and `<vector>` only.
- `world/overview_terrain.cpp`: keep `OverviewTerrain::at` only; drop the includes it no longer needs.
- New `world/overview_terrain_build.hpp`: includes `overview_terrain.hpp` and `map_data.hpp`; declares `buildOverviewTerrain` with the Doxygen moved unchanged.
- New `world/overview_terrain_build.cpp`: the function body moved unchanged.
- `world/BUILD.bazel`:
  - `:overview_terrain`: no `deps`. Comment above it: the grid every top-down overview draws, plain data.
  - new `:overview_terrain_build`, public, `srcs`/`hdrs` the two new files, `deps = [":overview_terrain", ":top_surface", ":world", "//unbound/common:units"]`. Comment: builds the grid from a map, once per map.
  - `:overview_terrain_test`: add `:overview_terrain_build`.
- Each calling file includes `overview_terrain_build.hpp`; it keeps `overview_terrain.hpp` only if it names `OverviewTerrain` or a `k_overview_*` constant itself (all of them do). Its target lists `:overview_terrain_build`, and keeps `:overview_terrain` when a file of the target still includes that header.
- A file that used `GameMap` or another `map_data.hpp` name only through `overview_terrain.hpp` gets a direct `#include "src/unbound/world/map_data.hpp"`, and its target gets `//src/unbound/world:world` if it lacks it. From the headers read, `net/messages.hpp` and `render/view_state.hpp` name no `GameMap`; `renderer.hpp`, `frame_inputs.hpp` and `frame_assembly.hpp` already include `map_data.hpp`. The `.cpp` files were not checked: fix what the build reports.
- No new edge between modules. Inside `world`: `overview_terrain_build -> overview_terrain, top_surface, world`; `overview_terrain` has no edge. No cycle.
- No thread, config, key, wire or map format change. No constants added.

### Public API sketch

`world/overview_terrain.hpp` is unchanged apart from the removed declaration. `world/overview_terrain_build.hpp`:

```cpp
/// \brief Samples the top surface of `map` (`topSurfaceHeight`) at the centre of each of `cols` x
///   `rows` equal cells covering the map's full horizontal extent (cell (c, r) centre is
///   `x = -width/2 + (c + 0.5) * width / cols`, same for y) and normalises the heights to 0..255
///   against THIS map's sampled min/max.
/// \detail Each cell's byte is `floor(clamp((h - min) / range, 0, 1) * 255)` (clamped, then
///   truncated), where `h` is the cell's height, `min`/`max` the sampled extremes and
///   `range = max(1 mm, max - min)`. A map whose sampled heights span less than 1 mm (flat) yields
///   all zeros -- the range is floored at 1 mm, never divided by zero.
///   `map_width_mm`/`map_depth_mm` are `llround(map.width_m * 1000)` / depth likewise. Pure; cost
///   is `cols * rows` column queries, which is why callers build it ONCE per map, never per frame.
/// \pre cols >= 1 && rows >= 1; map.width_m > 0 && map.depth_m > 0 and map has at least one layer
///   (violations are undefined -- every real map satisfies this by bake).
[[nodiscard]] OverviewTerrain buildOverviewTerrain(GameMap const& map, std::uint32_t cols,
                                                   std::uint32_t rows);
```

### Blast radius

- `world/overview_terrain.hpp`, target `//src/unbound/world:overview_terrain`: 277 dependent rules. The edit removes one declaration and one include; every dependent recompiles once.
- New files are leaves.
- Expected size: 4 world files (2 new), 2 test files (include line only), 6 calling `.cpp` files, 6 BUILD files; 6 modules touched, each by an include line and a `deps` line. That is more modules than a plan should touch, and it cannot be cut smaller: the declaration moves in one commit or the tree does not link. About 40 coder turns.

### Derived data

None. Baked maps, kernel hash, snapshot version and STATUS's version block are untouched: no computed value changes.
`docs/MAP.md`'s world section names `overview_terrain.hpp` and has to name the new header and target (orchestrator, at merge).

## Acceptance criteria

- `bazel query 'deps(//src/unbound/world:overview_terrain)' | grep '^//'` prints only the target's own files and the target: no other first-party target.
- `src/unbound/world/overview_terrain.hpp` includes no first-party header and does not declare `buildOverviewTerrain`.
- `buildOverviewTerrain` is declared in `src/unbound/world/overview_terrain_build.hpp` only and defined in `overview_terrain_build.cpp` only; its Doxygen and its body are the moved text, unchanged (`git diff -M` shows no changed line inside the function).
- `grep -rn 'buildOverviewTerrain(' src tools tests` shows every calling file including `overview_terrain_build.hpp`.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- No test assertion changes: the diff of every `*_test.cc` is include lines only.

## Test contract

No behaviour changes, so no new test is needed.
`world/overview_terrain_test.cc` already pins `buildOverviewTerrain`'s contract (grid size, cell-centre sampling, normalisation, the flat-map case, stacked maps) and `OverviewTerrain::at`; it must pass with its assertions untouched.
The tester's job here is to confirm that, and to add nothing: in particular no test of the target graph (the acceptance queries cover it) and no test of the constants' values.

## Playtest steps

None. Nothing a player can see changes.

## Sequencing

One step, one commit, because the declaration cannot live in two targets:

1. Add `overview_terrain_build.hpp` / `.cpp` and the `:overview_terrain_build` target; trim `overview_terrain.hpp` / `.cpp` and the `:overview_terrain` target; switch the eight calling files and their six BUILD files. Build `//...` and fix missing direct includes the build reports.

Can run in parallel with any plan that does not touch the listed files. It must land before `PLAN-world-data-query-split`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (module count exceeded, stated above).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
