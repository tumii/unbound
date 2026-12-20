# PLAN-minimap-follows-level: The minimap shades the level the viewer is on

Status: ready
Pair: normal
Backlog source: none (developer request in a planning session)
Concept sources: none (presentation only; no CSV row covers the minimap's terrain layer)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a map with more than one level (`ubd_cave`, `ubd_skatepark`, `ubd_rabbit_hole`, `ubd_tutorial`), the HUD minimap shades the level its viewer is on: the cave floor while the player fights inside the cave, the mountain top once they are up on it. Today it always shades the manifest's one `overview_layer`, so a player inside `ubd_cave` sees the roof with five holes in it and none of the floor they move over. The switch must be generic (no per-map data) and must cost nothing measurable per frame. Where no viewer decides (map select, bird's-eye, watch view, a minimap without a viewer), every overview shows the level the spawns are on, since that is where a match starts.

## Scope

- In:
  - Every ground layer of a map (even layer index) gets its own overview grid, built once per map at load next to today's grid.
  - Each frame the shell picks the level of the minimap's viewer (the followed agent, else the ego with a body) from that viewer's height against one boundary height per level pair, with a small hysteresis band, and hands that level's grid to the HUD.
  - With no viewer (free-fly spectator, spawn screen without a body) the minimap shows the map's default level.
  - The default level becomes the spawn level: a map without an explicit `overview_layer` gets its spawn layer as overview layer (bake fallback and runtime fallback), and the shipped generators that name the upmost layer drop the key. Every viewer-less overview (map select, 2D bird's-eye, browser watch view, replay terrain) then shades the spawn floor; `overview_layer` stays as an explicit override for a map that wants another level.
  - Closes ISSUE 26-12-11-46 (cave minimap roof or floor).
- Out (non-goals and follow-ups):
  - The map-select overview, the 2D bird's-eye (`render/renderer2d_impl.cpp`), the browser watch view and its `k_overview_terrain` wire message, the replay terrain, the scene viewer's HUD (`tools/scene_viewer/scene_viewer.cpp`): they have no viewer and keep one grid from `buildOverviewTerrain`, which now shades the default (spawn) level. No code change in them, no wire or map-format change.
  - Filtering or dimming agents, flags, shots or structures on another level than the viewer's. Every symbol is still drawn.
  - `ubd_stalactite`'s and `ubd_stalactite_s`'s explicit `overview_layer: 0` (already their spawn layer; left as authored), `ubd_cave`'s low floor contrast (ISSUE 26-11-30-15) and the stalactite gangways (ISSUE 26-11-29-08).
  - Smoothing the switch (cross-fade). The switch is a hard cut in one frame.

## Current state

- `world/overview_surface.hpp` `overviewSurfaceHeight(map, x, y)`: the height the overview shades at a column, for ground layer `g = map.overview_layer.value_or(upmostGroundLayer(map))`, with everything from layer `g + 1` (its ceiling) up cut away; on the upmost layer it is `topSurfaceHeight`.
- `world/overview_terrain_build.hpp` `buildOverviewTerrain(map, cols, rows)` (target `//src/unbound/world:overview_terrain_build`): samples `overviewSurfaceHeight` at `cols x rows` cell centres and normalises them to 0..255 against that grid's own min/max. Built once per map.
- `world/overview_terrain.hpp` `OverviewTerrain` (the grid) and `k_overview_terrain_cells = 48`; 470 targets depend on it. This plan does not edit it.
- `world/volume_sample.hpp` `layerSurfaceAt(map, layer_index, x, y)`: a layer's bilinear surface at a point, total (defined for every valid index and every x, y), using the layer's raw samples whatever regions cut through it. On `ubd_cave` the shaft regions (`layer_gap`, base layer 1) carve the slab, but layers 1 and 2 stay whole under the shafts (`maps/ubd_cave_source/gen_cave.py`, `ceiling_mm`: "the surface itself stays whole").
- `world/map_data.hpp`: layers are ordered bottom-up, even = ground, odd = the ceiling over the ground below it; `upmostGroundLayer(map)` is the highest even index; layers never cross (`restoreLayerOrder`, docs/status/maps.md).
- `app/main.cpp`: holds one `unbound::OverviewTerrain overview_terrain` (line 854), built at start-up (line 1121) and on a map change (line 1692), and passes `&overview_terrain` in `shell::ShellMap` (line 1883).
- `shell/frame_inputs.hpp` `ShellMap::overview_terrain`; `shell/shell.cpp` line 788 copies it into `AssemblyContext::overview_terrain` (`shell/frame_assembly.hpp` line 127); `shell/frame_assembly.cpp` line 364 sets `hud.overview_terrain = &context.overview_terrain`; `shell/hud_state.cpp` forwards it to `HudState::overview_terrain`; `render/hud.cpp` `drawMinimapElement` draws whatever grid that pointer names. The HUD needs no change.
- `shell/frame_assembly.cpp` lines 350-355: the minimap's viewer is `followed` when set, else the ego when `ego_in_world`, else none (`overview_viewer_agent_id`). Both are `PlayerState`; `state.live.body.position` is the feet point (`unbound/kinematics/weapon_pose.hpp` reads it as `feet`).
- Multi-layer shipped maps (manifest `layers` / `overview_layer` / `spawn_layer`): `ubd_cave` 3 / 2 / 0, `ubd_rabbit_hole` 3 / 2 / 0, `ubd_tutorial` 3 / 2 / 0, `ubd_skatepark` 5 / 4 / 0, `ubd_stalactite` and `ubd_stalactite_s` 3 / 0 / 0, `ubdev_cave_stress` and `ubdev_testbed` 3 / 2 / 0. The key is written by each map's generator: `gen_cave.py` line 204, `gen_cave_stress.py` 158, `gen_testbed.py` 158, `gen_rabbit_hole.py` 722, `gen_skatepark.py` 751, `gen_tutorial.py` 1668 (and `gen_stalactite.py` 2260, 0). No shipped manifest sets `pair_bounded` on any layer.
- `world/map_compile_lib.cpp` `bakeMap` (lines 3773-3806): `spawn_layer = spec.spawn_layer.value_or(layer_count - 1)`, `overview_layer = spec.overview_layer.value_or(layer_count - 1)`, both checked even and in range; a spawn layer topping a bounded pair and an overview layer under one fail the bake; both are stored, so a baked map always has both set. `loadMap` keeps an absent key absent (hand-built and old maps); `overviewSurfaceHeight` then falls back to `upmostGroundLayer`, `spawnSurfaceHeight` to 0.
- ISSUE 26-12-11-46 (`docs/issues/low-26-12-11-46-decide-cave-minimap-roof-or-floor.md`) asks whether `ubd_cave`'s minimap shows roof or floor; no code links it; `docs/PLAYTEST.md` P-MAP-43 names it in its `ubd_cave` sub-step.

## Design

### Levels

A level is a ground layer: level `k` is layer `2k`, for `k` in `[0, n)` with `n = upmostGroundLayer(map) / 2 + 1`. A single-layer map, and a two-layer map (floor and lone ceiling), has one level. The default level is `defaultOverviewLayer(map) / 2`, where `defaultOverviewLayer(map) = map.overview_layer.value_or(map.spawn_layer.value_or(0))`: the explicit overview layer, else the spawn layer, else 0 (as `spawnSurfaceHeight` reads an absent spawn layer).

### Default level: the spawn level

- `bakeMap`: the overview fallback becomes the resolved spawn layer: `overview_layer = spec.overview_layer.value_or(spawn_layer)`. The existing checks run on it unchanged; when the fallback lies under a bounded pair the bake fails with "bake: overview_layer <g> (the spawn layer) lies under a bounded pair; name an overview_layer", an explicit one keeps today's message. No shipped map has a bounded pair.
- Runtime: `overviewSurfaceHeight`'s absent-key fallback becomes `defaultOverviewLayer(map)` instead of `upmostGroundLayer(map)` (only hand-built maps and maps loaded without the key reach it).
- Generators: delete the `"overview_layer"` line in `gen_cave.py`, `gen_cave_stress.py`, `gen_testbed.py`, `gen_rabbit_hole.py`, `gen_skatepark.py`, `gen_tutorial.py` and regenerate each manifest JSON with its generator (each has a `--check` test; run the generator, never hand-edit the JSON). Their baked maps then store overview layer 0. `gen_stalactite.py` keeps its explicit 0.

### The switch rule

Between level `k` and `k + 1` lies the ceiling of level `k` (layer `2k + 1`) and the ground of level `k + 1` (layer `2k + 2`), with the rock slab between them. The boundary is the middle of that slab at the viewer's column:

`boundary_k(x, y) = (layerSurfaceAt(map, 2k + 1, x, y).height + layerSurfaceAt(map, 2k + 2, x, y).height) / 2`

The viewer's probe height is its feet z plus `k_overview_level_probe_mm` = 1000 mm. Without a held level the viewer is on the lowest level `k` whose `boundary_k` lies above the probe (`probe < boundary_k`), else on the top level. A held level `h` (the level picked last frame for the same viewer) is kept while `boundary_{h-1} - k_overview_level_hysteresis_mm <= probe` (or `h == 0`) and `probe < boundary_h + k_overview_level_hysteresis_mm` (or `h == n - 1`); outside that band the rule without a held level decides.

Why this rule:
- The slab middle is a height nobody stays at. On `ubd_cave` (formulas in `gen_cave.py`): at the central shaft the ceiling is 24.0 m and the top 60.0 m, boundary 42.0 m; at a side shaft centre (28 cells out) the ceiling is 17.0 m and the top 55.6 m, boundary 36.3 m. A player on the cave floor (0 to 2.4 m) is at least 18 m under it, one on the top (40 m or more) at least 18 m over it. So the minimap switches halfway up a shaft when jetting out and halfway down when dropping in, the same place both ways, well before the landing.
- It needs no region test, no ray and no per-map data: two bilinear layer samples per level boundary, and the loop stops at the first boundary above the probe. A one-level map samples nothing. On `ubd_cave` it is at most 2 samples a frame.
- Layers never cross, so `boundary_k <= boundary_{k+1}` everywhere and the levels are ordered by height at every column.
- Where a slab has zero thickness (layers `2k+1` and `2k+2` touch) the boundary is the ground surface itself; the 1 m probe offset puts a player standing on it on the upper level even with rounding in the feet height, and the hysteresis band (0.5 m, below the probe offset) still lets a held lower level give way there without a jump. Where the floor and its ceiling touch outside a cave (`ubd_cave` outside its rim), the boundary lies inside the rock under the surface and the top level is picked.
- The band stops a player hovering at the slab middle from flipping the grid every frame; 0.5 m is above any frame-to-frame bob and below every slab on the shipped maps' shafts.

Numbers: `k_overview_level_probe_mm = 1000.0` and `k_overview_level_hysteresis_mm = 500.0` are engineering choices (reasons above), both in `world/overview_level.hpp`.

### Modules and files

- `world/overview_surface.hpp/.cpp`: add `overviewSurfaceHeightOnLayer(map, g, x, y)` with today's body for an explicit `g`; `overviewSurfaceHeight` becomes `overviewSurfaceHeightOnLayer(map, defaultOverviewLayer(map), x, y)`; add `defaultOverviewLayer` there (sketch below) and update `overviewSurfaceHeight`'s Doxygen (`g = defaultOverviewLayer(map)`).
- `world/map_compile_lib.cpp` `bakeMap`: the overview fallback and its message as in "Default level"; `world/map_compile_lib.hpp` and `map_data.hpp` (`GameMap::overview_layer` Doxygen: "bakeMap always sets it (the manifest's `overview_layer`, else the spawn layer)") updated.
- `world/overview_terrain_build.hpp/.cpp`: add `buildOverviewTerrainOnLayer(map, g, cols, rows)` (today's body, sampling `overviewSurfaceHeightOnLayer` with `g`); `buildOverviewTerrain` calls it with the default layer. Each grid is normalised against its own min/max, so a floor grid gets the floor's full contrast.
- New `world/overview_level.hpp/.cpp`, target `//src/unbound/world:overview_level`, deps `:map_data`, `:overview_terrain`, `:overview_terrain_build`, `:volume_sample`, `//unbound/common:units`. Holds `OverviewLevels`, `buildOverviewLevels`, `overviewLevelBoundary`, `overviewLevelAt`. New edge only inside `world`.
- `shell/frame_inputs.hpp`: `ShellMap::overview_terrain` becomes `OverviewLevels const* overview_levels`. `shell/frame_assembly.hpp`: `AssemblyContext::overview_terrain` becomes `OverviewLevels const& overview_levels`; `AssemblyState` gains `std::optional<std::uint32_t> minimap_level` and `std::optional<std::uint64_t> minimap_level_agent`. New edge `shell:frame_inputs` and `shell:frame_assembly` -> `world:overview_level` (shell already depends on world; allowed by MAP.md, add the rule line to `scripts/dependency_rules.txt` only if the check asks for it).
- `shell/frame_assembly.cpp` (around line 364): the viewer is the same as `overview_viewer_agent_id` (`followed`, else the ego when `ego_in_world`). With a viewer: `held = (state.minimap_level_agent == viewer id) ? state.minimap_level : nullopt`; `level = overviewLevelAt(map, x, y, z, held)` from `live.body.position` in mm (`toMillimeters`, as `overview/overview.cpp` line 68); store level and agent id. Without one: `level = context.overview_levels.default_level`, clear both fields. Then `hud.overview_terrain = &context.overview_levels.at(level)`.
- `shell/shell.cpp` line 788: pass `*m_in.map.overview_levels`.
- `app/main.cpp`: `unbound::OverviewLevels overview_levels` replaces `overview_terrain` (lines 854, 1121, 1692, 1701, 1883), built with `buildOverviewLevels(map, k_overview_terrain_cells, k_overview_terrain_cells)`.
- The existing shell tests that build a `ShellMap` or `AssemblyContext` (`frame_assembly_test.cc`, `shell_test.cc`, `shell_smoke_test.cc`, `replay_track_preview_smoke_test.cc`, `replay_free_fly_smoke_test.cc`, `hud_state_test.cc` if it names the field) are changed by the coder only as far as needed to compile: wrap their grid in an `OverviewLevels` with one entry.

No threads, config keys, bindings, wire or map-format changes. The sim is untouched (presentation reads `PlayerState` and the map, as the overview does today).

### Public API sketch

```cpp
// world/overview_surface.hpp

/// \brief The ground layer the viewer-less overviews shade: map.overview_layer when set, else
///   map.spawn_layer when set, else 0.
/// \detail A baked map always has overview_layer set (bakeMap falls back to the spawn layer), so
///   the later fallbacks serve hand-built maps only. Pure.
/// \pre a set overview_layer or spawn_layer is even and below map.layers.size() (loadMap and
///   bakeMap guarantee it).
[[nodiscard]] std::uint32_t defaultOverviewLayer(GameMap const& map);

/// \brief overviewSurfaceHeight for an explicit ground layer `g` instead of the map's
///   overview_layer: the top of layer g at world (x_mm, y_mm), with everything from the ceiling
///   above it (layer g + 1) cut away.
/// \detail Same rules as overviewSurfaceHeight with g given; overviewSurfaceHeight(map, x, y) ==
///   overviewSurfaceHeightOnLayer(map, defaultOverviewLayer(map), x, y)
///   for every x, y. Pure.
/// \pre map has at least one layer; buildRegionIndex has run since its regions changed; g is even
///   and g < map.layers.size() (undefined otherwise).
[[nodiscard]] MilliMeterF64 overviewSurfaceHeightOnLayer(GameMap const& map, std::uint32_t g,
                                                         MilliMeterF64 x_mm, MilliMeterF64 y_mm);

// world/overview_terrain_build.hpp

/// \brief buildOverviewTerrain for an explicit ground layer `g`: samples
///   overviewSurfaceHeightOnLayer(map, g, ...) on the same cell centres and normalises against
///   this grid's own min/max with the same rule.
/// \detail buildOverviewTerrain(map, c, r) equals buildOverviewTerrainOnLayer(map,
///   defaultOverviewLayer(map), c, r) byte for byte. Cost cols * rows
///   column queries: build once per map.
/// \pre as buildOverviewTerrain, and g is even and g < map.layers.size().
[[nodiscard]] OverviewTerrain buildOverviewTerrainOnLayer(GameMap const& map, std::uint32_t g,
                                                          std::uint32_t cols, std::uint32_t rows);

// world/overview_level.hpp

/// \brief Height above the feet at which the minimap's viewer is placed among the levels.
inline constexpr double k_overview_level_probe_mm = 1000.0;
/// \brief Half-width of the band around a level boundary in which the held level is kept.
inline constexpr double k_overview_level_hysteresis_mm = 500.0;

/// \brief One overview grid per level of a map. Level k is ground layer 2k.
struct OverviewLevels {
    /// \brief terrains[k] is buildOverviewTerrainOnLayer(map, 2k, cols, rows).
    std::vector<OverviewTerrain> terrains;
    /// \brief The level the viewer-less overviews show:
    ///   defaultOverviewLayer(map) / 2.
    std::uint32_t default_level = 0;
    /// \brief terrains[level].
    /// \pre level < terrains.size() (undefined otherwise).
    [[nodiscard]] OverviewTerrain const& at(std::uint32_t level) const;
};

/// \brief Builds every level's grid of `map`, once per map.
/// \detail terrains.size() == upmostGroundLayer(map) / 2 + 1 (1 for a one- or two-layer map);
///   terrains[default_level] equals buildOverviewTerrain(map, cols, rows) byte for byte. Cost:
///   terrains.size() * cols * rows column queries.
/// \pre as buildOverviewTerrain.
[[nodiscard]] OverviewLevels buildOverviewLevels(GameMap const& map, std::uint32_t cols,
                                                 std::uint32_t rows);

/// \brief The height between level k and level k + 1 at world (x_mm, y_mm): the middle of the
///   slab between layer 2k + 1 (level k's ceiling) and layer 2k + 2 (level k + 1's ground).
/// \detail (layerSurfaceAt(map, 2k+1, x, y).height + layerSurfaceAt(map, 2k+2, x, y).height) / 2.
///   Regions do not change it (a shaft through the slab keeps the boundary of the layers it
///   cuts). Since layers never cross, boundary(k) <= boundary(k + 1) at every column. Pure.
/// \pre 2k + 2 < map.layers.size() (undefined otherwise).
[[nodiscard]] MilliMeterF64 overviewLevelBoundary(GameMap const& map, std::uint32_t k,
                                                  MilliMeterF64 x_mm, MilliMeterF64 y_mm);

/// \brief The level a viewer with its feet at (x_mm, y_mm, z_mm) is on, for the minimap.
/// \detail probe = z_mm + k_overview_level_probe_mm; n = upmostGroundLayer(map) / 2 + 1.
///   - n == 1: 0, without sampling any layer.
///   - held empty or held >= n: the lowest k < n - 1 with probe < overviewLevelBoundary(k), else
///     n - 1. A probe exactly on a boundary is on the level above it.
///   - held h < n: h while (h == 0 or probe >= boundary(h - 1) - k_overview_level_hysteresis_mm)
///     and (h == n - 1 or probe < boundary(h) + k_overview_level_hysteresis_mm); otherwise as
///     with held empty.
///   Samples at most 2 layers per boundary it compares. Pure.
/// \pre map has at least one layer; every layer height is finite.
[[nodiscard]] std::uint32_t overviewLevelAt(GameMap const& map, MilliMeterF64 x_mm,
                                            MilliMeterF64 y_mm, MilliMeterF64 z_mm,
                                            std::optional<std::uint32_t> held);
```

### Blast radius

- `world:overview_surface`: 44 targets depend on it; one added declaration, existing behaviour unchanged.
- `world:overview_terrain_build`: 42 targets; one added declaration.
- `world:overview_terrain` (470 targets): not edited.
- New `world:overview_level`: no dependents until the shell step.
- `shell:frame_inputs`: 37 targets; one field type changes. `shell:frame_assembly`: 16 targets.
- `world:map_compile_lib` (bake fallback) and `world:map_data` (Doxygen only): a one-line behaviour change and comments.
- Size: about 14 code files (3 world headers and their sources, `map_compile_lib.hpp/.cpp`, `map_data.hpp`, `world/BUILD.bazel`, `frame_inputs.hpp`, `frame_assembly.hpp/.cpp`, `shell.cpp`, `shell/BUILD.bazel`, `main.cpp`, plus compile fixes in existing shell tests and the fallback assertions in four world tests) and six one-line generator deletions with their regenerated JSONs; modules world, shell, app, maps; roughly 50 coder turns. The generator edits are mechanical and form their own commit (step 1b), so the plan stays one unit.

### Derived data

- Six manifests (`ubd_cave`, `ubdev_cave_stress`, `ubdev_testbed`, `ubd_rabbit_hole`, `ubd_skatepark`, `ubd_tutorial`) lose their `overview_layer` key and are regenerated by their generators; `bazel build //...` rebakes them with overview layer 0. No map-format version bump: the byte layout is unchanged, only the stored value.
- Their viewer-less overviews (map select, 2D bird's-eye, watch view, replay terrain) change from the top surface to the spawn floor. Every other map's default grid stays byte-identical (`ubd_stalactite*` named 0 already; single-layer maps have only layer 0).
- Tests that pin the old fallback (an absent `overview_layer` baking or reading as the upmost layer) change with this plan: `world/map_layer_keys_test.cc`, `world/overview_surface_test.cc`, `world/overview_terrain_test.cc`, `world/map_data_test.cc` where they assert it; the coder updates those assertions to the new documented fallback.
- No wire or snapshot change; the physics kernel and its hash are untouched (the overview layer is read by presentation only).

## Acceptance criteria

- `overviewSurfaceHeight(map, x, y) == overviewSurfaceHeightOnLayer(map, default g, x, y)` and `buildOverviewTerrain` output is unchanged on every shipped map.
- `buildOverviewLevels` returns 1 grid for every single-layer map, 2 for `ubd_cave`, `ubd_rabbit_hole`, `ubd_tutorial`, `ubd_stalactite`, 3 for `ubd_skatepark`; `default_level` is 0 on every shipped map; `terrains[default_level]` equals `buildOverviewTerrain`.
- `bakeMap` on a manifest without `overview_layer` stores the spawn layer as overview layer (spawn 0 -> 0; spawn 2 on a 5-layer map -> 2); with an explicit `overview_layer` it stores that.
- No shipped generator except `gen_stalactite.py` writes `overview_layer`; every generator `--check` passes.
- On `ubd_cave` with no held level: feet on the cave floor anywhere inside the rim give 0; feet on the mountain top give 1; at the central shaft's centre feet at 40.0 m give 0 and at 42.0 m give 1 (probe 41 m and 43 m against the 42 m boundary).
- `overviewLevelAt` on a one-level map returns 0 for every input.
- In game, `hud.overview_terrain` points at the viewer's level grid; with no viewer it points at the default level's grid.
- The switch happens once per crossing: a viewer moving monotonically across a boundary changes level exactly once.
- ISSUE 26-12-11-46's file is deleted and its P-MAP-43 mention is replaced (orchestrator).
- `docs/status/presentation.md` Minimap and `docs/status/maps.md` "Layer keys" state that the in-game minimap follows the viewer's level and that every viewer-less overview shows the spawn level unless the manifest names an `overview_layer`; MAP.md lists `world:overview_level`.

## Test contract

- `overviewSurfaceHeightOnLayer` / `buildOverviewTerrainOnLayer`: on a hand-built 3-layer map, g = default equals the existing functions exactly; g = 0 returns the floor (not the roof) at a column where the three layers are apart.
- `defaultOverviewLayer`: overview set -> it; overview absent, spawn set -> spawn; both absent -> 0.
- `bakeMap`: overview absent -> the resolved spawn layer (spawn absent -> the bake's spawn fallback); overview explicit -> kept; a fallback under a bounded pair -> the bake fails with the documented message.
- `buildOverviewLevels`: count per class (1 layer, 2 layers, 3 layers, 5 layers); `default_level` with `overview_layer` absent (spawn level) and set (0 and upmost); default grid equals `buildOverviewTerrain`.
- `overviewLevelBoundary`: flat layers floor 0 m, ceiling 20 m, roof 60 m give 40 m everywhere; touching layers 1 and 2 give their common height.
- `overviewLevelAt` on that flat 3-layer map (boundary 40 m, probe = feet + 1 m):
  - no held: feet 10 m -> 0; feet 70 m -> 1; feet 38.9 m -> 0; feet 39 m -> 1 (probe on the boundary goes up).
  - held 0: feet 39.4 m -> 0 (probe 40.4 < 40.5); feet 39.5 m -> 1.
  - held 1: feet 38.5 m -> 1 (probe 39.5 >= 39.5); feet 38.4 m -> 0.
  - held out of range (5): same as no held.
  - one-layer map: 0 for any z, held empty or not.
  - 5-layer flat map: three levels, each picked in its own height band, monotone in z.
- Baked `ubd_cave` (as `world/classic_maps_test.cc` loads baked maps): the three `ubd_cave` criteria above.
- Frame assembly: with a followed agent on `ubd_cave`'s floor the HUD's grid is `levels.at(0)`, on the top `levels.at(1)`; with no viewer `levels.at(default_level)`; a different followed agent ignores the previous agent's held level.
- Smoke: one frame-assembly run on the baked `ubd_cave` map moving a followed agent from the floor up the central shaft to the top in 1 m steps: the HUD grid changes from level 0 to 1 exactly once, between feet 40 m and 42 m.
- Not tested: the two constants' values beyond the cases above, grid shading bytes, draw output.

## Playtest steps

- P-HUD-67 Minimap follows the level (`bazel build //maps:all && cp -f bazel-bin/maps/*.map.ubd maps/`, `./play --host`, `bots 0`, 3D, 1280x720, `/force map ubd_cave`):
  - Spawn on the cave floor. Correct: the minimap shows the cave floor's relief (round cavern, the floor's light and dark undulation), not a light field with five holes. Jet up the central shaft to the top. Correct: the minimap switches once to the mountain top with its five dark holes, roughly halfway up the shaft. Drop back in: it switches once back to the floor roughly halfway down, before you land.
  - Hover with the jet at the shaft's middle for a few seconds. Correct: the minimap holds one view or switches once. Wrong: it flickers between the two.
  - On the map-select screen and on the spawn screen without a body or a follow. Correct: the overview and the minimap show the cave floor (the spawn level), the spawn zones' fills on it. Wrong: the light roof field with five holes. Follow a bot in the cave (spectate): the minimap shows the level that bot is on.
  - `/force map ubd_skatepark`: drop from the upper floor through a round entrance. Correct: the minimap changes to the lower floor while falling. `/force map raindance_t2`: the minimap looks as it did before this plan (single level).
  - Wrong: the floor view while standing on the top, a switch at the moment you pass the cave ceiling or the top lip, a switch every frame. Over-corrected: a switch that waits until you land.
- Supersedes the `ubd_cave` sub-step of P-MAP-43 ("the minimap shows the roof as a light field with five dark shaft holes ... judge for ISSUE 26-12-11-46"); its spawn fill and marker sentence stays.

## Sequencing

1. `world`: `defaultOverviewLayer`, `overviewSurfaceHeightOnLayer`, `buildOverviewTerrainOnLayer` (existing functions delegate); `bakeMap`'s spawn-layer fallback; the tests pinning the old fallback updated. Build.
1b. Maps: drop `overview_layer` from the six generators, regenerate their JSONs, `bazel build //maps:all`. Can run right after step 1.
2. `world`: new `:overview_level` target with `OverviewLevels`, `buildOverviewLevels`, `overviewLevelBoundary`, `overviewLevelAt`. Build.
3. `shell`: `ShellMap::overview_levels`, `AssemblyContext::overview_levels`, `AssemblyState` fields, the level pick in `frame_assembly.cpp`, `shell.cpp`; existing shell tests adjusted to compile. Build.
4. `app/main.cpp`: build and hold `OverviewLevels`. `bazel build //...`, `tools/run_tests.sh`.

Steps 1 and 2 touch only `world` and can run beside a plan with disjoint files; step 3 conflicts with any plan editing `frame_assembly.cpp` or `frame_inputs.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: no probe; the `ubd_cave` boundary heights come from `gen_cave.py`'s formulas at cell centres, and the developer accepted them unprobed. The baked-map test cases in the test contract check them on the real (refine 4) map.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
