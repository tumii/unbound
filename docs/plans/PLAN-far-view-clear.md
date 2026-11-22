# PLAN-far-view-clear: far views without distance fog, map select without sky and with a readable field ring

Status: ready
Pair: normal
Backlog source: none; the draft is the three issues `docs/issues/low-26-11-22-14-far-view-distance-fog.md`, `docs/issues/low-26-11-22-15-lit-overview-terrain-faceting.md`, `docs/issues/nit-26-11-22-16-stars-over-ui-panels.md`, plus the developer's word "we want a clear overview, without distance fog as special case".
Concept sources: none (render defects; `guidance/unbound - spectating.csv` row `overview` only names the view, no look).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The death zoom-out, the spectator top view and high free cameras read as bright as the map-select overview. Today the gameplay distance fog darkens them toward near-black. The map-select screen stops drawing sky stars through its panels, and the play-field ring around the map becomes a steady, deliberate border instead of a broken sub-pixel purple line. Issue 15 (diamond facets) is closed as the authored terrain's own relief: the probe shows it in the map data, not in the renderer.

## Scope

- In:
  - Distance fog weighted by camera height: full fog up to 100 m above the map's highest terrain, none from 300 m above it, smoothstep between; none in map select. The rule is the same for every camera, applied in `terrain.frag` and `structure.frag`.
  - Map select (3D) draws neither the skybox nor the star field.
  - The map-select bounds overview ring is at least 2 screen pixels wide at the whole-map fit zoom, on every map.
  - A scene script that shoots the affected views for the art critic.
  - Close issues 26-11-22-14, 26-11-22-15 and 26-11-22-16 (delete the three files; none has a code link).
- Out (non-goals, follow-ups):
  - Fog colour following the sky (ISSUE 26-11-18-16): the fog colour and density stay as they are.
  - The veil seam past the map edge (ISSUE 26-11-01-01): without stars the seam remains, between the veil and the clear colour.
  - Smoothing classic T1 heightmaps in the maps pipeline. It would remove the diamond-square creases, but it changes the playing surface (physics normals and heights). Left to the developer as a backlog idea.
  - The 2D backend: no stars and no 3D ring there; untouched.
  - Rebuilding the ring when the window size changes after construction.

## Current state

- Fog: `src/unbound/render/shaders/terrain.frag` lines 96-100 (`k_fog_color` (20,20,30)/255, `k_fog_density_per_mm` 1.2e-6) and lines 318-325: `if (!overview) { fog = exp(-k * dist); color = mix(k_fog_color, lit, fog) + emissive * fog; }` with `overview = u.camera_pos_mm.w > 0.5` (line 243). `overview` is used for nothing else in that shader. `structure.frag` is the same: lines 103-105, 225 and 294-302; there too `overview` gates only the fog.
- Packers: `render3d::makeTerrainFragUniforms` (`terrain_renderer.hpp:138-155`, `.cpp:63-71`) writes `camera_pos_mm[3] = overview ? 1 : 0`; `render3d::makeStructureFragUniforms` (`structure_renderer.hpp:52-69`, `.cpp:64-73`) does the same. Both receive `HeightRangeMm range` = `heightRangeMm(map)` (`terrain_mesh.hpp:196-206`, max over every layer), built in each renderer's constructor (`terrain_renderer.cpp:107`, `structure_renderer.cpp:118`), so both see the same `range.max_mm`. Existing tests pin the flag: `terrain_renderer_test.cc:133-143` and `structure_renderer_test.cc` around line 26 (`OverviewFlagLandsInCameraPosW`: on 1, off 0).
- Cameras: `renderer3d_impl.cpp:581-590`. `map_select = !playing` picks the orthographic `m_map_camera`; the death zoom and the spectator top view go through `camera_override`, a perspective camera. Their end pose is `ui::topViewPose` (`ui/spectator_camera.hpp:283-292`): height H above `max_terrain_mm` with H = 1.05 × max((w/2)/tan(hfov/2), (d/2)/tan(vfov/2)). The default `fov_deg` is 90 (`config/game_config.hpp:155`, horizontal), so at 16:9 tan(hfov/2) = 1 and tan(vfov/2) = 0.5625.
- Sky in map select: `renderer3d_impl.cpp:2124-2129` draws the skybox (`render::drawsSkybox`) and the stars (`starLevel > 0`) for every camera. The star vertex shader puts stars at camera + dir × 2.4 km (`shaders/star.vert`). Under the orthographic top-down camera, the stars near the horizon land on screen at the right, where the funnel panels are. ImGui draws after the composite (`gpu_context.hpp` renderFrame), so the stars show through the translucent panel and button fills: dots inside "CORE" and the scoreboard in `generated/probe/overview-dark-1/katabatic_t2_mapselect/0.png`.
- Purple edge: `BoundsGridRenderer` (`bounds_grid_renderer.hpp:56-80`, `.cpp:85-99`) builds the flat overview ring with `buildBoundsRingMesh(inset, range.max_mm + k_bounds_overview_ring_height_mm, k_bounds_overview_ring_width_mm)`, which is 1000 mm wide (`bounds_grid_tuning.hpp:54`), drawn only in map select. The default `BoundsStyle::color` is {0.62, 0.20, 0.95, 1} (`world/play_bounds.hpp:42`), which is purple. The map-select fit is several metres per pixel (katabatic_t2's 1624 m × 1512 m map spans about 410 px at 720p), so a 1 m ring is under a pixel and rasterizes as a broken line. Every map draws the ring: maps without `play_bounds` frame the map extent (`effectivePlayBounds`). The only construction site is `renderer3d_impl.cpp:369`. The fit camera `m_map_camera_fit` (`makeMapSelectCamera`, `view_cameras.hpp:154`) is initialised in the member-init list before the constructor body, and its `ortho_half_height_mm` gives the scale: px per mm = window_height / (2 × ortho_half_height_mm) (`view_cameras.cpp`, makeMapSelectCamera).
- Facets (issue 15), probe `far-view-1` (`generated/probe/far-view-1/`, BASE 5be5273d): a lambert image of `raindance_t1`'s baked normals under its sun (`baked_whole.png`, `baked_crop.png`) shows the diamond and diagonal-crease pattern, tiled across the map. A Catmull-Rom surface rebuilt from the authored 8 m samples (`catmull_whole.png`) shows the same pattern. Baked normals equal central differences of the baked heights within 0.015 lambert. Sanity lines passed: grid 985 × 1033 at 1 m (= (124-1)·8+1 by (130-1)·8+1, `--refine 8`), sun direction z 0.809 (= sin 54°). So the facets are the T1 heightmap's own relief: neither the mesh, the shader nor the refinement makes them. The probe could not render screenshots (no GPU in the prober's sandbox), so the far-camera "blocky patches" (the issue's shadow-aliasing guess) were not inspected on screen; the data image shows flat rectangular plateaus in the same places.
- Status: `docs/status/presentation.md` line 11 ("far views still darken by the gameplay distance fog (ISSUE 26-11-22-14)"); `docs/PLAYTEST.md` P-REN-121 steps 1 and 2 carry the "Known" notes for 14 and 15. Both docs belong to the orchestrator.

## Design

All changes are inside `src/unbound/render/` (plus one scene script). Dependency direction is unchanged. The one new edge is `terrain_renderer` and `structure_renderer` → the new header-only leaf `render:distance_fog`.

### Fog weight

- New leaf `src/unbound/render/distance_fog.hpp`, target `//src/unbound/render:distance_fog` (header-only, public, no deps), shaped like `line_fade.hpp`. It holds the two heights (the developer's decision) and `distanceFogWeight`.
- Packers: `camera_pos_mm[3] = overview ? 0.0f : distanceFogWeight(camera_z_mm - range.max_mm)` in both `makeTerrainFragUniforms` and `makeStructureFragUniforms`. No signature changes.
- Shaders (`terrain.frag`, `structure.frag`): delete the `overview` bool and the `if (!overview)`. The fog becomes
  `float fog = mix(1.0, clamp(exp(-k_fog_density_per_mm * dist), 0.0, 1.0), u.camera_pos_mm.w); color = mix(k_fog_color, lit, fog) + emissive * fog;`
  so weight 1 is today's gameplay fog bit for bit and weight 0 is today's overview look. Update the uniform-block comment (`w: distance fog weight in [0, 1], render/distance_fog.hpp`), the fog comment blocks (terrain.frag 96-100 and 318-319, structure.frag 35-37, 103 and 294-296) and the file header comment. Regenerate both `.spv` with `tools/shaders/recompile.sh`.
- The packer docs (`terrain_renderer.hpp:116-147`, `structure_renderer.hpp:34-63`) and the `render()` docs that say "`overview` selects the fog-free look" (`terrain_renderer.hpp:181`, `structure_renderer.hpp:113`) now describe the weight.
- Numbers: start 100 000 mm, end 300 000 mm above `heightRangeMm(map).max_mm` (developer decision). These are the top-view heights H above the map's top at 16:9 and 90° horizontal FOV (H = 1.05 × max(w/2, (d/2)/0.5625)), from the source manifests (width = (samples − 1) × cell):

  | map (public) | w × d (m) | H (m) | weight at the top view |
  |---|---|---|---|
  | slice_valley | 120 × 300 | 280 | 0.028 |
  | drop, cave | 400 × 400 | 373 | 0 |
  | skatepark | 536 × 664 | 620 | 0 |
  | t1_stonehenge | 736 × 736 | 687 | 0 |
  | every other public map | larger | > 687 | 0 |

  Internal maps (testbed, tilt_park, carve_slope: 60-80 m wide; pipe_park 200 m) keep partial or full fog at their top view. Their view distance is under 200 m, where fog already keeps ≥ 79 % (exp(−1.2e-6 × 200 000)).
- The death zoom glides from 4 m above the death point (`ui/death_zoom.hpp` `k_death_zoom_up_mm`) to the top view. The weight is continuous in camera z, so the fog clears without a step. Map select (weight 0) then matches the top-view end pose on every public map within the slice_valley margin above.

### Map select without sky

In `renderer3d_impl.cpp`'s scene lambda (lines 2124-2129), the skybox draws only when `!map_select && render::drawsSkybox(*m_map) && m_skybox`, and the stars only when `!map_select && star_level > 0.0f`. The pass still clears to `render::skyClearColor(*m_map)`, the background under the veil. Add a one-line comment: an orthographic top-down view has no sky; drawn stars land under the funnel panels.

### Readable field ring

- In `bounds_grid_tuning.hpp`: add `k_bounds_overview_ring_min_px = 2.0` (engineering choice, the developer's "~2 px") and `overviewRingWidthMm`. Keep `k_bounds_overview_ring_width_mm` as the floor.
- `BoundsGridRenderer`'s constructor gains a trailing `double overview_ring_width_mm`. The ring is built with `min(overview_ring_width_mm, limit)`, where limit is half the inset rectangle's smaller side or the inset circle's radius, so `buildBoundsRingMesh`'s precondition always holds.
- Call site (`renderer3d_impl.cpp:369`): pass `render::overviewRingWidthMm(m_map_camera_fit.ortho_half_height_mm, height)`, with the constructor's `height` argument.
- Zooming in (`applyMapView`) shrinks `ortho_half_height_mm`, so the ring grows on screen (2 × zoom px). That is intended.

### Public API sketch

```cpp
// src/unbound/render/distance_fog.hpp
namespace unbound::render {

/// \brief Camera height above the map's highest terrain (`heightRangeMm(map).max_mm`) up to which
///   the distance fog is at full weight, in millimetres.
inline constexpr float k_fog_clear_start_mm = 100000.0f;
/// \brief Camera height above the map's highest terrain from which there is no distance fog, in
///   millimetres.
inline constexpr float k_fog_clear_end_mm = 300000.0f;

/// \brief How much of the gameplay distance fog a camera `height_above_top_mm` above the map's
///   highest terrain gets: 1 is the full fog, 0 none. The written definition of the weight
///   `terrain.frag` and `structure.frag` read from `camera_pos_mm.w`.
/// \detail 1 for `height_above_top_mm <= k_fog_clear_start_mm` (negative values and NaN
///   included), 0 for `height_above_top_mm >= k_fog_clear_end_mm` (+infinity included), between
///   them `1 - t * t * (3 - 2 t)` with `t = (h - start) / (end - start)`: continuous and
///   non-increasing in the height, strictly between 0 and 1 inside the open interval. Pure,
///   constexpr.
[[nodiscard]] constexpr float distanceFogWeight(float height_above_top_mm);

}  // namespace unbound::render
```

```cpp
// src/unbound/render/terrain_renderer.hpp (doc change only; signature unchanged)
/// \brief Packs one layer's uniforms: `camera_pos_mm = {x, y, z, w}` with `w = 0` when `overview`,
///   else `w = distanceFogWeight(camera_z_mm - range.max_mm)` (render/distance_fog.hpp), the fog
///   weight terrain.frag scales its distance fog by; ... (rest of today's text unchanged: height
///   range, colours, overview zeroing grid and height-line alpha, light, shadow, fade).
[[nodiscard]] TerrainFragUniforms makeTerrainFragUniforms(float camera_x_mm, float camera_y_mm,
    float camera_z_mm, bool overview, HeightRangeMm range, LayerStyle const& style,
    render::SceneLight const& light, render::ShadowFragUniforms const& shadow);
```

```cpp
// src/unbound/render/structure_renderer.hpp (doc change only; signature unchanged)
/// \brief Packs one draw's uniforms: `camera_pos_mm = {x, y, z, w}` with `w = 0` when `overview`,
///   else `w = distanceFogWeight(camera_z_mm - range.max_mm)` (render/distance_fog.hpp), the fog
///   weight structure.frag scales its distance fog by; ... (rest of today's text unchanged).
[[nodiscard]] StructureFragUniforms makeStructureFragUniforms(float camera_x_mm,
    float camera_y_mm, float camera_z_mm, bool overview, HeightRangeMm const& range,
    StructureStyle const& style, render::SceneLight const& light,
    render::ShadowFragUniforms const& shadow);
```

```cpp
// src/unbound/render/bounds_grid_tuning.hpp (additions)
/// \brief The narrowest the map-select overview ring may be on screen at the whole-map fit zoom,
///   in screen pixels (engineering choice: a steady border, never a broken sub-pixel line).
inline constexpr double k_bounds_overview_ring_min_px = 2.0;

/// \brief The overview ring's width in world millimetres for a map-select camera whose ortho
///   half-height is `ortho_half_height_mm` on a viewport `viewport_height_px` tall:
///   `max(k_bounds_overview_ring_width_mm, k_bounds_overview_ring_min_px * 2 *
///   ortho_half_height_mm / viewport_height_px)`.
/// \pre `ortho_half_height_mm > 0`, `viewport_height_px > 0` (undefined otherwise).
/// \detail So the ring covers at least k_bounds_overview_ring_min_px pixels at that camera and is
///   never narrower than k_bounds_overview_ring_width_mm; non-decreasing in
///   `ortho_half_height_mm`, non-increasing in `viewport_height_px`. Pure, constexpr.
[[nodiscard]] constexpr double overviewRingWidthMm(double ortho_half_height_mm,
                                                   int viewport_height_px);
```

```cpp
// src/unbound/render/bounds_grid_renderer.hpp (constructor gains the last parameter)
/// \brief Builds both geometries of insetBounds(effectivePlayBounds(map), k_bounds_wall_inset_mm):
///   the tall in-game faces (as today) and the flat overview ring (buildBoundsRingMesh at
///   heightRangeMm(map).max + k_bounds_overview_ring_height_mm) `min(overview_ring_width_mm,
///   limit)` wide, where limit is half the inset rectangle's smaller side or the inset circle's
///   radius. Uploads them and creates the translucent pipeline (as today).
/// \pre `device` must outlive this renderer; `overview_ring_width_mm > 0`.
/// \throws std::runtime_error on any GPU-object creation failure.
BoundsGridRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                   SDL_GPUTextureFormat depth_format, GameMap const& map,
                   double overview_ring_width_mm);
```

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `render/distance_fog.hpp` (new) | `//src/unbound/render:distance_fog` | new; 2 direct users |
| `render/terrain_renderer.hpp` (doc only) | `:terrain_renderer` | 14 |
| `render/structure_renderer.hpp` (doc only) | `:structure_renderer` | 15 |
| `render/bounds_grid_tuning.hpp` | `:bounds_grid_tuning` | 21 |
| `render/bounds_grid_renderer.hpp` | `:bounds_grid_renderer` | 14 |
| `render/renderer3d_impl.cpp` | `:backend_3d` | 12 |

No header that most of the tree includes is touched (`render/sky.hpp`, 44 rdeps, stays unchanged). Size: about 15 files including the two `.spv` blobs and the scene script, one module (`render`) plus `tools/scene_viewer/scenes`, about 60-90 coder turns. It is slightly over the dozen-file guide, but every file is a small edit in one module subtree, so it is not split.

### Derived data

- `shaders/terrain.frag.spv` and `shaders/structure.frag.spv` are regenerated (`tools/shaders/recompile.sh`; `recompile.sh --check` passes afterwards).
- No map bake, wire format, snapshot version, kernel hash, hold table or layout changes; the simulation is untouched.
- Existing tests that pin `camera_pos_mm[3] == 0` for a non-overview packing (`terrain_renderer_test.cc:133-143`, `structure_renderer_test.cc` `OverviewFlagLandsInCameraPosW`) change meaning. The coder updates their non-overview expectation in the same step: camera z 0, range max 0 → weight 1.

## Acceptance criteria

1. `src/unbound/render/distance_fog.hpp` exists with `k_fog_clear_start_mm`, `k_fog_clear_end_mm` and `distanceFogWeight` as sketched, and `//src/unbound/render:distance_fog` is a header-only target with no deps.
2. `makeTerrainFragUniforms` and `makeStructureFragUniforms` write `camera_pos_mm[3] = 0` when `overview` and `distanceFogWeight(camera_z_mm - range.max_mm)` otherwise; signatures unchanged.
3. Neither `terrain.frag` nor `structure.frag` contains an `overview` variable. Each computes its fog survival as `mix(1.0, exp(...), u.camera_pos_mm.w)` and applies it to `lit` and `emissive` as today. Both `.spv` match their sources (`tools/shaders/recompile.sh --check` exits 0).
4. In `renderer3d_impl.cpp` the skybox and star draws are both skipped when `map_select`; the clear colour is unchanged.
5. `BoundsGridRenderer`'s constructor takes `overview_ring_width_mm`, builds the ring at `min(width, limit)` as documented, and its only call site passes `render::overviewRingWidthMm(m_map_camera_fit.ortho_half_height_mm, height)`.
6. `bounds_grid_tuning.hpp` has `k_bounds_overview_ring_min_px` and `overviewRingWidthMm` as sketched; `k_bounds_overview_ring_width_mm` is unchanged.
7. `tools/scene_viewer/scenes/far_view_a_overview.sh` exists and shoots, at `--at 300`: `katabatic_t2` map select at 1280x720 and 1920x1080, `katabatic_ta` and `drop` map select at 1280x720, `raindance_t1` map select at 1920x1080, and `raindance_t1` with `--camera free --camera-frame world --camera-at 0,-200000,400000 --look-at 0,0,0` at 1280x720. Its header comment states Correct, Wrong and Over-corrected as in the playtest step below.
8. `docs/issues/low-26-11-22-14-far-view-distance-fog.md`, `docs/issues/low-26-11-22-15-lit-overview-terrain-faceting.md` and `docs/issues/nit-26-11-22-16-stars-over-ui-panels.md` are deleted; no code links them (`grep -rn '26-11-22-1[456]' src tools` is empty).
9. Every public map's top view (16:9, 90° horizontal FOV) gets fog weight ≤ 0.03: true by the table in Design, since slice_valley at 280 m is the lowest. The reviewer checks it against `topViewPose`'s formula and the map extents. No code asserts it.
10. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `render::distanceFogWeight(h)`:
  - Classes: h ≤ start → exactly 1; h ≥ end → exactly 0; start < h < end → strictly between 0 and 1.
  - Boundaries (by the constants' names, not literals): h = `k_fog_clear_start_mm` → 1; start + 1 mm → < 1; `k_fog_clear_end_mm` − 1 mm → > 0; h = end → 0.
  - Special values: negative heights, −infinity and NaN → 1; +infinity → 0.
  - Relations: non-increasing across a sweep of the interval; continuous (the values at start ± 1 mm and end ± 1 mm differ from the plateau by less than 1e-3); the midpoint (start + end) / 2 → 0.5 within 1e-6 (smoothstep symmetry).
  - Usable in a `static_assert` (constexpr).
- `makeTerrainFragUniforms` / `makeStructureFragUniforms`, `camera_pos_mm[3]`:
  - `overview` true → 0 for camera z far below, at and far above `range.max_mm`.
  - `overview` false: camera z = `range.max_mm` → 1; camera z = `range.max_mm + k_fog_clear_end_mm` → 0; a z in between → equals `distanceFogWeight(z - range.max_mm)`.
  - The same z relative to two different ranges gives the weight of the height above each range's max (the packer subtracts `range.max_mm`, not `range.min_mm`).
  - The other fields stay as today's tests pin them.
- `render::overviewRingWidthMm(half, height)`:
  - Result ≥ `k_bounds_overview_ring_width_mm` always.
  - `result * height / (2 * half) >= k_bounds_overview_ring_min_px` always.
  - Equals `k_bounds_overview_ring_width_mm` when `k_bounds_overview_ring_min_px * 2 * half / height` is below it (a small half-height on a tall viewport).
  - Equals the pixel term when that term is above it.
  - Non-decreasing in `half`, non-increasing in `height`. Constexpr.
  - Preconditions (half ≤ 0, height ≤ 0) are undefined; do not test them.
- `BoundsGridRenderer`, the sky skip in `renderer3d_impl.cpp` and the shaders need a GPU and are not unit-tested. They are checked by the scene script and the playtest.
- Smoke: the scene script in criterion 7 run on a machine with a GPU. The art critic reads its PNGs: no stars in the map-select panels, a steady ring of at least 2 px, and the far `raindance_t1` view without the dark fog veil.
- Do not test: the fog density or colour, the exact smoothstep shape beyond the stated relations, `k_bounds_overview_ring_min_px`'s value, pixel colours of screenshots.

## Playtest steps

The orchestrator copies these as `P-REN-122` and removes the "Known" notes for ISSUE 26-11-22-14 and 26-11-22-15 from P-REN-121 steps 1 and 2.

P-REN-122 Clear far views and map select (1280x720 and 1920x1080, 3D; maps `raindance_t1`, `katabatic_t2`, `skatepark`, `katabatic_ta`, `drop`):
1. Die (`/kill`) with the kill cam on and watch the whole zoom-out. Correct: the view does not darken as it rises; at the top it reads as bright as the map-select overview, and the cut to map select shows no brightness step. Wrong: it darkens with height, or brightens in one jump. Over-corrected: while playing, jetting about 50 m above a hilltop, the far hills no longer fade into the dark fog.
2. Spectate and press the top view (Keypad 0); also free-fly up past about 300 m above the highest peak. Correct: as bright as map select; below about 100 m above the peaks, far terrain fades as in play.
3. Map select on `katabatic_t2` and `katabatic_ta` (the stars maps). Correct: no white dots inside any panel, button or the scoreboard; a plain background around the map. Wrong: dots in the panels.
4. Map select on `katabatic_t2` (rectangle along the map edge), `katabatic_ta` (play area inside the terrain) and `drop` (circle). Correct: a steady purple field outline about 2 px wide all round, at both resolutions. Wrong: a line on one edge only, gaps, or flicker when the window has focus. Over-corrected: a band wider than about 4 px at the whole-map zoom.
5. Play at ground level on `raindance_t1`. Correct: the far hills fade toward the dark fog exactly as before.

## Sequencing

1. Add `src/unbound/render/distance_fog.hpp` and its `cc_library` `distance_fog` (header-only, `visibility = ["//visibility:public"]`) in `src/unbound/render/BUILD.bazel` next to `line_fade`. Builds alone.
2. Do the fog switch in one commit: `terrain_renderer.cpp/.hpp` and `structure_renderer.cpp/.hpp` use `distanceFogWeight` (add `":distance_fog"` to both targets' deps); edit `terrain.frag` and `structure.frag`; run `tools/shaders/recompile.sh`; commit both `.spv`. Update the non-overview expectation of the two existing `OverviewFlagLandsInCameraPosW` tests (camera z 0, `HeightRangeMm{}` → 1) and rename them to say fog weight. The packers and the shaders must land together: an old shader would read a gameplay weight of 1 as "overview" and drop the fog.
3. In one commit, add `k_bounds_overview_ring_min_px` and `overviewRingWidthMm` to `bounds_grid_tuning.hpp`, add the `BoundsGridRenderer` constructor parameter with the clamp, and change its call site in `renderer3d_impl.cpp:369`.
4. Skip the skybox and stars in map select in `renderer3d_impl.cpp`.
5. Add `tools/scene_viewer/scenes/far_view_a_overview.sh` (pattern: `scene_light_a_maps.sh`; it only runs the built binary).
6. Delete the three issue files.

Steps 1-2 and 3-4 touch disjoint files except `renderer3d_impl.cpp` (steps 3 and 4). `PLAN-mesh-lod.md` and `PLAN-RUNWAY-visual-fidelity.md` also name `renderer3d_impl.cpp` or the terrain/structure shaders, so do not run this plan in parallel with either; any other plan is fine.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result: the facet cause (far-view-1, BASE 5be5273d, both sanity lines passed). The fog and ring numbers are derived from code formulas and manifest extents. Screenshots could not be taken (no GPU in the prober sandbox); see the hand-over.
- [x] Playtest and issue IDs are free or exist (P-REN-122 is next; the three issues exist); the scene shot time of 300 ms is a 10 ms multiple; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edits; one module.
- [x] Simulation invariants hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
