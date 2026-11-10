# PLAN-world-data-query-split: map data and solid-volume queries as two targets

Status: ready
Pair: normal
Backlog source: none (developer request: remove the architectural debt of `src/unbound/world`; third of the series, after `overview-terrain-data` and `spawn-surface-leaf`)
Concept sources: none (build structure only; no game behaviour changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`//src/unbound/world:world` is one target that holds the map's data, its file I/O and the solid-volume queries, so 593 targets are invalidated by any change to any of them.
This plan splits it into `:map_data` (data, I/O, plan-shape tests, everything that does not need a column query) and `:volume_sample` (the queries), and keeps `:world` as a target that only forwards to both, so no dependent changes here.
The migration plans that follow move each dependent to the one it needs; only then does a query change stop invalidating data-only consumers.

## Scope

- In: new header `world/plan_shape.hpp` holding the plan-shape point tests, moved out of `volume_sample.cpp`.
- In: targets `:map_data` and `:volume_sample` in `world/BUILD.bazel`; `:world` forwards to both and owns no file.
- In: `map_data.cpp` and `spawn_zone.cpp` no longer include `volume_sample.hpp`.
- Out: any edit outside `src/unbound/world/` except two lines in `scripts/unused_deps_allow.txt`. No dependent's includes or `deps` change.
- Out: any change to what a function computes, to a signature or to Doxygen text beyond what "Design" names.
- Out: `map_data.cpp`'s own `distanceToSegment` (line 995 today) and the second `gridAxis` in `volume_sample.cpp`; both duplicates stay as they are.
- Out (follow-ups): one plan per module group that moves each dependent of `:world` to `:map_data`, `:volume_sample` or both and switches its includes (physics; render; rules, tutorial, overview, visibility; session, server, client, serve; shell, app, ui; tools, tests, the remaining `world` targets); the last one deletes `:world` and the two allowlist lines.

## Current state

Requires `PLAN-spawn-surface-leaf` merged: after it, `map_data.cpp` no longer defines `spawnSurfaceHeight` and its only use of `volume_sample.hpp` is `pointInOrOnPlanShape` in `regionShapeReachesSquare`.

- `src/unbound/world/BUILD.bazel`, `:world`: `srcs` `box_section.cpp`, `map_data.cpp`, `pipe_bend.cpp`, `play_bounds.cpp`, `spawn_zone.cpp`, `terrain_square.cpp`, `volume_sample.cpp`; `hdrs` the seven matching headers plus `map_sign.hpp` and `region.hpp`; `deps` `//unbound/game:game_mode`, `//unbound/common:sign_content`, `//unbound/common:types`, `//unbound/common:units`, `//unbound/structure:layer_style`, `//unbound/structure:structure_primitive`, `//unbound/structure:structure_style`; public.
- Include cycle inside the target: `volume_sample.hpp` includes `map_data.hpp`; `map_data.cpp` and `spawn_zone.cpp` include `volume_sample.hpp`. `spawn_zone.cpp` uses it for `pointInOrOnPlanShape` only (`mapZoneContains`, line 23).
- `volume_sample.cpp`, first anonymous namespace: `distancePointToSegment` (line 140), `pointInCircle` (152), `pointInWall` (158), `pointInPolygon` (164). Public definitions: `pointInRegionFootprint` (1145), `pointInOrOnPlanShape` (1149), `pointInPlanShape` (1166). Other uses in the file: `distancePointToSegment` at 770, 818, 990, 1481; `pointInPolygon` at 834 and 1489; `pointInPlanShape` at 179.
- `volume_sample.hpp` lines 337 to 361 declare the three public tests with their Doxygen; `pointInPlanShape` carries `\todo ISSUE 26-07-31-04`.
- No other function in the tree is named `distancePointToSegment`, `pointInCircle`, `pointInWall` or `pointInPolygon` (grep over `src`, `unbound`, `tools`, `tests`), so making them visible in namespace `unbound` makes no call ambiguous.
- `volume_sample.cpp` includes `terrain_square.hpp` and, through its header, `map_data.hpp`; it includes nothing else from `world`.
- `.bazelrc` does not enable `layering_check`, so a dependent of `:world` may include a header owned by a target `:world` depends on.
- `scripts/unused_deps.py` (docstring lines 6 to 9, 50 to 54): it reports `T -> D` when `D` has a header and no file of `T` includes one. A dep without headers is never reported, so no dependent's `:world` entry is reported. `:world` itself, having no file, would be reported for both its deps; `scripts/unused_deps_allow.txt` takes one `//a:b -> //c:d  # reason` line per exception.
- `scripts/dependency_rules.txt` holds edges between modules only; nothing changes.

## Design

**`world/plan_shape.hpp`** (new, header-only). Includes `<algorithm>`, `<cmath>`, `<cstddef>`, `map_data.hpp`, `region.hpp`. Holds, in this order, each body moved verbatim from `volume_sample.cpp` with `inline` added: `distancePointToSegment`, `pointInCircle`, `pointInWall`, `pointInPolygon`, `pointInPlanShape`, `pointInOrOnPlanShape`, `pointInRegionFootprint`.
The three public tests keep their Doxygen from `volume_sample.hpp`, moved verbatim (issue link included); the four former helpers get the Doxygen in the API sketch.
They are inline in a header so the queries' hot path (`solidIntervals` tests every candidate region's shape) compiles exactly as it does today, in one translation unit.

**`world/volume_sample.hpp`**: the three declarations and their Doxygen removed; `#include "src/unbound/world/plan_shape.hpp"` added, so every file that gets the tests through `volume_sample.hpp` today still compiles unchanged.

**`world/volume_sample.cpp`**: the four helpers and the three public definitions removed; nothing else changes (the remaining call sites resolve to the header's functions). `pointInRegionShape` (line 178) stays.

**`world/map_data.cpp`, `world/spawn_zone.cpp`**: `volume_sample.hpp` replaced by `plan_shape.hpp`.

**`world/BUILD.bazel`**:

```python
# The map as data: GameMap and its parts, .fpsmap I/O, the region index, layer-0 sampling and the
# plan-shape tests. Nothing here needs a column query.
cc_library(
    name = "map_data",
    srcs = ["box_section.cpp", "map_data.cpp", "pipe_bend.cpp", "play_bounds.cpp",
            "spawn_zone.cpp", "terrain_square.cpp"],
    hdrs = ["box_section.hpp", "map_data.hpp", "map_sign.hpp", "pipe_bend.hpp", "plan_shape.hpp",
            "play_bounds.hpp", "region.hpp", "spawn_zone.hpp", "terrain_square.hpp"],
    visibility = ["//visibility:public"],
    deps = [<the seven deps :world has today>],
)

# The solid-volume queries over a GameMap: column intervals, boundaries, sweeps, boundary loops.
cc_library(
    name = "volume_sample",
    srcs = ["volume_sample.cpp"],
    hdrs = ["volume_sample.hpp"],
    visibility = ["//visibility:public"],
    deps = [":map_data", "//unbound/common:units"],
)

# Forwards to the map data and the volume queries, for dependents that name neither yet.
cc_library(
    name = "world",
    visibility = ["//visibility:public"],
    deps = [":map_data", ":volume_sample"],
)
```

`:volume_sample` lists further deps of the seven only if `volume_sample.cpp` or `.hpp` includes one of their headers directly; `unused_deps.py --check` decides.

**`scripts/unused_deps_allow.txt`**: two lines, `//src/unbound/world:world -> //src/unbound/world:map_data  # forwarding target` and the same for `:volume_sample`.

Dependency direction inside `world`: `volume_sample -> map_data`; `world -> map_data, volume_sample`. `:map_data` depends on no `world` target. No edge between modules is new. No thread, config, key, wire or map format change, no constant.

### Public API sketch

`world/plan_shape.hpp`. The last three keep today's Doxygen from `volume_sample.hpp` lines 337 to 361 verbatim (shown shortened).

```cpp
/// \brief Distance in mm from (px, py) to the segment a-b, and the segment's nearest point in
///   (*out_x, *out_y).
/// \detail A segment shorter than 1e-6 mm (squared length <= 1e-12) is treated as the point a.
/// \pre out_x and out_y are non-null.
inline double distancePointToSegment(double px, double py, double ax, double ay, double bx,
                                     double by, double* out_x, double* out_y);

/// \brief pointInPlanShape's k_circle case: closed, distance to the centre <= radius.
/// \pre s.shape == RegionShape::k_circle (the circle fields are read whatever the shape says).
inline bool pointInCircle(PlanShape const& s, double x, double y);

/// \brief pointInPlanShape's k_wall case: closed, distance to the segment <= half_width.
/// \pre s.shape == RegionShape::k_wall.
inline bool pointInWall(PlanShape const& s, double x, double y);

/// \brief pointInPlanShape's k_polygon case: the half-open even-odd crossing test over
///   `map.region_points[s.first_point .. s.first_point + s.point_count)`; false when
///   point_count < 3.
/// \pre The index range lies inside `map.region_points`.
inline bool pointInPolygon(GameMap const& map, PlanShape const& s, double x, double y);

/// \brief The same analytic test over a bare footprint ... (verbatim, with \todo ISSUE 26-07-31-04)
[[nodiscard]] inline bool pointInPlanShape(GameMap const& map, PlanShape const& shape,
                                           double x_mm, double y_mm);

/// \brief pointInPlanShape with the boundary included for every shape ... (verbatim)
[[nodiscard]] inline bool pointInOrOnPlanShape(GameMap const& map, PlanShape const& shape,
                                               double x_mm, double y_mm);

/// \brief True iff (x_mm, y_mm) lies inside `region`'s plan-view footprint. ... (verbatim)
[[nodiscard]] inline bool pointInRegionFootprint(GameMap const& map, Region const& region,
                                                 double x_mm, double y_mm);
```

### Blast radius

- `world/volume_sample.hpp`: three declarations replaced by an include. Its target has 593 dependent targets today (it is `:world`); 54 files include the header. One recompile of those.
- `world/BUILD.bazel`: redefining `:world` re-analyses all 593 dependents once.
- `map_data.hpp` is not edited.
- Expected size: 5 world source files (1 new), 1 BUILD file, 1 allowlist. One module. About 50 coder turns, most of them the full build and test run.

### Derived data

- Kernel hash: must not change. The moved bodies are the same expressions in the same translation unit as before; `//src/unbound/physics:kernel_identity_test` is the check.
- Baked maps: `map_compile_lib` links the same code; the `.fpsmap` outputs must be byte-identical (acceptance below).
- Snapshot version and STATUS's version block: untouched.
- `docs/MAP.md`'s world section gains `plan_shape.hpp` and the two targets (orchestrator, at merge).

## Acceptance criteria

- `bazel query 'deps(//src/unbound/world:map_data)' | grep volume_sample` prints nothing.
- `grep -n 'volume_sample.hpp' src/unbound/world/map_data.cpp src/unbound/world/spawn_zone.cpp` prints nothing.
- `:world` in `world/BUILD.bazel` has no `srcs` and no `hdrs`; its `deps` are exactly `:map_data` and `:volume_sample`.
- `git diff --stat` outside `src/unbound/world/` shows `scripts/unused_deps_allow.txt` only, with two added lines.
- `git diff -M` shows the seven moved bodies and the three moved Doxygen blocks unchanged except for the added `inline`.
- `//src/unbound/physics:kernel_identity_test` and `//src/unbound/physics:collision_performance_test` pass.
- Every `maps/*.fpsmap` built at the branch tip is byte-identical to the one built at the branch base; the commit message of the last commit states the command used and its result.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- No `*_test.cc` changes.

## Test contract

The three public tests keep their contract and their tests (`world/volume_sample_test.cc`, `world/region_test.cc`, `world/spawn_zone_test.cc`); those pass untouched.

The four functions that become public get tests from the sketch above:
- `distancePointToSegment`: nearest point inside the segment, at end a, at end b; a point on the segment (distance 0); a degenerate segment (a == b) returns the distance to a and reports a.
- `pointInCircle`: inside, outside, and exactly on the radius (inside: closed).
- `pointInWall`: inside, outside beside the segment, outside beyond an end cap, on the half-width (inside: closed).
- `pointInPolygon`: inside and outside a convex and a concave polygon; `point_count` 0, 1 and 2 are false. Points on an edge or a vertex are not asserted here (half-open; `pointInOrOnPlanShape` is the function with an edge contract).
- Relation: for each shape kind, `pointInPlanShape` equals the matching per-shape function on the same points.

Float bounds sit clearly inside and outside (a millimetre either side), except the "exactly on" cases named above, which use values that are exact in binary.
Smoke scenario: none new; `kernel_identity_test` and the shipped-map tests are the end-to-end check that nothing moved.
Not to test: the target graph, the `inline` property, the 1e-12 and 1e-6 literals beyond the degenerate case named.
Precondition violations (null out pointers, a shape of the wrong kind, an index range outside the pool) are undefined and not tested.

## Playtest steps

None. Nothing a player can see changes.

## Sequencing

Each step builds and passes on its own.

1. Add `world/plan_shape.hpp` with the seven functions; add it to `:world`'s `hdrs`; in `volume_sample.hpp` replace the three declarations by the include; in `volume_sample.cpp` delete the seven definitions.
2. In `map_data.cpp` and `spawn_zone.cpp` replace the `volume_sample.hpp` include by `plan_shape.hpp`.
3. In `world/BUILD.bazel` replace `:world` by the three targets above; add the two allowlist lines. Build `//...`, run the merge-gate scripts, compare the baked maps against the base.

Cannot run in parallel with a plan that edits `volume_sample.hpp`, `volume_sample.cpp`, `map_data.cpp` or `world/BUILD.bazel`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
