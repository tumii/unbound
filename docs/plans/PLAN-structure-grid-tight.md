# PLAN-structure-grid-tight: tight grid boxes, surface height on the grid

Status: ready
Branch: feature/physics-exact
Pair: normal
Backlog source: none; `docs/reports/2026-12-22-physics-review.md` W1 and W2, piece PX-1 of `PLAN-RUNWAY-physics-exact.md`
Concept sources: none (no behaviour changes)
Owner of the plan: planner + developer.

## Goal

The structure grid files each structure under a cube around its bounding sphere, so a long wall is a candidate far above, below and beside itself.
Filing it under its tight box cuts the candidates of an agent-sized query on `arx_novena_ta` from 7.65 to 0.37, and a whole route rollout to about a third, with bit-identical results.
`spawnSurfaceHeight`, which the route follower calls every tick of a high leg, then asks the grid instead of looping over every structure.

## Scope

- In: `structureGridBox`; the target split that avoids a dependency cycle; `spawnSurfaceHeight` on the grid; the contract texts that promise the sphere box.
- Out: a tighter query box (measured: no clear gain); caching the surface height in the route follower; any change to cell size or grid layout; `sweepLeg`'s own sphere clip (PX-7 replaces it); per-structure trig records.

## Current state

- `src/unbound/world/structure_grid.cpp` `structureGridBox`: `boundingSphere(s)` centre ± (radius + `k_structure_grid_box_pad_mm` = 2 mm). `loadMap` builds the grid (`map_data.cpp:971`); it is not stored in `.map.ubd`.
- `src/unbound/world/structure_bounds.hpp` `structureBounds`: a conservative tight box, 1 mm slack (`k_structure_bounds_slack_mm`), containing every point `structureContainsPoint` accepts.
- The cycle in the way: `structure_grid` -> `structure_bounds` -> `structure_footprint` -> `map_data` -> `structure_grid`. `structure_footprint.cpp` needs from `map_data` only `box_section.hpp` and `pipe_bend.hpp`, whose sources include nothing but `structure_primitive.hpp` and the standard library.
- `src/unbound/world/spawn_surface.cpp` `spawnSurfaceHeight`: `for (StructurePrimitive const& s : map.structures) if (top = structureTopMm(s, x, y)) consider(*top)`. `consider` only takes maxima, so the visiting order does not matter.
- Grid users: `physics/solid_set.hpp` `forEachSolidCandidate`, `world/jet_clearance.cpp`, `world/segment_solid.cpp`, `render/camera_arm.cpp`. Each needs "the box contains the solid", none needs "the box contains the sphere"; several comments argue through the sphere.
- `docs/status/maps.md` names "one bounding-sphere box per structure" (the orchestrator updates it at the merge).

## Design

1. New leaf target `//src/unbound/world:structure_shape` with `box_section.{hpp,cpp}` and `pipe_bend.{hpp,cpp}`, dep `//unbound/structure:structure_primitive`. The files stay where they are and keep their names; they leave `map_data`'s `srcs` and `hdrs`.
2. `structure_footprint` depends on `:structure_shape` instead of `:map_data`. `structure_grid` gains `:structure_bounds` and keeps `:structure_sphere`.
3. Targets whose own files include `box_section.hpp` or `pipe_bend.hpp` get a direct dep on `:structure_shape`: in `world` `structure_contains`, `segment_solid`, `spawn_surface`, `map_compile_lib` and the tests `tapered_box_test`, `pipe_bend_test`, `box_cuts_test`, `map_compile_test`; in `physics` `sim` and `pipe_collision_test`; in `render` the targets of `renderer.cpp`, `camera_arm.cpp`, `structure_mesh.cpp` and `camera_arm_test.cc`. If `scripts/unused_deps.py --check` then reports `map_data` as unused somewhere, remove it there.
4. `structureGridBox(s)` = the intersection, per axis, of the sphere cube (as today) and `structureBounds(s)` with every face moved out by `k_structure_grid_box_pad_mm`. Both contain the solid, so the intersection does and is never empty.
5. `spawnSurfaceHeight`: when `structureGridCovers(map.structure_grid, map.structures.size())`, visit only `structureGridCandidates` of the box x, y (zero width) and z from `std::numeric_limits<double>::lowest()` to `max()`; otherwise every structure, as today. The candidate buffer is a function-local `thread_local std::vector<std::uint32_t>`, so a call does not allocate once it has grown.

No new package edge: everything is inside `world`. No new thread, config key, wire or map format.

### Public API sketch

```cpp
/// \brief The box structure `s` is filed under: a conservative box that contains the solid.
/// \pre every field of `s` is finite, and structureBounds' preconditions hold for `s`.
/// \detail On each axis the overlap of two ranges that both contain the solid: boundingSphere(s)'s
///   centre +- (radius + k_structure_grid_box_pad_mm), and structureBounds(s) with each face moved
///   out by k_structure_grid_box_pad_mm. Every point p with structureContainsPoint(s, p) lies
///   inside it, at least k_structure_grid_box_pad_mm away from every face; min_mm <= max_mm on
///   each axis, also for a zero-extent primitive. The bounding sphere itself need not lie inside.
///   Pure.
[[nodiscard]] StructureBox structureGridBox(StructurePrimitive const& s);
```

- `k_structure_grid_box_pad_mm`: "How far every face of a structure's grid box lies outside the solid's own bounds, in mm."
- `buildStructureGrid`: its `\pre` becomes "structureGridBox's preconditions hold for every structure".
- `forEachSolidCandidate`: "Every solid with a point inside `query` is visited, since a grid box contains its solid."
- `queryStructureContacts` (`surface_contact.hpp`), `sweepLeg` (`grapple_step.cpp`), `blockedAt` and `floorBelowMm` (`deployable_fall.cpp`), `boomObstacles` (`camera_arm.cpp`), `isSolidSampleOnGrid` (`jet_clearance.cpp`): the reason a candidate cannot be missed is that the grid box contains the solid, not its sphere.
- `spawnSurfaceHeight`, added to `\detail`: "Structure tops come from the grid's candidates when structureGridCovers(map.structure_grid, map.structures.size()), else from every structure; the result is the same."

### Blast radius

`structure_grid` 1024 dependents, `map_data` 1022, `structure_footprint` 661: nearly the whole tree rebuilds, once, and every map bakes again (its bytes do not change). Keep the header and BUILD edits in steps 1 and 2 so the tree rebuilds twice at most.
About 14 files, mostly comments and BUILD files; modules `world`, `physics`, `render`; roughly 60 coder turns.

### Derived data

- Baked maps: unchanged content, the grid is built at load.
- Kernel hashes `k_kernel_identity_hash` and `k_ski_lock_identity_hash`: must not move (checked in the review's scratch copy). Snapshot version, replays, routes: unchanged.
- `tools/bench/baselines/dev`: re-recorded at the branch end, not here.

## Acceptance criteria

- `structureGridBox` is the per-axis overlap described above.
- Both kernel identity hashes are unchanged in the diff and `kernel_identity_test` passes.
- `//src/unbound/world:structure_footprint` does not depend on `:map_data`, and `bazel build //...` finds no cycle.
- `spawnSurfaceHeight` loops over all structures only when the grid does not cover the map.
- No comment under `src/` still says that a grid box contains a bounding sphere.
- `scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`structureGridBox` (replaces `StructureGridBoxTest.IsTheBoundingSpherePaddedOnEveryAxis`), for all seven kinds including `k_capsule`, level and tilted or sloped where the kind allows it, yawed:
- Contains the solid: random points accepted by `structureContainsPoint` lie inside the box.
- Never larger than either source: each face is no farther out than the padded sphere cube's and the padded `structureBounds`'.
- Tight where the sphere is not: for a long flat box the z extent is far below the sphere's diameter (relation, no literal).
- A zero-extent primitive gives min <= max.

Grid against no grid, on two or three baked maps with many structures (for example `arx_novena_ta` and `ubd_skatepark`), a copy of the map with a default `structure_grid` as the reference, a fixed seed, a few thousand queries, under ten seconds in all:
- `queryStructureContacts` for upright capsules and spheres near structures: same solids, normals and penetrations, bit for bit.
- `spawnSurfaceHeight` at points on, beside and away from structures, and inside a spawn zone with a `z_span`: equal, bit for bit.
- `spawnSurfaceHeight` on a hand-built map without a grid still finds the structure's top.

Smoke: `kernel_identity_test` and the existing `structure_grid_test` layout tests, unchanged apart from the replaced test.
Do not test: the pad's value, candidate counts, timings.

## Playtest steps

None.

## Sequencing

1. `structure_shape` target, `structure_footprint` onto it, direct deps for the includers. No code change; the tree builds and every test passes.
2. `structureGridBox` with its header text and `structure_grid`'s deps. Only the replaced test fails; say so in the commit message.
3. The other contract comments.
4. `spawnSurfaceHeight` on the grid.

Runs beside PX-2 or PX-3; all three edit `physics/BUILD.bazel` or its neighbours, so expect a trivial merge there.

## Open questions

None.
