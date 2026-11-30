# PLAN-ceiling-cutaway: top views of cave maps show the floor the teams spawn on, not the roof

Status: ready
Pair: normal
Backlog source: none (developer request in the planning session: "zoom out on maps with ceiling -> do not draw ceiling -> can we make the upper 2 layers invisible from the top? (all layers above spawn layer)").
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a map whose teams spawn under a ceiling (`ubd_stalactite`, `ubd_cave`, `ubdev_cave_stress`, `ubdev_testbed`), the map-select screen and the death zoom-out's top view show the roof slab. The cave the player is about to spawn into stays hidden. In those top views the renderer should cut the map down to the ground the spawns stand on, so the player sees the floor, the bases and the other players.

## Scope

- In:
  - A cutaway, active on the map-select camera and on any free camera (`FrameScene::camera_override`: death zoom-out, spectator top view and fly, replay camera track) whose position is above the map's highest terrain. In it:
    - terrain layers above the cutaway layer g are not drawn;
    - layer g is drawn as a closed "cut floor" (also where it meets the ceiling);
    - region walls of regions lying wholly above g are not drawn;
    - structures and features that do not touch layer g's ground are not drawn;
    - the frame draws without the sun shadow map.
  - g is the highest ground layer the map's spawn zones stand on. Maps where that is the upmost layer (`ubd_rabbit_hole`, `ubd_skatepark`, `ubd_tutorial`, every single-layer map) never cut anything.
- Out:
  - The player's own first-, third-person and chase cameras never cut, however high the body flies.
  - The 2D backend and the HUD minimap (already cut by `overviewSurfaceHeight`) are unchanged.
  - Map-select clicks are unchanged (`pickMapWorld`: the orthographic top-down ray keeps the clicked x, y; the server's `spawnSurfaceHeight` sets z).
  - Feature lights of hidden crystals still light the floor.
  - No manifest key or map-format change.

## Current state

Code read at HEAD `cc07aaa`. Probe base `f97f092`, a descendant.

- Layers: even = ground, odd = ceiling (`render/terrain_renderer.hpp` `cullsUpperSide`). `buildTerrainChunks(map, cells_per_chunk = 64)` (`render/terrain_mesh.hpp`, impl `terrain_mesh.cpp:636`) applies the hidden-face group rule. In a cell, layers that have met form a group, and layer L draws only when it is the group's lowest and the group's lowest and highest indices have equal parity (`group_draws`, `terrain_mesh.cpp:740`). Where layers 0 and 1 meet and layer 2 lies above, nothing of layers 0 and 1 is drawn there, so skipping layer 2 alone would leave a hole.
- `TerrainRenderer` (`render/terrain_renderer.{hpp,cpp}`) uploads every chunk once and records draws through four pipelines in `render(cmd, pass, mvp, frustum, cam_x, cam_y, cam_z, overview, rubber, lights, light, shadow)`: layer 0, region walls, biased ground layers above 0, and ceilings. Its `ChunkDraw` keeps `layer`. It also keeps `m_min_height_mm`/`m_max_height_mm` from `heightRangeMm(map)`.
- `StructureRenderer` (`render/structure_renderer.{hpp,cpp}`) holds one mesh: one `StructureBatch` per map structure (map order), then one per `GameMap::features` entry (`appendFeatureMeshes`), then the styled region walls (`buildStyledRegionWallMesh`). It draws `m_draws = mergeStructureBatches(...)`, which drops empty batches, and `m_wall_draws`. `renderOutlineSurfaces` draws the same runs into the outline targets.
- Region walls: `buildRegionWallMesh(map)` (`render/region_wall_mesh.hpp`) builds one mesh for every unstyled region. `Region::base_layer` and `extent` live in `world/region.hpp`: a `k_layer_gap` region spans base_layer to base_layer + 1. `ubd_cave` has five void `k_layer_gap` shafts with base 1 (skylights from the ceiling at about 18 m to the roof at about 56 m). Drawn in a cutaway, their walls would float above the floor.
- `render/renderer3d_impl.cpp`:
  - `map_select = !playing` (line ~587); the camera is `m_map_camera` (orthographic, `makeMapSelectCamera`) or, while playing, the `camera_override` camera first.
  - `drawWorld(..., map_select, ...)` builds `ShadowBinding{..., map_select ? render::noShadow() : m_shadow_uniforms}` (line ~1601) and calls `m_terrain->render(..., map_select, ...)`, `m_structure->render(..., map_select, ...)` and `m_structure->renderOutlineSurfaces(..., map_select, ...)` (lines ~2148-2170).
- Death zoom-out: `ui::deathZoomPose` glides to `ui::topViewPose` (`ui/spectator_camera.hpp`), whose height is H + `max_terrain_mm` with H > 0, so the top view always lies above the highest terrain. The shell puts it into `scene.camera_override` (`shell/frame_assembly.cpp:379`).
- Spawn layer: `GameMap::spawn_layer` (`world/map_data.hpp`). `spawnSurfaceHeight` (`world/spawn_surface.hpp`) starts at that layer and climbs out of buried ground. So on `ubd_rabbit_hole` (manifest `spawn_layer: 0`) spawns land on layer 2, and the manifest key alone does not say where spawns stand.
- STATUS: `docs/status/presentation.md` (map-select camera, shadows), `docs/status/maps.md` (layers, ceilings drawn only from below). Issues in the area: ISSUE 26-10-27-07 ("Map-select view: frame and overhang differ by map", left open) and 26-07-19-01 (terrain renderer culling, untouched).

## Measured: probe cutaway-1

`generated/probe/cutaway-1/` (`output.txt`, `probe.patch`), BASE `f97f092`. Sanity passed: 66 crystal features on `ubd_stalactite` against `k_crystal_features` = 66, no fixes. The probe ran `cutawayLayer`'s rule and the structure rule below (lattice at the map cell size over each structure's xy bounds) on the seven maps with layers above the manifest spawn layer:

| map | layers | effective g (spawn zones) | cutaway | structures hidden | features hidden | flag stand on a hidden structure |
|---|---|---|---|---|---|---|
| ubd_cave | 3 | 0 | yes | 0 / 0 | 0 / 0 | - |
| ubdev_cave_stress | 3 | 0 | yes | 0 / 0 | 0 / 0 | - |
| ubdev_testbed | 3 | 0 | yes | 0 / 0 | 0 / 0 | - |
| ubd_stalactite | 3 | 0 | yes | 112 / 266 | 28 / 66 | 0 |
| ubd_rabbit_hole | 3 | 2 | no | - | - | - |
| ubd_skatepark | 5 | 4 | no | - | - | - |
| ubd_tutorial | 3 | 2 | no | - | - | - |

The stalactite counts are equal at tolerances 250, 500, 1000 and 2000 mm. No objective lost its supporting structure at any of them: the flag overhang boxes at 280 m stand in the wall, whose layer-0 height under their bounds reaches above their bottom. The plan takes 250 mm, the smallest tolerance tried, by the rule fixed before the run.

Layer-0 coverage needs no probe. With every layer above g treated as absent, layer 0's group is {0} in every whole cell, so layer 0 draws there. Its only gaps are its own clip polygons: shafts based on layer 0 (none of the four cutaway maps has a void one; `ubd_cave`'s two base-0 regions are solid) and z_span cuts (none on these maps).

## Design

All in `src/unbound/render/`. New leaf target `//src/unbound/render:cutaway` (`cutaway.hpp`, `cutaway.cpp`), deps `//src/unbound/world:map_data`, `:spawn_surface`, `:structure_bounds`, `:volume_sample`, `//unbound/common:units`. Every render → world edge already exists (`render/BUILD.bazel` uses `world:spawn_surface` and `world:volume_sample`), so no new module edge.

1. **Cutaway layer** (`cutawayLayer`, computed once per map by the renderers' constructors). Without spawn zones, g = `map.spawn_layer.value_or(0)`. With zones, g = the maximum over zones of `layerUnder(p, spawnSurfaceHeight(map, p))`:
   - p is the zone's sample point: a circle's centre, a wall's segment midpoint, a polygon's vertex average;
   - `layerUnder` is the highest even layer whose `layerSurfaceAt` height at p is at most h + 1 mm (`k_buried_tolerance_mm`).

   No cutaway (nullopt) when g + 1 >= layers.size().
2. **Active** (`cutawayActive`, per frame in `drawFrame` next to `map_select`): `map_select || (override_z_mm && *override_z_mm > terrain_top_mm)`. Here `terrain_top_mm` = `heightRangeMm(map).max_mm` and `override_z_mm` = `s.camera_override->position_mm.z` while playing. A frame only cuts when the map has a cutaway layer.
3. **Cut floor** (`buildCutawayChunks` in `terrain_mesh`): the chunks of layer g alone, built by buildTerrainChunks' rules except that the upward group walk stops at g. Every layer above g counts as absent in every cell, for the group rule only. Implementation: factor `buildTerrainChunks`' body into a file-local builder taking `std::optional<std::size_t> cut_layer`. When set, the layer loop emits only that layer and `group_draws`' upward loop runs `k < cut_layer + 1` instead of `k < layer_count`. `buildTerrainChunks` calls it with nullopt, so its output is unchanged and its existing tests are the guard.
4. **TerrainRenderer**:
   - The constructor computes `cutawayLayer(map)`. With a value g, it appends `buildCutawayChunks(map, g)` to the same vertex and index upload as `m_cutaway_chunks` (same `ChunkDraw` fields, pipeline by layer as today: g == 0 unbiased, g > 0 biased ground).
   - It also builds a second region-wall mesh, `buildRegionWallMesh(cutawayWallMap(map, g))`, as `m_cutaway_walls`.
   - `render` gains a trailing `bool cutaway`. When true and a cutaway layer exists, it draws the regular chunks with `layer < g`, then `m_cutaway_chunks`, then `m_cutaway_walls` instead of the regular wall draw, and skips every regular chunk with `layer >= g`. When false, nothing changes.
   - `renderDepth` is unchanged.
5. **Walls above the cut** (`cutawayWallMap`): a copy of the map whose `regions` drop every region with `extent != k_z_span && base_layer > g`, with `buildRegionIndex` run on the copy. `region_points` is unchanged (indices into it stay valid). It is used for the unstyled walls (TerrainRenderer) and the styled walls (StructureRenderer).
6. **Structures** (`structuresHiddenInCutaway`, `featuresHiddenInCutaway`). A structure is hidden when `structureBounds(s).min_mm.z > G + k_cutaway_touch_mm`, where G is the maximum of `layerSurfaceAt(map, g, x, y)` over the lattice `x_i = min.x + i (max.x - min.x) / nx` (i = 0..nx, nx = max(1, ceil((max.x - min.x) / cell_mm))), the same in y, cell_mm = `map.cell_size_m * 1000`. A feature is hidden when its run is non-empty and every structure of its run is hidden.
7. **StructureRenderer**:
   - The constructor builds `m_cutaway_draws = mergeStructureBatches(batches with index_count set to 0 for each hidden structure's batch and each hidden feature's batch)`. Merging drops the emptied batches.
   - It also builds `m_cutaway_wall_draws` from `buildStyledRegionWallMesh(cutawayWallMap(map, g))`, appended to the same upload.
   - `render` and `renderOutlineSurfaces` gain a trailing `bool cutaway` that selects these two lists instead of `m_draws` and `m_wall_draws`. Without a cutaway layer the lists are empty and `cutaway` is ignored.
8. **renderer3d_impl.cpp**: compute `cutaway` once per frame. Pass it to the terrain and structure calls, and use `(map_select || cutaway) ? render::noShadow() : m_shadow_uniforms` for the shadow binding. Without that, the roof's shadow would still darken the floor.

Constants: `k_cutaway_touch_mm = 250.0` in `cutaway.hpp` (probe cutaway-1: smallest tested tolerance with no flag stand losing its base; counts flat over 250 to 2000 mm).

Threads: render thread only, everything built at renderer construction (a map swap rebuilds the renderers as today). No sim, wire, config or key change.

### Public API sketch

```cpp
// src/unbound/render/cutaway.hpp (namespace unbound::render3d)

/// \brief How far above the ground of the cutaway layer a structure's lowest point may lie and
///   still count as touching it, in mm (probe cutaway-1).
inline constexpr double k_cutaway_touch_mm = 250.0;

/// \brief The ground layer the top views cut the map down to, or nullopt when nothing lies above
///   it.
/// \detail Without spawn zones: g = map.spawn_layer, or 0 when absent. With spawn zones: g is the
///   maximum over the zones of the highest even layer whose layerSurfaceAt height at the zone's
///   sample point p is at most spawnSurfaceHeight(map, p) + k_buried_tolerance_mm. p is a circle's
///   centre, a wall's segment midpoint, or the vertex average of a polygon. Returns nullopt when
///   g + 1 >= map.layers.size() (also for a map without layers). Pure.
/// \pre buildRegionIndex has run since the map's regions changed; spawnSurfaceHeight's
///   preconditions hold.
[[nodiscard]] std::optional<std::size_t> cutawayLayer(GameMap const& map);

/// \brief Whether this frame draws the cutaway: `map_select`, or a free camera whose height
///   `override_z_mm` lies strictly above `terrain_top_mm`.
/// \detail nullopt `override_z_mm` (no free camera) with `map_select` false gives false; a camera
///   exactly at `terrain_top_mm` gives false. Pure.
[[nodiscard]] bool cutawayActive(bool map_select, std::optional<double> override_z_mm,
                                 double terrain_top_mm);

/// \brief For each of map.structures, whether the cutaway at `layer` hides it.
/// \detail Size map.structures.size(). Entry i is true when structureBounds(s).min_mm.z > G +
///   k_cutaway_touch_mm, G the maximum of layerSurfaceAt(map, layer, x, y) over the lattice x_i =
///   min.x + i (max.x - min.x) / nx (i = 0..nx, nx = max(1, ceil((max.x - min.x) / cell_mm))), y
///   likewise, over structureBounds(s)'s x and y range, cell_mm = map.cell_size_m * 1000. So a
///   structure resting on or sunk into that ground, or reaching into a slope of it anywhere under
///   its bounds, is kept; one hanging from a ceiling or standing on a slab above is hidden. Pure.
/// \pre layer < map.layers.size(); map.cell_size_m > 0; structureBounds' preconditions.
[[nodiscard]] std::vector<bool> structuresHiddenInCutaway(GameMap const& map, std::size_t layer);

/// \brief For each of map.features, whether the cutaway hides it: its run is non-empty and every
///   structure of the run is hidden in `structures_hidden`.
/// \pre structures_hidden.size() == map.structures.size(); every run lies inside it
///   (mapFeaturesError holds).
[[nodiscard]] std::vector<bool> featuresHiddenInCutaway(GameMap const& map,
                                                        std::vector<bool> const& structures_hidden);

/// \brief A copy of `map` without the regions lying wholly above layer `layer`: every region
///   whose extent is not k_z_span and whose base_layer > layer is dropped; the rest keep their
///   order, region_points is unchanged, and buildRegionIndex has run on the copy.
/// \detail Region walls built from it (buildRegionWallMesh, buildStyledRegionWallMesh) are the
///   walls the cutaway draws. Pure.
/// \pre buildRegionIndex's preconditions on `map`.
[[nodiscard]] GameMap cutawayWallMap(GameMap const& map, std::size_t layer);

// src/unbound/render/terrain_mesh.hpp

/// \brief The cut floor of layer `layer`: the chunks buildTerrainChunks(map, cells_per_chunk)
///   would build for that layer if every layer above it were absent in every cell for the
///   hidden-face group rule.
/// \detail Only chunks with chunk.layer == layer. Every other rule of buildTerrainChunks applies
///   unchanged (the second hidden-face rule, region clipping, span cut, watertight welds, bounded
///   pair samples, chunk order and bounds). So in a cell where `layer` is whole, it is drawn
///   unless it has met the layer below with opposite-parity grouping. Where it has met the
///   ceiling above, it is drawn at its own height, where buildTerrainChunks draws nothing.
///   Empty when layer >= map.layers.size() or for any input where buildTerrainChunks is empty.
///   For the upmost layer the result equals buildTerrainChunks' chunks of that layer. Pure.
/// \pre As buildTerrainChunks.
[[nodiscard]] std::vector<TerrainChunk> buildCutawayChunks(GameMap const& map, std::size_t layer,
                                                           int cells_per_chunk = 64);

// src/unbound/render/terrain_renderer.hpp: render gains a last parameter
///   ... `cutaway` (cutawayActive this frame): when set and the map has a cutaway layer g
///   (cutawayLayer), records the chunks of layers below g, the cut floor of g
///   (buildCutawayChunks) and the region walls of cutawayWallMap(map, g) instead of the chunks of
///   layers g and above and the full wall mesh; otherwise exactly today's draws.
void render(..., ShadowBinding const& shadow, bool cutaway);

// src/unbound/render/structure_renderer.hpp: render and renderOutlineSurfaces gain a last
// parameter
///   ... `cutaway`: when set and the map has a cutaway layer, records the runs without the
///   structures and features structuresHiddenInCutaway / featuresHiddenInCutaway hide, and the
///   styled walls of cutawayWallMap(map, g); otherwise today's runs.
```

### Blast radius

- `//src/unbound/render:terrain_mesh`: 60 reverse deps, so its change (one new declaration, behaviour of `buildTerrainChunks` unchanged) is sequencing step 1, alone.
- `//src/unbound/render:terrain_renderer`: 14. `//src/unbound/render:structure_renderer`: 15. `renderer3d_impl.cpp` is in `:backend_3d`.
- New `//src/unbound/render:cutaway`: leaf.
- Files: `cutaway.{hpp,cpp}` (new), `terrain_mesh.{hpp,cpp}`, `terrain_renderer.{hpp,cpp}`, `structure_renderer.{hpp,cpp}`, `renderer3d_impl.cpp`, `render/BUILD.bazel`: 10 files, one module (render), about 110 coder turns.

### Derived data

None. No baked map, layout, hash or snapshot changes; meshes are built at load. The extra GPU upload is the cut floor (at most one layer's chunks) and a second wall mesh, only on maps with a cutaway layer.

## Acceptance criteria

1. `buildTerrainChunks` output is unchanged: its existing tests pass untouched.
2. `buildCutawayChunks(map, g)` returns only layer-g chunks and covers cells where layers g and g + 1 have met (where `buildTerrainChunks` draws none of layer g).
3. `cutawayLayer` gives 0 for `ubd_stalactite`, `ubd_cave`, `ubdev_cave_stress` and `ubdev_testbed`, and nullopt for `ubd_rabbit_hole`, `ubd_skatepark`, `ubd_tutorial` and a single-layer map.
4. On `ubd_stalactite`, no structure under a flag stand objective (its bounds contain the stand's x, y with a top within 3 m below to 0.5 m above the stand) is hidden by `structuresHiddenInCutaway(map, 0)`, and at least one structure is hidden.
5. `renderer3d_impl.cpp` passes `cutawayActive(map_select, override z while playing, heightRangeMm max)` to the terrain render, structure render and outline-surface calls, and uses `noShadow()` when the cutaway is active.
6. The player's own cameras never cut: `cutawayActive` is false whenever `map_select` is false and no camera override is set (contract and code).
7. Region walls of `ubd_cave`'s base-1 shafts are absent from `cutawayWallMap(map, 0)`'s regions; its base-0 solid regions remain.
8. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- `cutawayLayer` (synthetic maps from `//src/unbound/testing:map_fixtures` or hand-built `GameMap`s, plus the baked maps):
  - one layer gives nullopt;
  - three layers, no spawn zones, spawn_layer absent gives 0; spawn_layer 2 gives nullopt;
  - three layers with a zone over open cave floor (layer 0 below layer 1) gives 0;
  - a zone where 0 and 1 have met and 2 lies above (spawn climbs to 2) gives nullopt;
  - two zones, one each way, gives nullopt (the maximum);
  - each zone shape (circle, wall, polygon) samples its documented point;
  - the baked maps of criterion 3.
- `cutawayActive`: truth table. map_select true with any override gives true; false/nullopt gives false; false with z = top + 1 gives true; z = top gives false; z = top - 1 gives false.
- `structuresHiddenInCutaway` (flat layer 0 at height 0, cell 1 m):
  - box bottom on the ground gives kept;
  - box floating with bounds min z = 0 + `k_cutaway_touch_mm` + 1 gives hidden; min z = `k_cutaway_touch_mm` - 1 gives kept (state the bound through `structureBounds`, which adds 1 mm slack);
  - box beside a slope whose ground under its bounds rises above its bottom gives kept;
  - result size equals structures.size(), and an empty structure list gives empty.
- `featuresHiddenInCutaway`: all members hidden gives hidden; one member kept gives kept; an empty run gives kept.
- `cutawayWallMap`: drops a void k_layer_gap with base 1 at layer 0; keeps base 0, keeps k_z_span whatever its base, keeps k_layer_offset with base 0; order kept; region_points equal; drops nothing at layer = upmost.
- `buildCutawayChunks`:
  - single-layer map equals `buildTerrainChunks`;
  - three-layer map with 0 and 1 met over the whole grid and 2 above: `buildTerrainChunks` has no layer-0 triangles, `buildCutawayChunks(map, 0)` covers every cell (triangle plan area equals the grid area within float tolerance);
  - cave cells (0 open below 1) give the same layer-0 triangles as `buildTerrainChunks`;
  - layer out of range gives empty;
  - every chunk's layer == the argument.
- Do not test: `k_cutaway_touch_mm`'s value, GPU draw calls, the stalactite hidden counts (112, 28).
- Smoke: load `maps/ubd_stalactite.ubdmap`, run `cutawayLayer`, `structuresHiddenInCutaway`, `featuresHiddenInCutaway`, `buildCutawayChunks(map, 0)`. The cut floor is non-empty, at least one feature and one structure are hidden, no flag-stand support is hidden, and the cut floor's plan area is at least `buildTerrainChunks`' layer-0 plan area.

## Playtest steps

P-REN-138 Ceiling cutaway in top views (`./play --host`, 1280x720):
- (a) `ubd_stalactite`: the spawn screen shows the cave floor, the plateau, the bowls and both bases with their flag boxes, no roof and no hanging stalactites. The cave walls read as a flat-topped ring.
- (b) In play on `ubd_stalactite`, suicide (K) and watch the zoom-out. The roof vanishes once the camera rises above the map's top, and the top view shows the floor and other players, with no roof shadow.
- (c) `ubd_cave`: the spawn screen and top view show the floor with no floating skylight rings.
- (d) `ubd_rabbit_hole` and `ubd_skatepark`: the spawn screen and top view are unchanged from today.
- (e) Jet as high as possible on `ubd_stalactite` and `ubd_rabbit_hole` in first and third person: nothing ever disappears.

Wrong: holes showing sky colour inside the play area, floating wall rings, a flag stand floating without its box, or the outdoor surface missing on rabbit_hole. Over-corrected: floor-standing pillars or base structures missing.

## Sequencing

1. `terrain_mesh.{hpp,cpp}`: factor the builder, add `buildCutawayChunks`. `buildTerrainChunks` behaviour unchanged. Builds and its existing tests pass. (Shared header: 60 dependents, so commit alone.)
2. New `cutaway.{hpp,cpp}` and its `cc_library` in `render/BUILD.bazel`. Builds alone.
3. `terrain_renderer.{hpp,cpp}`: cutaway chunks and walls at construction, `render(..., bool cutaway)`. Update the one caller in `renderer3d_impl.cpp` with `false`, so the tree stays green.
4. `structure_renderer.{hpp,cpp}`: cutaway runs and walls, `cutaway` on `render` and `renderOutlineSurfaces`. Callers pass `false`.
5. `renderer3d_impl.cpp`: compute `cutawayActive`, pass it to the three calls, and switch the shadow binding.
6. `tools/run_tests.sh` and the two dependency checks.

It must not run in parallel with plans touching `render/terrain_mesh*`, `terrain_renderer*`, `structure_renderer*` or `renderer3d_impl.cpp`'s `drawWorld` (check `PLAN-mesh-lod` and `PLAN-renderer-map-swap` in the queue).

## Out of scope / follow-ups

- Hidden crystals' feature lights still lighting the floor in the cutaway.
- A cut-face tint distinguishing rock tops from floor (today both shade as layer g terrain).
- `pickMapWorld` hitting the roof heightfield rather than the cut floor; harmless for an orthographic vertical ray.

## Open questions

None. The developer decided:
- merged rock shows as a cut floor, not holes;
- structures that do not touch the floor are hidden, including hanging stalactites;
- maps whose spawns stand on the upmost layer, like rabbit_hole, stay unchanged, measured through the spawn zones rather than the manifest's `spawn_layer`.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometric premise carries probe cutaway-1 (`generated/probe/cutaway-1/`, BASE `f97f092`, sanity passed); derived data: none.
- [x] P-REN-138 is free (highest in PLAYTEST.md and plans: P-REN-137); issue IDs named exist; no scene shots; no "with tests" in coder steps.
- [x] No new module dependency edge; no include cycle.
- [x] Blast radius filled in; the shared header edit is step 1 alone; 10 files, one module.
- [x] Simulation invariants: untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
