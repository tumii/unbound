# PLAN-out-of-bounds-grid: the play-area boundary grid

Status: in progress (coder live, 2026-09-07)
Backlog source: none on disk — dictated by the developer in the planning session of 2026-09-06, quoted verbatim below.
Concept sources: none — no `csvs/` row speaks about the play area; every number here is the developer's request or a stated engineering choice.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The developer's draft, verbatim:

> write a plan for adding an "out of bounds" grid.
> it cannot be passed by any suit, but projectiles fly through it.
> by default, it is at the edges of the map, but could be set further inward (external map is then just visual fidelity)
> it is visualized as vertical grid structure, by default a 1x1m grid in bright yellow (but can be styled by map like height lines etc )
> it is only drawn in the vicinity of the player, (fading in at like 20m, fully solid and flowing at like 10m) <- very rough tuning constants.

Resolved with the developer: "flowing" was an autocorrect of **glowing** — the grid is static, no animation; within the near band the lines carry a soft halo. The 2D slice view shows the bounds too (a vertical line where the slice crosses them; the bird's-eye view outlines the rectangle).

## Goal

Today the map's physical extent is an invisible wall: `step()` clamps every body to `±width_m/2, ±depth_m/2` and nothing draws it, so a player skiing along a classic map's rim hits nothing they can see. This plan makes the play area an authored, visible rectangle (`play_bounds`) that suits cannot leave, that projectiles ignore, and that the 3D view draws as a vertical yellow grid only near the player. Maps may set the rectangle inside the terrain so the outer terrain becomes scenery, which the classic T2 imports (whose original mission areas were smaller than their heightmaps) need to play right — TARGET.md's "jetpack shooter in the Tribes lineage" on the imported maps.

## Scope

- In:
  - `GameMap` carries an optional axis-aligned `play_bounds` (world mm) and a `BoundsStyle` (colour, grid spacing); `.fpsmap` and the manifest carry both; export round-trips them; `flip_x`/`rotate_quarter_turns` transform them; bake validates them.
  - `stepWorld` clamps player bodies to the effective bounds (the authored rectangle, else the map extent — today's behaviour). Projectiles keep today's clamp at the **map extent** and never see the play bounds.
  - `selectSpawn` clamps and relocates within the effective bounds; `spawnPickRefusal` refuses a pick outside them with a new `SpawnPickRefusal::k_outside_bounds` and the join prompt names it.
  - 3D backend: a new translucent draw pass renders the four vertical faces of the bounds as a 1 m grid in the style colour, faded by distance from the ego (start 20 m, full 10 m), with a halo inside the near band; the map-select overview draws it unfaded.
  - 2D backend: the side view draws a vertical line with grid ticks where the slice crosses the bounds, same fade; the bird's-eye view strokes the rectangle.
  - Every shipped manifest stays as it is (bounds absent = map extent); the bake output changes layout, so `bazel build //maps:all` regenerates all `.fpsmap` files.
- Out (non-goals and follow-ups):
  - No ceiling / vertical bound. No non-rectangular bounds.
  - Deployables thrown past the bounds land outside (they are projectiles until they rest); allowed for now — ISSUES follow-up "deployables outside the play bounds".
  - Attaching to (`attach_held`) or ski-riding the bounds face: not a face, no grab; the clamp kills the normal velocity exactly as the map edge does today.
  - Minimap and browser watch view do not draw the bounds (follow-up).
  - Retuning any shipped map's `play_bounds` inward (art/placement work, separate backlog item; this plan only makes it authorable).
  - The 2D camera's pan limits (`sliceVisibleRange`) stay at the map extent — the outer terrain is visible scenery.
  - Animation of any kind on the grid.

## Current state

- **Extent clamp, players:** `src/unbound/physics/physics_world.cpp` ~L910–927 ("Map edges are solid walls"): `half_width = map.width_m*1000/2`, clamps `new_pos.x/y` and calls `resolveWallImpact(new_v, ±x/±y normal)`. This is the only place the sim confines a body.
- **Extent clamp, projectiles:** `src/unbound/physics/projectile.cpp` ~L238–266: the same clamp against the ball's *surface* (`± half - radius`), sets `hit_something`, bounces when `should_bounce`. Unchanged by this plan.
- **Spawn:** `src/unbound/server/spawn_select.cpp` `selectSpawn` clamps the request to `±half_width_mm/±half_depth_mm` (L160–163) and the no-zone `searchOutward` legality lambda (L180–184) tests the same box; `spawnPickRefusal` (L190+) tests zones and reservations only. `SpawnPickRefusal` lives in `src/unbound/world/spawn_zone.hpp` L47 (`k_none, k_outside_zone, k_reserved_nearby`); `ui/join_prompt.hpp` `spawnPickPromptFor` switches on it; `app/main.cpp` L1088 calls `spawnPickRefusal`.
- **Map data:** `src/unbound/world/map_data.hpp` `GameMap { width_m, depth_m, cell_size_m, layers, structures, skybox, regions, region_points, spawn_zones, objectives, region_index_* }`; `world/layer_style.hpp` `LayerRgba` + `LayerStyle` (the pattern for map-authored colours: defaults reproduce the old look, render reads it, sim never does). `.fpsmap` layout is the comment at the top of `map_data.cpp` (unversioned dev format, GUIDELINES "On-disk formats are unversioned in dev"). Round-trip tests in `map_data_test.cc` (`RoundTripPreservesPerLayerStyle` is the model).
- **Bake:** `src/unbound/world/map_compile_lib.{hpp,cpp}`: `parseManifest` (top-level keys `name, cell_size_mm, mirror, layers, structures, regions, spawn_zones, objectives, skybox, flip_x, rotate_quarter_turns`; unknown top-level keys are ignored), `parseLayerRgba`/`parseLayerStyle` (L96–109, the `[r,g,b,a] in [0,1]` validator), `validateSpawnZones` (objectives must lie inside the extent, L741–753), `transformMapOrientation` (L1369–1420: layers, `width_m/depth_m` swap on odd turns, structures, regions, zones, objectives), `bakeMap` (L1422+: mirror expansion → validate → `transformMapOrientation`), `serializeManifest` (L1716+, `layerStyleToJson` emits only non-default keys), `exportMap`. Tests: `map_compile_test.cc`.
- **3D draw passes** (`src/unbound/render/`, namespace `unbound::render3d`): `terrain_renderer.{hpp,cpp}` (pattern for a pipeline with fragment uniforms: `TerrainFragUniforms` + pure `makeTerrainFragUniforms`, pinned in `terrain_renderer_test.cc` without a GPU), `structure_renderer` (terrain.vert + own frag), `spawn_zone_renderer` (own pipeline with depth test/write off, cull none), `entity_renderer.cpp` L264–276 (the straight-alpha blend state to copy). Shaders: `render/shaders/*.vert|frag` + checked-in `.spv` via `tools/shaders/recompile.sh` (needs `glslc`), embedded by `glsl_shader` in `render/BUILD.bazel`. `structure.frag` has the world-axis grid `lineMask` + density fade to copy. `terrain_mesh.hpp`: `TerrainVertex` (float3 position mm + float3 normal), `HeightRangeMm heightRangeMm(GameMap const&)`. `renderer3d_impl.cpp`: passes constructed in `Renderer3d::Renderer3d` (L96–116), drawn in `drawWorld` inside `m_gpu->renderFrame` (L762–771: skybox, star, terrain, structure, spawn zones (map-select only), entities). `FrameScene` (`render/renderer_api.hpp` L92+): `ego_has_body`, `ego` (`PlayerState`), `follow_state`, `view_mode`.
- **2D backend** `src/unbound/render/renderer.cpp`: `sliceVisibleRange` (L432, ray/AABB slab clip of the slice against the extent — the same math the bounds crossing needs), `drawGround` (L500), `sliceCoordinate` (L421), `worldToScreen(camera, s, z)` (L64), `drawBirdsEyeView` (L1090, draws the extent rectangle at L1127–1130) and `drawSpawnZonesBirdsEye`.
- **Dependency rules:** `scripts/dependency_rules.txt` lists render at target granularity (`render:backend_3d -> render:structure_renderer`, `render:structure_renderer -> render:terrain_vert`, `render:common -> render:spawn_zone_mesh`, ...). `scripts/dependency-graph.sh --check` must pass.
- STATUS.md: "Layer style and map orientation at bake" (the `LayerStyle` precedent), "Volume doctrine" (walls are derived boundaries — the bounds are deliberately *not* a region: a region is solid to projectiles). ISSUES.md: "lateral map edges show void under structures ending at y = ±40 m" (tutorial; the grid will now mark those edges — not fixed, just visible).

## Design

### Data (leaf: `src/unbound/world/play_bounds.hpp`, header-only, added to `:world` hdrs)

```cpp
struct PlayBoundsMm { double min_x_mm, max_x_mm, min_y_mm, max_y_mm; operator== = default; };
struct BoundsStyle  { LayerRgba color{1.0f, 0.85f, 0.0f, 1.0f}; double grid_spacing_mm = 1000.0; operator== = default; };
```
`LayerRgba` is reused from `layer_style.hpp` (world's one colour type). `GameMap` gains `std::optional<PlayBoundsMm> play_bounds;` (absent = the map extent, so every hand-built test map keeps working) and `BoundsStyle bounds_style;`. `map_data.hpp` gains `effectivePlayBounds(GameMap const&)`. The sim reads only `effectivePlayBounds`; render reads both.

### `.fpsmap` (map_data.cpp, both writer and reader, update the layout comment)

Immediately after `cell_size_m`: `uint8 has_play_bounds; 4x double min_x/max_x/min_y/max_y (written always, ignored on read when the flag is 0); 4x float bounds colour r/g/b/a; double grid_spacing_mm`. No version bump, no compat reader (GUIDELINES).

### Manifest (map_compile_lib)

Optional top-level object `"play_bounds"` with four optional keys:
```json
"play_bounds": { "x_mm": [-300000, 300000], "y_mm": [-250000, 250000], "color": [1, 0.85, 0, 1], "grid_spacing_mm": 1000 }
```
- `x_mm`/`y_mm`: arrays of exactly two numbers, `min < max`; **both or neither** (one alone fails: `manifest.play_bounds: x_mm and y_mm must be given together`). Coordinates are in the FINAL post-mirror, pre-`flip_x`/rotation frame, exactly as regions/zones are authored; the rectangle is never mirrored (a rectangle is its own mirror image only if the author centres it — their choice).
- `color`: `parseLayerRgba` rules (`manifest.play_bounds.color: expected [r, g, b, a] in [0, 1]`). `grid_spacing_mm`: number `> 0` (`manifest.play_bounds.grid_spacing_mm must be > 0`).
- `ManifestSpec` gains `std::optional<PlayBoundsMm> play_bounds; BoundsStyle bounds_style;`.
- `bakeMap`: after mirror expansion and before `transformMapOrientation`, when `play_bounds` is set: fail `bake: play_bounds lies outside the map extent` unless `-half_w <= min_x && max_x <= half_w` (same for y, inclusive); then fail `bake: spawn_zone N has its anchor outside the play bounds` / `bake: objective N stands outside the play bounds` for any zone anchor (`planShapeAnchorMm`) or objective outside the (inclusive) rectangle. Copy `bounds_style` verbatim.
- `transformMapOrientation`: apply `flip_x` (x → −x) and `rotatePointQuarterTurns` to the two corners `(min_x, min_y)`, `(max_x, max_y)`, then re-normalise with `std::minmax`. A full-extent rectangle stays the full extent after an odd turn count because `width_m/depth_m` swap in the same function.
- `serializeManifest`/`exportMap`: emit `"play_bounds"` only when `play_bounds` is set or `bounds_style != BoundsStyle{}`, and inside it only the keys that differ from the defaults (mirrors `layerStyleToJson`).

### Sim (physics:sim)

`physics_world.cpp` "Map edges are solid walls" block: replace the four `half_*` comparisons with `PlayBoundsMm const bounds = effectivePlayBounds(map);` and `bounds.min_x_mm * mm` etc. Nothing else changes: same `resolveWallImpact` normals, vertical motion untouched, position clamped exactly onto the plane. Purity: `effectivePlayBounds` is a pure read of `map`. `projectile.cpp` is **not** touched. `jet_clearance`, `attach_grip`, regions: untouched (the bounds are not a face).

### Spawn (server)

`selectSpawn`: the request clamp and the no-zone legality lambda use `effectivePlayBounds(map)` (inclusive). `spawnPickRefusal`: check bounds **first** — a point outside `effectivePlayBounds` returns `k_outside_bounds` before the zone and reservation checks (bake guarantees every zone anchor is inside, so a zone pick is reachable). `SpawnPickRefusal` gains `k_outside_bounds` (world/spawn_zone.hpp). `ui/join_prompt.hpp` `spawnPickPromptFor` gains the case: title `"OUTSIDE THE PLAY AREA"`, body `k_spawn_bounds_refusal_text = "Pick a point inside the yellow boundary."`, same `JoinPrompt` shape/tone as `k_outside_zone`. Bots (`app/session.cpp spawnBots`) go through `selectSpawn` and need no change.

### Render tuning leaf: `src/unbound/render/bounds_grid_tuning.hpp` (`:bounds_grid_tuning`, header-only, no deps, namespace `unbound::render`)

Shared by both backends and the shader's host side:
```
k_bounds_fade_start_mm   = 20000.0   // draft: "fading in at like 20m"
k_bounds_fade_full_mm    = 10000.0   // draft: "fully solid ... at like 10m"
k_bounds_line_width_px   = 1.25f     // = structure.frag's k_grid_line_width_px
k_bounds_glow_width_px   = 5.0f      // engineering choice: the "glowing" halo half-width
k_bounds_glow_strength   = 0.35f     // engineering choice: halo alpha relative to the line
k_bounds_overview_alpha  = 0.6f      // engineering choice: unfaded strength on the map-select camera
k_bounds_wall_below_mm   = 10000.0   // engineering choice: face bottom = heightRangeMm.min - this
k_bounds_wall_above_mm   = 500000.0  // engineering choice: face top = heightRangeMm.max + this
k_bounds_wall_inset_mm   = 20.0      // engineering choice: faces sit this far inside the plane so a structure face ending exactly on the extent never z-fights them
k_bounds_2d_tick_mm      = 400.0     // engineering choice: 2D side-view tick half-length
```
plus the pure `boundsGridFade` below, which the 2D backend uses and the tester pins.

### 3D pass

- `src/unbound/render/bounds_grid_mesh.{hpp,cpp}` (`:bounds_grid_mesh`, deps `:terrain_mesh`, `//src/unbound/world`; pure, gtest-able): `buildBoundsGridMesh(bounds, z_min_mm, z_max_mm)` — four quads in `TerrainVertex` layout on exactly the rectangle it is given; the inset is the renderer's choice (it passes `insetBounds(effectivePlayBounds(map), k_bounds_wall_inset_mm)`). Normals point **into** the play area (`+x` for the `min_x` face, etc.). 16 vertices, 24 indices, CCW seen from the inward normal.
- `src/unbound/render/shaders/bounds_grid.frag` (+ `.spv`, `glsl_shader(name = "bounds_grid_frag")`), vertex shader = `terrain.vert` (world-space vertices, `v_world_pos`/`v_normal` out). Fragment uniforms (set 3, binding 0), three vec4:
  ```
  vec4 focus_pos_mm;   // xyz: fade centre (ego / follow / camera); w: overview flag (>0.5 on)
  vec4 color;          // straight rgba; a = line strength
  vec4 params;         // x grid_spacing_mm, y fade_start_mm, z fade_full_mm, w unused
  ```
  Logic: tangent coords = `abs(v_normal.x) > 0.5 ? (y, z) : (x, z)`; `line = max(lineMask(t0), lineMask(t1))` with `lineMask` copied from `structure.frag` (fwidth AA, `k_bounds_line_width_px`); `glow = max(lineMask_wide(t0), lineMask_wide(t1)) * k_bounds_glow_strength` with the wide mask at `k_bounds_glow_width_px`; `near = overview ? k_bounds_overview_alpha : 1 - smoothstep(fade_full, fade_start, length(v_world_pos - focus))`; `out = vec4(color.rgb, color.a * near * min(1, line + glow * near))`. No fog (it is an overlay), no lighting. Where a shader constant is a `k_` value above, it is written as a literal in the shader with a comment naming the host constant (the shader cannot include the header); the host packer pushes spacing and fades so those two are single-sourced.
- `src/unbound/render/bounds_grid_renderer.{hpp,cpp}` (`:bounds_grid_renderer`, deps `:bounds_grid_frag`, `:bounds_grid_mesh`, `:bounds_grid_tuning`, `:terrain_mesh`, `:terrain_vert`, `//src/unbound/world`, `//third_party/sdl3`): owns pipeline + buffers; pipeline: `terrain.vert` vertex layout, cull `NONE`, depth test on with the renderer's LESS compare, **depth write off**, straight-alpha blend as `entity_renderer.cpp` L264–276. Draw at construction-uploaded geometry; `render()` pushes the vertex MVP and the fragment block.
- `renderer3d_impl.cpp`: `m_bounds_grid.emplace(device, color_fmt, k_depth_format, map)` next to the other passes; in `drawWorld`'s `renderFrame` lambda draw it **after** `m_entity->render` (translucent, over the opaque world; occluded correctly by the depth test). Focus: `s.ego_has_body ? ego_pos : (s.follow_state has a body per today's spectator rule ? toRenderVec3(s.follow_state.position) : cam.position)`; overview flag = `map_select`.

### 2D pass (renderer.cpp)

- New static helper `boundsSliceCrossings(slice, bounds) -> std::array<std::optional<double>, 2>`: the entry and exit slice coordinates of the slice line through the rectangle, by the same slab clip as `sliceVisibleRange` (an axis with `|dir| < 1e-12` contributes no constraint; if the line misses the rectangle both are nullopt).
- Side view, drawn right after `drawGround` and before structures: for each crossing `s_c`, alpha = `bounds_style.color.a * boundsGridFade(|s_c - s_focus|)` where `s_focus = sliceCoordinate(slice, ego.x, ego.y)` when the ego has a body, else the camera's centre `s`; skip when alpha ≤ 0.01. Draw a vertical line `worldToScreen(camera, s_c, z)` from the window top to bottom, and horizontal ticks of half-length `k_bounds_2d_tick_mm` at every multiple of `grid_spacing_mm` in z between the visible z range. Colour = `bounds_style.color` × alpha.
- `drawBirdsEyeView`: after the extent rectangle, stroke the `effectivePlayBounds` rectangle in `bounds_style.color` (full alpha, 1 px). The overview camera still frames the extent.

### Threads, net, config

Bounds are map data; both host and clients load the same `.fpsmap`; no wire change, no config key, no binding (KEYS.md unaffected). Render reads `snapshot`/`FrameScene` only.

### Dependency edges (add to `scripts/dependency_rules.txt`)

`render:backend_3d -> render:bounds_grid_renderer`; `render:bounds_grid_renderer -> render:bounds_grid_frag | render:bounds_grid_mesh | render:bounds_grid_tuning | render:terrain_mesh | render:terrain_vert | world`; `render:bounds_grid_mesh -> render:terrain_mesh | world`; `render:backend_2d -> render:bounds_grid_tuning`; `render:common -> render:bounds_grid_mesh | render:bounds_grid_tuning` (if `:common` aggregates the mesh builders as it does `spawn_zone_mesh`). No new package edge; `world` stays core-only.

### Public API sketch

```cpp
// src/unbound/world/play_bounds.hpp  (namespace unbound)

/// \brief The axis-aligned play area in world millimetres: a suit's body centre is confined to
///   [min_x_mm, max_x_mm] x [min_y_mm, max_y_mm]; projectiles ignore it.
/// \detail World (0, 0) is the map's horizontal centre, as everywhere in GameMap. A well-formed
///   value has min < max on both axes (bake enforces it); nothing here checks it.
struct PlayBoundsMm {
    double min_x_mm = 0.0;
    double max_x_mm = 0.0;
    double min_y_mm = 0.0;
    double max_y_mm = 0.0;
    [[nodiscard]] constexpr bool operator==(PlayBoundsMm const&) const = default;
};

/// \brief How the play-area boundary is drawn: the grid line colour (alpha = line strength) and
///   the line spacing on the vertical faces, both on the x/y tangent and on z.
/// \detail Defaults are the developer's request: bright yellow (1, 0.85, 0, 1) at 1 m. Read by
///   render only; the sim never sees it.
struct BoundsStyle {
    LayerRgba color{1.0f, 0.85f, 0.0f, 1.0f};
    double grid_spacing_mm = 1000.0;
    [[nodiscard]] constexpr bool operator==(BoundsStyle const&) const = default;
};

/// \brief True when (x, y) lies inside `bounds`, edges inclusive.
[[nodiscard]] constexpr bool boundsContain(PlayBoundsMm const& bounds, double x_mm, double y_mm);

// src/unbound/world/map_data.hpp  (GameMap additions + one function)

struct GameMap {
    ...
    std::optional<PlayBoundsMm> play_bounds;  // absent = the whole extent (effectivePlayBounds)
    BoundsStyle bounds_style;
    ...
};

/// \brief The rectangle suits are confined to: `map.play_bounds` when set, else the map's own
///   extent `[-width_m*500, +width_m*500] x [-depth_m*500, +depth_m*500]` (mm).
/// \detail Pure. A map with width_m == depth_m == 0 (a bare default GameMap) yields the
///   degenerate {0, 0, 0, 0}; callers that step such a map already clamp every body to the origin
///   today, so nothing new happens.
[[nodiscard]] PlayBoundsMm effectivePlayBounds(GameMap const& map);

// src/unbound/world/spawn_zone.hpp

enum class SpawnPickRefusal : std::uint8_t { k_none, k_outside_zone, k_reserved_nearby, k_outside_bounds };

// src/unbound/server/spawn_select.hpp  (Doxygen deltas only; signatures unchanged)

/// selectSpawn: "... the request clamped to the map extent ..." becomes "clamped to
///   effectivePlayBounds(map)"; the no-zone legal region is likewise the play bounds (inclusive).
/// spawnPickRefusal: "\detail Bounds first: a point outside effectivePlayBounds(map) (edges
///   inclusive) is k_outside_bounds regardless of zones or reservations; then zone; then
///   reservation; else k_none."

// src/unbound/ui/join_prompt.hpp

/// spawnPickPromptFor gains `k_outside_bounds` -> JoinPrompt{true, 3, "OUTSIDE THE PLAY AREA", "",
///   k_spawn_bounds_refusal_text, "", "", JoinPromptTone::k_step}.
inline constexpr char const* k_spawn_bounds_refusal_text = "Pick a point inside the yellow boundary.";

// src/unbound/world/map_compile_lib.hpp

struct ManifestSpec { ...; std::optional<PlayBoundsMm> play_bounds; BoundsStyle bounds_style; };
/// parseManifest \detail addition: an optional top-level "play_bounds" object with optional
///   keys `x_mm`/`y_mm` (each `[min, max]`, two numbers, min < max — `manifest.play_bounds.x_mm:
///   expected [min, max] with min < max`; given together or not at all —
///   `manifest.play_bounds: x_mm and y_mm must be given together`), `color` (parseLayerRgba
///   rules, `manifest.play_bounds.color: ...`) and `grid_spacing_mm` (`> 0`, else
///   `manifest.play_bounds.grid_spacing_mm must be > 0`). Absent object: play_bounds nullopt,
///   default style.
/// bakeMap \detail addition: a set play_bounds must lie within the (mirror-expanded) extent,
///   inclusive (`bake: play_bounds lies outside the map extent`), and every spawn-zone anchor
///   (planShapeAnchorMm) and objective must lie inside it (`bake: spawn_zone N has its anchor
///   outside the play bounds`, `bake: objective N stands outside the play bounds`). Checked
///   before transformMapOrientation, in the authored frame.
/// transformMapOrientation \detail addition: play_bounds (when set) is transformed as its two
///   corners (min, min) and (max, max) — flip negates x, then rotatePointQuarterTurns — and
///   re-normalised to min/max per axis; bounds_style is untouched.
/// serializeManifest/exportMap: "play_bounds" is emitted only when play_bounds is set or
///   bounds_style differs from BoundsStyle{}, and only the non-default keys within it.

// src/unbound/render/bounds_grid_tuning.hpp  (namespace unbound::render)

/// \brief Distance fade of the boundary grid: 1 at or inside `k_bounds_fade_full_mm`, 0 at or
///   beyond `k_bounds_fade_start_mm`, smoothstep between (the exact curve the shader applies, so
///   the 2D side view and the 3D faces agree).
/// \pre `distance_mm >= 0`; a negative distance is treated as 0.
[[nodiscard]] constexpr float boundsGridFade(double distance_mm);

// src/unbound/render/bounds_grid_mesh.hpp  (namespace unbound::render3d)

/// \brief The four vertical faces of a play-area rectangle as drawable geometry (TerrainVertex
///   layout, triangle list).
struct BoundsGridMesh {
    std::vector<TerrainVertex> vertices;    // 16: 4 per face
    std::vector<std::uint32_t> indices;     // 24: 2 triangles per face
};

/// \brief Builds the four faces of `bounds` spanning z in [z_min_mm, z_max_mm].
/// \detail Face order: min_x, max_x, min_y, max_y. Each face's four vertices carry that face's
///   inward unit normal (+x, -x, +y, -y respectively); triangles wind CCW seen from inside the
///   play area. Vertex positions are exactly the rectangle's plane coordinates — no inset here
///   (the renderer shrinks the rectangle it passes by k_bounds_wall_inset_mm).
/// \pre `bounds.min_x_mm < bounds.max_x_mm`, `bounds.min_y_mm < bounds.max_y_mm`,
///   `z_min_mm < z_max_mm`; violated -> std::invalid_argument.
[[nodiscard]] BoundsGridMesh buildBoundsGridMesh(PlayBoundsMm const& bounds, double z_min_mm,
                                                 double z_max_mm);

/// \brief `bounds` shrunk by `inset_mm` on every side.
/// \pre `inset_mm >= 0` and less than half the rectangle's smaller side; violated ->
///   std::invalid_argument.
[[nodiscard]] PlayBoundsMm insetBounds(PlayBoundsMm const& bounds, double inset_mm);

// src/unbound/render/bounds_grid_renderer.hpp  (namespace unbound::render3d)

/// \brief The boundary-grid fragment uniform block, std140-trivial (three vec4, 48 bytes): the
///   fade focus xyz plus the overview flag in w, the style colour, then
///   {grid_spacing_mm, fade_start_mm, fade_full_mm, 0}.
struct BoundsGridFragUniforms {
    float focus_pos_mm[4];
    float color[4];
    float params[4];
};
static_assert(sizeof(BoundsGridFragUniforms) == 48);

/// \brief Packs the block: focus = {x, y, z, overview ? 1 : 0}, colour copied r, g, b, a,
///   params = {style.grid_spacing_mm, k_bounds_fade_start_mm, k_bounds_fade_full_mm, 0}.
/// \detail Pure; the only place the host-side order is decided, so a gtest pins it against the
///   GLSL declaration without a GPU.
[[nodiscard]] BoundsGridFragUniforms makeBoundsGridFragUniforms(float focus_x_mm, float focus_y_mm,
                                                                float focus_z_mm, bool overview,
                                                                BoundsStyle const& style);

class BoundsGridRenderer {
   public:
    /// \brief Builds the four faces of insetBounds(effectivePlayBounds(map), k_bounds_wall_inset_mm)
    ///   from heightRangeMm(map).min - k_bounds_wall_below_mm to .max + k_bounds_wall_above_mm,
    ///   uploads them, and creates the translucent pipeline (terrain.vert + bounds_grid.frag,
    ///   cull none, depth test on, depth write off, straight-alpha blend) matching
    ///   `color_format`/`depth_format`.
    /// \pre `device` must outlive this renderer.
    /// \throws std::runtime_error on any GPU-object creation failure.
    BoundsGridRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                       SDL_GPUTextureFormat depth_format, GameMap const& map);
    ~BoundsGridRenderer();
    // non-copyable, non-movable like the other passes

    /// \brief Records the four-face draw into `pass`.
    /// \pre `pass` is already begun with a depth target; call after every opaque pass.
    /// \detail `mvp` is 16 floats, column-major (projection * view). `focus_*_mm` is the point the
    ///   fade is measured from (the ego, else the followed agent, else the camera). `overview`
    ///   replaces the distance fade with the constant k_bounds_overview_alpha (map-select camera).
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                float focus_x_mm, float focus_y_mm, float focus_z_mm, bool overview);
};
```

## Acceptance criteria

- `GameMap` has `std::optional<PlayBoundsMm> play_bounds` and `BoundsStyle bounds_style`; `effectivePlayBounds` returns the extent when absent; `.fpsmap` round-trips both; the layout comment in `map_data.cpp` is updated.
- `parseManifest` accepts the `play_bounds` object as specified and rejects each malformed form with the quoted message; `bakeMap` rejects bounds outside the extent and zone anchors/objectives outside the bounds; `transformMapOrientation` transforms the rectangle; `exportMap → compileMap` round-trips a map with inset bounds and a custom style bit-for-bit on those fields.
- `stepWorld` confines a body to `effectivePlayBounds(map)` with the existing `resolveWallImpact` behaviour and leaves z untouched; with `play_bounds` absent, `replay_test` and every existing physics test pass unchanged.
- `stepProjectile` is untouched: a round crosses an inset bound and is still clamped at the map extent.
- `selectSpawn` clamps to the bounds and never returns a point outside them; `spawnPickRefusal` returns `k_outside_bounds` first; the join prompt has a title/body for it.
- The 3D backend draws the four faces through `BoundsGridRenderer` after the entity pass; `makeBoundsGridFragUniforms` is pinned by a test; `bounds_grid.frag` + `.spv` are checked in and `tools/shaders/recompile.sh` reproduces the `.spv`.
- The 2D side view draws the crossing line(s) with `boundsGridFade`; the bird's-eye view strokes the rectangle.
- `scripts/dependency-graph.sh --check` passes with the new rules; `bazel test //...` green; all `maps/*_source` manifests untouched; `bazel build //maps:all` succeeds.
- No new `k_` number without a source comment naming this plan or the draft; no inline comments (GUIDELINES).

## Test contract

Do **not** test: the tuning values themselves (20 m/10 m/colour/spacing/wall margins), the shader's pixels, `BoundsGridRenderer` (needs a GPU; the scene viewer covers it), internal packing beyond the field order the API promises.

- `boundsContain(bounds, x, y)` (world, `map_data_test.cc` or a new `play_bounds_test.cc` under `:world`): inside → true; each edge exactly → true; just outside on each of the four sides → false.
- `effectivePlayBounds(map)`: absent bounds on a 100 m × 40 m map → `{-50000, 50000, -20000, 20000}`; set bounds → returned verbatim; default `GameMap{}` → all zeros.
- `.fpsmap` round trip (`map_data_test.cc`, model `RoundTripPreservesPerLayerStyle`): absent bounds + default style → absent + default after `saveMap`/`loadMap`; set bounds + non-default style → equal.
- `parseManifest` (`map_compile_test.cc`): (a) no `play_bounds` → nullopt + default style; (b) full object → all four fields; (c) `x_mm` only → the "given together" error; (d) `x_mm: [5, 5]` and `[5, 1]` → the "min < max" error; (e) `x_mm: [1, 2, 3]` → the "expected [min, max]" error; (f) `color: [2, 0, 0, 0]` → the colour error; (g) `grid_spacing_mm: 0` → its error; (h) only `color` → nullopt bounds, style colour set.
- `bakeMap`: bounds one mm beyond the extent → error; bounds exactly on the extent → ok; a zone whose anchor is outside inset bounds → error naming the zone index; an objective outside → error naming it; `mirror: "e"` with bounds authored inside the *expanded* extent → ok (proves the check runs after expansion).
- `transformMapOrientation`: bounds `{-10000, 20000, -5000, 5000}`, `flip_x` → `{-20000, 10000, -5000, 5000}`; one quarter turn → `{-5000, 5000, -10000, 20000}`; full-extent bounds on a non-square map after one turn equal the new full extent.
- `serializeManifest`/`exportMap` → `parseManifest`/`compileMap`: a map with inset bounds and custom style round-trips; a default map's manifest text contains no `play_bounds` key.
- `stepWorld` (`physics_world_test.cc`, using the existing flat-map helpers): map 200 m × 200 m with `play_bounds = {-20000, 20000, -20000, 20000}`; a body at x = 19 900 mm moving +x at 20 m/s ends the tick at x = 20 000 exactly, velocity.x = 0 (`resolveWallImpact` normal), velocity.z unchanged, y unchanged; the mirrored case at min_x; the same body with `play_bounds` absent passes x = 20 000 freely and is stopped at 100 000. Clamped (2D) session: the slice along x, the same expectations.
- `stepProjectile` (`projectile_test.cc`): the same inset map; a non-bouncing round fired +x from x = 19 000 at 100 m/s is at x ≈ 20 000 + after one tick with no `hit_something`/despawn; keeps flying until the extent clamp at 100 000 − radius sets its despawn as today.
- `selectSpawn` (`spawn_select_test.cc`): request at x = 90 000 on the inset map, no zones → returns x = 20 000 (the bound), not 90 000; with a reservation exactly there, the relocated point still satisfies `boundsContain`.
- `spawnPickRefusal`: point outside bounds but inside a team zone whose anchor is inside → `k_outside_bounds`; point inside bounds outside every zone → `k_outside_zone` (order pinned); `spawnPickAllowed` false for both.
- `spawnPickPromptFor(stage, has_teams, k_outside_bounds)` (`ui/join_prompt_test`): `is_prompt`, step 3, title `"OUTSIDE THE PLAY AREA"`, body `k_spawn_bounds_refusal_text`.
- `boundsGridFade` (`bounds_grid_tuning_test`): 0 mm → 1; `k_bounds_fade_full_mm` → 1; `k_bounds_fade_start_mm` → 0; beyond → 0; the midpoint → strictly between 0 and 1; monotone non-increasing over a sampled sweep; negative input → 1.
- `buildBoundsGridMesh` (`bounds_grid_mesh_test`): 16 vertices / 24 indices; every vertex x ∈ {min_x, max_x} or y ∈ {min_y, max_y}; z ∈ {z_min, z_max}; face i's normals are the documented inward axis; each triangle's geometric normal (cross of its first two edges) has positive dot with its stored normal; every index < 16; precondition violations (min ≥ max on either axis, z_min ≥ z_max) throw `std::invalid_argument`.
- `insetBounds`: `{0, 100, 0, 50}` inset 10 → `{10, 90, 10, 40}`; inset 0 → unchanged; inset 25 (half the smaller side) → throws; negative → throws.
- `makeBoundsGridFragUniforms` (`bounds_grid_renderer_test`, no GPU, model `terrain_renderer_test.cc`): focus and overview flag land in `focus_pos_mm[0..3]`; colour r,g,b,a in order; `params = {spacing, k_bounds_fade_start_mm, k_bounds_fade_full_mm, 0}`; the static_assert on 48 bytes.
- Smoke (`server/game_host_test` or `net_session_test`, whichever already hosts a full map): host on a flat map with inset bounds, drive a client's input +x for 3 s, assert the authoritative snapshot's x never exceeds `max_x_mm` and z is unaffected; fire once toward the bound and assert the projectile's x exceeds `max_x_mm` on a later snapshot.

## Playtest steps

1. **Default edge grid, 3D.** `./play` on `rolling_hills_1600x1600`, `render_mode = 3d`, third person. Ski toward any map edge. Correct: nothing visible until ~20 m from the edge, then a yellow 1 m grid fades in on a vertical wall and is fully bright with a soft halo by ~10 m; you stop *at* the wall and can slide along it; jetting up it keeps it in view. Wrong: grid visible from spawn (fade not applied), grid appears offset from where you stop (inset or plane mismatch), flicker along a structure face at the edge (z-fight, raise `k_bounds_wall_inset_mm`). Over-corrected: the grid pops in hard at 20 m instead of fading.
2. **Projectiles pass.** Same spot, fire the disc launcher into the wall from 5 m. Correct: the round passes through and explodes on the far terrain (or nowhere if the terrain is lower there); no impact flash on the grid. Wrong: the round detonates on the wall.
3. **Inset bounds.** Temporarily add to a *local copy* of `maps/testbed_source/testbed.json`: `"play_bounds": { "x_mm": [-20000, 20000], "y_mm": [-20000, 20000] }`, rebuild maps. Correct: the terrain beyond ±20 m is still drawn and shaded normally; you cannot cross ±20 m; the map-select screen shows the yellow rectangle inside the terrain and refuses a click outside it with "OUTSIDE THE PLAY AREA". Revert the manifest afterwards.
4. **Styled.** Same local copy, add `"color": [0.2, 0.9, 1.0, 0.8], "grid_spacing_mm": 2000`. Correct: cyan 2 m grid. Wrong: still yellow (style not reaching the renderer).
5. **2D slice view.** `render_mode = 2d`, side view along x: ski toward the edge. Correct: a vertical yellow line with 1 m ticks fades in at the crossing; you stop at it. Bird's-eye/map select shows the yellow rectangle.
6. **Spectator / no body.** Spectate a bot near the edge: the grid fades relative to the followed bot, not the camera.
7. **Coder's own check before hand-off** (not a contract): `tools/scene_viewer` on `--map tutorial` (lateral edges at y = ±40 m) with `move l` held ~6 s then a screenshot at that time, `--camera third`: the grid must be visible on the left and absent in the first frame.

## Sequencing

Each step leaves `bazel build //... && bazel test //...` green.

1. `world/play_bounds.hpp` (types + `boundsContain`); add to `:world` hdrs; `GameMap` fields; `effectivePlayBounds` in `map_data.{hpp,cpp}`; `.fpsmap` write/read + layout comment; `map_data_test` cases. (`bazel build //maps:all` rebuilds every map automatically.)
2. `SpawnPickRefusal::k_outside_bounds` + `join_prompt.hpp` case + `join_prompt_test`.
3. `map_compile_lib`: `ManifestSpec` fields, `parseManifest`, `bakeMap` validation, `transformMapOrientation`, `serializeManifest`/`exportMap`; `map_compile_test` cases.
4. `physics_world.cpp` clamp → `effectivePlayBounds`; `physics_world_test` + `projectile_test` cases (projectile test only pins that nothing changed).
5. `spawn_select.cpp` clamp/legality/refusal; `spawn_select_test` cases.
6. `render/bounds_grid_tuning.hpp` + test; `render/bounds_grid_mesh.{hpp,cpp}` + test; BUILD targets; dependency rules; `scripts/dependency-graph.sh --check`.
7. `render/shaders/bounds_grid.frag`, run `tools/shaders/recompile.sh`, check in the `.spv`; `glsl_shader` target; `bounds_grid_renderer.{hpp,cpp}` + uniform-packer test; wire into `renderer3d_impl.cpp`.
8. 2D backend: crossings helper + side-view line + bird's-eye rectangle in `renderer.cpp`.
9. Smoke test (host + client), scene-viewer screenshot for the reviewer/art-critic, PLAYTEST hand-off.

Steps 1–5 touch `world`, `physics`, `server`, `ui` and can run in parallel with a render-only plan; steps 6–8 touch `render/` and `renderer3d_impl.cpp`/`renderer.cpp` and must not run in parallel with PLAN-visual-fidelity-weapons-arm's render commits (same files). Nothing here touches `app/`: `main.cpp` reaches `SpawnPickRefusal` only through `spawnPickPromptFor`; still verify no exhaustive `switch` elsewhere needs the new enumerator (`grep -rn "SpawnPickRefusal::" src/unbound`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (draft, an existing shader constant, or a named engineering choice).
- [x] No new dependency edge violates MAP.md; no include cycle (`play_bounds.hpp` is a leaf; `map_data.hpp` includes it; render targets follow the `spawn_zone_*` pattern).
- [x] Simulation invariants hold: `stepWorld` reads only `map` (pure), state stays fixed-point, time untouched; projectiles unchanged.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not checked by the planner: that `render:common` really aggregates the mesh builders (the coder mirrors whatever `spawn_zone_mesh` does in `BUILD.bazel` and `dependency_rules.txt`); that `follow_state` carries a usable position for a spectated agent (if not, fall back to the camera); the exact 2D `drawFrame` call site of `drawGround` (grep found only the definition — the coder inserts the bounds draw immediately after that call).
