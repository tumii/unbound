# PLAN-top-surface-display: overview shading and spawn drape read the surface, not layer 0

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md ("26-10-11-14: ... Still needed: a 'top exposed surface' query for the overview and the spawn-disc drape on top of a hill"); issue 26-10-11-14 items (b) and (c)
Concept sources: none (no guidance CSV row covers the overview or the spawn picker's drawing; no deviation or under-playtest file touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On stacked maps the overview shading shows the surface seen from above, and spawn-zone fills and map-select markers sit on the surface a spawn stands on.
Today all three read layer 0, which on the skatepark is the 14 m pit floor under everything: the minimap and bird's-eye are flat, and the hill's spawn discs are drawn up to 235 m under the hill.

## Scope

- In:
  - A new world query `topSurfaceHeight`: the top of the highest solid in a column.
  - `buildOverviewTerrain` shades `topSurfaceHeight` instead of layer 0.
  - `buildSpawnZoneFills` places every fill vertex at `spawnSurfaceHeight` (the developer's decision: exactly where a spawn stands, structure tops and the zone's `z_span` included).
  - The 3D map-select markers and symbols (`groundLift` in `renderer3d_impl.cpp`) use `spawnSurfaceHeight` too.
  - A scene script for the skatepark's map-select screen.
- Out (non-goals and follow-ups):
  - Issue 26-10-11-14 item (a), the ski lock's board clearance (`physics/ski_field.cpp` `skiLockBoardClearance`): a simulation change with its own plan, together with 26-10-01-07 (e)(2). Its `// ISSUE 26-10-11-14` link stays.
  - The overview's min-max normalisation (issue 26-09-05-02 (b)) is unchanged. On the skatepark the range becomes 14 m to 271 m, so the hill reads bright and the two floors' own relief (a few metres) stays near black. That issue owns the mapping.
  - `overview_structures.hpp` still includes a structure when its top is at or above layer 0 at its centre; with a buried layer 0 that includes every structure, as today.
  - `render/heightfield_pick.cpp` still intersects the cursor ray with layer 0. Under the top-down map-select camera the picked x and y do not depend on the height.
  - A fill over a tall structure has steep triangles between the structure top and the ground beside it (skatepark: 176 of 644 fill vertices are on structures, up to 145 m above the ground beside them). That follows from the chosen surface and is not smoothed.
  - Later plans of the same draft: the render skip rule, the tutorial and rabbit_hole ports, the ski lock.

## Current state

- `src/unbound/world/map_data.hpp`: `sampleGround` is layer 0's interpolated height and normal. `spawnSurfaceHeight(map, x, y)` is layer 0 climbed to the top of the solid run that buries it, or a higher structure top, restricted to a covering spawn zone's `z_span` when one has it (`map_data.cpp`, from line 879).
- `src/unbound/world/volume_sample.hpp`: `solidIntervals(map, x, y)` returns the column's solid intervals ascending, each with optional `lower` and `upper` bounds (`IntervalBound::height_mm`); in a region-free single-layer column the one interval's top is bit for bit `sampleGround`'s height.
- `src/unbound/world/overview_terrain.cpp` `buildOverviewTerrain`: samples `sampleGround` at each cell centre, normalises to 0..255 against the sampled minimum and maximum (range floored at 1 mm). Target `//src/unbound/world:overview_terrain`, deps `:world` and `//unbound/common:units`. Built once per map by `renderer2d_impl.cpp`, `app/main.cpp`, `session/host_session.cpp`, `session/dedicated_server.cpp`, `serve/config_server.cpp`, always at `k_overview_terrain_cells` (48) squared.
- `src/unbound/render/spawn_zone_mesh.cpp`: `groundVertex(map, x, y, lift)` gives a fill vertex `sampleGround`'s height plus `lift` and `sampleGround`'s normal; `buildSpawnZoneFills` calls it for the centroid and every ring vertex. The header says the fill is an always-on-top overlay, so the height sets position, not visibility.
- `src/unbound/render/renderer3d_impl.cpp` `groundLift(p)`: `sampleGround` height plus `render::k_map_preview_z_offset_mm`; used by `drawSpawnMarkerRings`, `drawSpawnExclusionRing`, `drawMapSelectPreviewOverlay` (pick point and cursor) and `drawOverviewSymbols3d`.
- `tools/scene_viewer/scenes/ui_d_map_select.sh` shows the map-select screen on `testbed` (`--menu map-select --size 1280x720 --at 0`). No scene shows it on the skatepark.
- Both `overview_terrain.cpp` and `spawn_zone_mesh.cpp` carry a `// ISSUE 26-10-11-14` link.

## Design

One new leaf in `world`, then three call-site changes. No sim, wire, config, thread or map-format change; nothing here is read by `stepWorld`.

1. `src/unbound/world/top_surface.hpp` / `.cpp`, target `//src/unbound/world:top_surface` (public, `deps = [":world", "//unbound/common:units"]`): `topSurfaceHeight` as in the sketch. Implementation: walk `solidIntervals(map, x, y)` from the last interval down and return the first `upper->height_mm`; when no interval has an upper bound, return `sampleGround(map, x, y).height_mm`.
2. `overview_terrain.cpp`: the per-cell height is `topSurfaceHeight(map, x, y)`; target gains the dep `:top_surface`; the `// ISSUE 26-10-11-14` line goes; Doxygen as in the sketch.
3. `spawn_zone_mesh.cpp` `groundVertex` (rename it `surfaceVertex`): height `spawnSurfaceHeight(map, x, y) + lift_mm`; normal `sampleGround`'s when the spawn surface lies within 1 mm of `sampleGround`'s height, else straight up `(0, 0, 1)`. The `// ISSUE 26-10-11-14` line goes; the file comment and the header say "the surface a spawn stands on" where they say ground.
4. `renderer3d_impl.cpp` `groundLift`: `spawnSurfaceHeight(*m_map, x, y)` in place of the `sampleGround` height; its comment names the spawn surface. All four users keep calling it.
5. `tools/scene_viewer/scenes/ui_g_map_select_skatepark.sh`: a copy of `ui_d_map_select.sh` with `--map bazel-bin/maps/skatepark.fpsmap`, output directory `ui_g_map_select_skatepark`, and its header comment naming the skatepark and what to look for (hill zones on the hill).

Why two surfaces: the overview is a view from above, so it wants the highest surface (a cave shows its roof, a tunnel its hill). A spawn disc marks where a player will stand, which under a roof is the floor; `spawnSurfaceHeight` already is that rule, and the spawn itself uses it.

Numbers: the 1 mm normal tolerance is `spawnSurfaceHeight`'s own buried tolerance (`k_buried_tol_mm` in `map_data.cpp`).

Probes (`generated/probe/top-surface-1/` and `-2/`, BASE `3179ce203b662119d6d54eb031937a0200549a7f`; no fix to the supplied code in either; sanity passed: the probe's layer-0 heights reproduce `buildOverviewTerrain`'s bytes on all eight maps, and round 2 reproduces round 1's counts). Maps: katabatic_t2, skatepark, rabbit_hole, cave, tutorial, testbed, pipe_park, drydock_ta.
- Overview, 2304 cells per map: every column has an interval with an upper bound (the fallback never fires). The single-layer maps (katabatic_t2, pipe_park, drydock_ta) change in 0 cells. Changed cells and new range: skatepark 2232, 14.0 m to 271.1 m (was a constant 14.0 m); cave 2048, up to 59.1 m (was 2.4 m: the roof); tutorial 2304, -49.0 m to 130.0 m (was -49.5 m to 129.5 m); testbed 2260, up to 7.7 m; rabbit_hole 16. The new height is never below layer 0.
- Fills: vertices moved by more than 1 mm: skatepark 644 of 644 (up to 234.9 m), tutorial 3263 of 3263 (up to 85.5 m), testbed 14 of 2905, rabbit_hole 4 of 34, none on the other four; never downward. Vertices on a structure top: skatepark 176, tutorial 2435, rabbit_hole 4.
- Triangles spanning more than 2 m in height on the skatepark: 785 of 1120, and exactly as many with structures removed, so this is the hill's own slope. Triangles steeper than 60 degrees: skatepark 332 (406 without structures), tutorial 112 (190 without).
- Cost of all fill heights of a map: at most 12 ms (tutorial); built once per map.

### Public API sketch

`src/unbound/world/top_surface.hpp` (new; namespace `unbound`):

```cpp
/// \brief The height of the highest terrain surface in the column at world (`x_mm`, `y_mm`): what
///   a view from straight above sees of the solid world there.
/// \detail The upper bound of the highest interval of `solidIntervals(map, x_mm, y_mm)` that has
///   an upper bound. So: over plain ground, layer 0's height (bit for bit `sampleGround`'s in a
///   column with one layer and no region); over a slab, the slab's top; in a shaft through the
///   slab, the surface under the shaft; under a ceiling with rock to +infinity above it, the
///   highest surface below that rock; over a solid region, the region's top where that is the
///   highest solid; for a bounded pair, the pair's top inside a footprint and whatever lies under
///   it outside. Structures are not part of it. A column whose intervals all lack an upper bound
///   gives `sampleGround`'s height. Out-of-range coordinates behave as in `solidIntervals`. Pure.
/// \pre `map` has at least one layer and `buildRegionIndex` has run since its regions changed.
[[nodiscard]] MilliMeterF64 topSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm,
                                             MilliMeterF64 y_mm);
```

`src/unbound/world/overview_terrain.hpp`, `buildOverviewTerrain`: `\brief` and the first `\detail` sentence become

```cpp
/// \brief Samples the top surface of `map` (`topSurfaceHeight`) at the centre of each of `cols` x
///   `rows` equal cells covering the map's full horizontal extent (cell (c, r) centre is
///   `x = -width/2 + (c + 0.5) * width / cols`, same for y) and normalises the heights to 0..255
///   against THIS map's sampled min/max.
```

The rest of its `\detail` and its `\pre` stay; "ground samples" in the cost sentence becomes "column queries".

`src/unbound/render/spawn_zone_mesh.hpp`, `buildSpawnZoneFills`, replace the sentence about `radial_rings` and `lift_mm`:

```cpp
///   Every fill vertex (the centroid and each ring vertex) lies at its plan point with height
///   `spawnSurfaceHeight(map, x, y) + lift_mm`: the surface a spawn at that point stands on,
///   structure tops and the covering zone's `z_span` included. Its normal is `sampleGround`'s
///   there when that spawn surface is within 1 mm of `sampleGround`'s height, and (0, 0, 1)
///   otherwise. `radial_rings` subdivides centroid -> boundary so the fill follows the surface
///   instead of cutting one flat chord across the whole footprint; `lift_mm` floats it above the
///   surface, the same ~1 m clearance the map screen's own markers take.
```

`SpawnZoneFill::vertices`' comment: "Surface-draped fill ... the surface's normal there".

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/top_surface.hpp` (new) | `//src/unbound/world:top_surface` (new) | 0 before this plan | new leaf |
| `world/overview_terrain.hpp` | `//src/unbound/world:overview_terrain` | 277 | Doxygen only |
| `render/spawn_zone_mesh.hpp` | `//src/unbound/render:spawn_zone_mesh` | 14 | Doxygen only |
| `render/renderer3d_impl.cpp` | `//src/unbound/render:backend_3d` | 9 | one function body |

`//src/unbound/world` is not touched. Size: 2 new and 2 changed files in `world`, 3 changed in `render`, 1 scene script, 1 BUILD file; two packages; about 40 coder turns. The 277-dependent header edit is step 2, alone.

### Derived data

- Nothing baked, hashed or versioned changes: the overview shading and the fills are built in memory at map load. Kernel hash, snapshot and replay versions, `.fpsmap`: unchanged.
- The overview bytes a server and a client build differ between a build with and one without this change; nothing compares them.
- Issue 26-10-11-14 for the orchestrator: items (b) and (c) done, (a) remains; the issue's "Where" keeps `ski_field.cpp` only.
- STATUS for the orchestrator: the overview and spawn-picker lines (overview shades the top surface; fills and markers sit on the spawn surface).

## Acceptance criteria

- `topSurfaceHeight` equals `sampleGround`'s height on every single-layer map without regions, and the slab top, shaft floor, sub-ceiling surface and region top in the cases its Doxygen lists.
- `buildOverviewTerrain` on the skatepark is no longer constant, and on katabatic_t2, pipe_park and drydock_ta it returns the bytes it returns today.
- Every vertex of every fill of every shipped map has height `spawnSurfaceHeight + lift` at its plan point; a fill's plan positions, indices, `boundary_xy_mm`, `team_id` and `zone_index` are what they are today.
- `renderer3d_impl.cpp` `groundLift` calls `spawnSurfaceHeight` and no `sampleGround`.
- `overview_terrain.cpp` and `spawn_zone_mesh.cpp` carry no `ISSUE 26-10-11-14` line; `physics/ski_field.cpp` still does.
- `tools/scene_viewer/scenes/ui_g_map_select_skatepark.sh` exists, is executable and differs from `ui_d_map_select.sh` only in map, output directory and comment.
- `k_kernel_identity_hash` is unchanged.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Fixtures from `testing/map_fixtures.hpp` (`flatFloor`, `flatSlabWithShaft`, `hillyGroundWithRoundShaft`, `twoStackedGaps`, `verticalSideCavern`, a bounded pair built as `world/layer_pair_bounded_test.cc` does) and the baked maps as data.

`topSurfaceHeight`
- Single layer, no region: equal to `sampleGround`'s height, exactly, at lattice points, inside cells and outside the extent.
- Slab over a floor: the slab's top layer; inside a void shaft through it: the floor's height; one unit inside and outside the shaft's border (a circle's radius minus and plus 1 mm).
- Two stacked slabs: the upper slab's top. A lone ceiling with rock to +infinity above (an even layer count built by hand): the highest surface below it.
- Solid region: `k_z_span` above the ground gives its `z_max`; one buried in the ground gives the ground; `k_layer_offset` gives base surface plus `z_max`. A `k_void` `k_z_span` pit in plain ground gives the pit's bottom.
- Bounded pair: the pair's top inside a footprint, layer 0 outside.
- Relation, every shipped map at a grid of columns: the result is an upper bound of some interval of `solidIntervals`, and no interval with an upper bound lies above it. Do not relate it to `sampleGround` on maps with regions (a pit lies below layer 0).
- The `\pre` violations are undefined; do not test them.

`buildOverviewTerrain`
- Equals the normalisation its Doxygen states applied to `topSurfaceHeight` at the cell centres, for a stacked fixture and for two shipped maps (cols and rows equal and unequal, 1 x 1 included).
- Flat top surface gives all zeros; a stacked map whose layer 0 is flat but whose top is not gives a non-constant result.
- A single-layer region-free map: every existing expectation holds unchanged.

`buildSpawnZoneFills`
- Height relation for every vertex: `spawnSurfaceHeight + lift`, on fixtures with a zone over plain ground, over buried layer 0 (a zone on a slab), under a ceiling (cave floor, not the roof), over a box structure (inside, outside and across its edge), and with a `z_span` that selects the lower of two candidates; and on every shipped map.
- Normal relation: `sampleGround`'s normal where spawn surface and layer 0 agree within 1 mm; (0, 0, 1) on a structure top and on climbed ground. Boundary of the tolerance: a surface 0.5 mm and 1.5 mm above layer 0 (a thin box structure).
- Unchanged: vertex plan positions, indices, winding, `boundary_xy_mm`, team and zone index, the degenerate-footprint rule, `lift_mm` and `radial_rings` behaviour.

Smoke: load `maps/skatepark.fpsmap`; `buildOverviewTerrain` has more than one distinct shade; every fill vertex lies at `spawnSurfaceHeight + lift` at its point, and none lies at layer 0's height plus lift (layer 0 is buried under every zone there).

Must not be tested: shade values on shipped maps, how many cells or vertices changed, `groundLift` (no public header), the scene script, the 12 ms cost.

## Playtest steps

- P-MAP-43 Skatepark map select and minimap (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `/force map skatepark`, 3D, 1280x720 and 1920x1080):
  - On the map-select screen the spawn-zone fills on the hill lie on the hill's surface, and a zone on the floor lies on the floor; clicking in a zone puts the spawn marker on the same surface as the fill; no fill or marker is far below the terrain it belongs to.
  - The terrain shading of the map-select preview and of the in-play minimap shows the hill as a bright area; it is no longer one flat tone.
  - `/force map cave`: the zones' fills still lie on the cave floor (they do not jump to the roof), while the shading shows the roof's relief.
  - `/force map katabatic_t2`: shading, fills and markers look as before.
  - Wrong: a fill or marker under the hill or on a roof, a flat-toned skatepark, a changed single-layer map.

## Sequencing

Steps in order; each builds and leaves the tree green.

1. `world/top_surface.hpp`, `.cpp` and the `top_surface` target in `src/unbound/world/BUILD.bazel`.
2. `world/overview_terrain.cpp` and `.hpp`, dep `:top_surface` on `overview_terrain`.
3. `render/spawn_zone_mesh.cpp` and `.hpp`.
4. `render/renderer3d_impl.cpp` `groundLift`.
5. `tools/scene_viewer/scenes/ui_g_map_select_skatepark.sh` (executable).

Steps 2 and 3 change what existing tests of `overview_terrain_test` and `spawn_zone_mesh_test` may assert on stacked fixtures; a test that fails only because it pins layer 0 on such a fixture is reported to the tester, not worked around.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
