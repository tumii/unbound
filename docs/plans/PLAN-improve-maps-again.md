# PLAN-improve-maps-again: per-layer colours, classic bases, spawn boxes, north-vs-south

Status: ready
Backlog source: docs/backlog/improve-maps-again.md (empty in the checkout at planning time; the developer gave the draft verbatim in the planning session, quoted in full below)
Concept sources: csvs/unbound - gametypes.csv rows "maps: are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)", "spawn zones: usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones", "bases: consist of a flagstand that can have varibale protection (...)"; csvs/unbound - gameplay.csv row "spawn-where-you-want: after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Draft, quoted in full:

> - improve map meta data per layer: fill_color, horizontal_grid_color, vertical_lines_color (default to the current defaults.
> - set colors to sensible values for the ported classic maps
> - rolling hills gets a green xy and brown height lines, no extra fill
> - investigate building placement on classic maps (web query, ask ART CRITIC to provide (it will persist such data) and place buildings. Just blocks for any building with interior suffice for now, bridges only need the walkable surface, the aqueduct on arx can be modelled a half pipe.
> - investigate sensible spawn boxes (classic maps often have a lot of room around the actual play field, so spawning far back does not make sense there.l
> - fix all maps orientation to be north vs south

Decisions taken with the developer (2026-09-05): manifest keys are `fill_color`, `grid_color`, `height_line_color` (the draft's "vertical lines" are the topographic height lines); team 1 is SOUTH (−y) and team 2 NORTH (+y) on every two-base map; orientation is fixed at bake time by manifest keys, never by regenerating sources; spawn zones become a rectangle behind each flag, 0.5 L wide (L = flag-to-flag distance), from 0.25 L behind the flag to **at least 50 m behind it**, clipped to the map.

## Goal

The terrain of each map reads as its own place (snow, badlands, rock) and the competitive grid/height lines get a per-map colour, both authored in the map source and carried by the `.fpsmap` — the first "canonical, map-defined" colour in the sense of `docs/backlog/add-advanced-customizable-color-handling.md`. The eleven classic maps get their bases, towers, bridges and Arx Novena's aqueduct as blocks so they read as the original layouts (TARGET: the Tribes lineage, long sight lines, clean structures), spawn zones sit behind the bases instead of on the far map edge, and every two-base map has team 1 south and team 2 north so the north-up minimap and the map screen mean the same thing on every map.

## Scope

- In:
  1. `LayerStyle` (fill, grid, height-line RGBA) on every `MapLayer`: manifest keys per layer, `.fpsmap` field, read per layer by the 3D terrain shader. Defaults reproduce today's look exactly.
  2. Bake-time orientation: manifest top-level `flip_x` (bool) and `rotate_quarter_turns` (0..3) applied to the whole baked map (grid, normals, structures, regions, spawn zones, objectives) with the skybox yaw compensated; a pure `transformMapOrientation`.
  3. Spawn boxes: `spawn_boxes` replaces `spawn_strips` in `maps/tools/ter_to_source.py`; a `--rezone <manifest.json>` mode rewrites an existing manifest's team-1/2 zones from its objectives; applied to all eleven classic maps.
  4. Buildings on the classic maps: an art-critic research step (brief below) yields one `PLACEMENT.md` per map; the coder encodes it as box/wedge/arc structures by the rules below. The converter classifies Tribes 2 bridge interiors as deck blocks instead of dropping them; the four T2 maps are regenerated when their `.mis`/`.ter` can be fetched (decision rule below).
  5. Colours for the eleven classic maps and `rolling_hills` (green grid, brown height lines, no fill) per the table below.
  6. North-vs-south: every classic map via `rotate_quarter_turns` (+ `flip_x` where the research finds a mirrored source); `rolling_hills` swaps its two zone team ids; `cave` moves its triangles to south/north.
  7. `world/classic_maps_test.cc` pins the new geometry contract; unit tests for every new pure function.
- Out (non-goals and follow-ups):
  - The 2D backend (`render/renderer.cpp` `drawGround`, bird's-eye) and the minimap/`OverviewTerrain` keep their fixed greys. Follow-up: "2D and overview read `LayerStyle`".
  - `structure.frag` keeps its own grid constants; structures are not styled per map. Follow-up: "structure style".
  - Player-side colour overrides (backlog add-advanced-customizable-color-handling): `LayerStyle` is the map's canonical value a later override layer replaces; no config key here.
  - No interiors, prefabs (ISSUES "Manifest prefabs section"), textures, or aqueduct support pillars (the trough floats; follow-up).
  - `testbed`, `tutorial`, `cave_stress` keep their orientation and zones (feature testbeds, not two-base maps).
  - Relief scale (`--height-range-m`, PLAYTEST §AO 217) and skies are untouched beyond the yaw compensation.
  - `serializeManifest` rounds `z_zero_mm`/`z_step_mm` with `llround` (a 31.25 mm step exports as 31): pre-existing, not fixed here; ISSUES entry for the orchestrator.
  - No change to `server/spawn_select` or anything in PLAN-spawn-funnel; only zone footprints change.

## Current state

- `world/map_data.hpp`: `MapLayer{grid_width, grid_height, heights_m, normals_xyz_m, kinds}`; `GameMap{width_m, depth_m, cell_size_m, layers, structures, skybox, regions, region_points, spawn_zones, objectives, region_index_*}`. `world/map_data.cpp` documents the `.fpsmap` layout (per layer: dims, cells, kinds) in `saveMap`/`loadMap`; `sampleGround` (layer 0, world (0,0) = map centre, grid index (0,0) at (−width/2, −depth/2)).
- `world/map_compile_lib.{hpp,cpp}`: `ManifestSpec`, `LayerSource{heightmap_path, kind_mask_path, z_zero_mm, z_step_mm}`, `parseManifest` (layers loop ~line 955: `heightmap`, `kind_mask`, `z_zero_mm`, `z_step_mm`, no unknown-key check at layer level), `bakeMap` (mirror expansion → normals → `validateLayerOrder` → `placeStructures` (resolves `ground_relative` against the expanded terrain) → `placeRegions` → `validateRegions` → `placeSpawnZones` → `validateSpawnZones` → `buildRegionIndex` → `bakeSkybox(image, face_size, yaw_deg)`), anonymous helpers `reflectX/reflectY` (structures: x → −x, yaw → π − yaw), `reflectPlanShapeX/Y` (polygon copies append reversed to the pool), `serializeManifest`, `exportMap`. `bakeSkybox` doc: rotating `yaw_deg` by +90 shifts every sampled longitude by −90°.
- `render/shaders/terrain.frag`: palette `shade = 40/255 + 180/255·t`, blue ×0.9; constants `k_grid_line_color (0.5, 0.5, 0.6)` at `k_grid_intensity 0.20`, `k_contour_color (0.3, 0.3, 0.3)` at `k_contour_intensity 0.30`; `FragParams { vec4 camera_pos_mm; vec4 height_range_mm; }` at set 3 binding 0. `render/terrain_renderer.{hpp,cpp}`: anonymous `FragUniforms` (two `float[4]`) pushed ONCE per `render()`; `ChunkDraw{first_index, num_indices, vertex_offset, biased}` has no layer; two passes (unbiased, then biased). `structure.frag`/`structure_renderer.cpp` declare the same two-vec4 layout in their own host struct. `.spv` files are checked in; `tools/shaders/recompile.sh` needs `glslc` (present at `/usr/bin/glslc` in the sandbox); `render/shader_embed_test.cc` checks the SPIR-V magic.
- `maps/tools/ter_to_source.py`: `spawn_strips(area, flags)` (10 % full-width edge strips, `SPAWN_STRIP_FRACTION`), `classify_interior` ("brdg"/"bridge" → None, dropped), `interior_half_mm`, `build_manifest` (pedestal + interiors + strips + skybox), `write_png16` (filter-0 rows, single IDAT), CLI routes A–D. Tests `maps/tools/ter_to_source_test.py` (`SpawnStripsTest`, `BuildManifestTest`, …), `py_test` in `maps/tools/BUILD.bazel`. `maps/tools/README.md` holds per-map provenance and the exact conversion commands; raw inputs live in the gitignored `maps/classic_import/` (only `t2/*.png` thumbnails and `ta/outs.zip` are present; the T2 `.mis`/`.ter` and T1 PNGs must be re-fetched with the README's `curl` lines).
- Maps today (source frame, flags in metres from the map centre, extents = (samples − 1) × cell):

  | map | samples @ cell | extent (m) | team 1 flag | team 2 flag | axis today |
  |---|---|---|---|---|---|
  | katabatic_t2 | 407×379 @ 4 m | 1624 × 1512 | (467, −174) | (−434, 385) | E → W |
  | riverdance_t2 | 211×355 @ 4 m | 840 × 1416 | (−76, −464) | (36, 530) | S → N |
  | dangerous_crossing_t2 / _t1 | 255×283 @ 4 m | 1016 × 1128 | (−278, 205) | (221, −125) | W → E |
  | raindance_t2 / _t1 | 311×327 @ 4 m | 1240 × 1304 | (−195, 353) | (148, −426) | N → S |
  | katabatic_ta | 1055×1167 @ 2 m | 2108 × 2332 | (−900, 0) | (904, 0) | W → E |
  | raindance_ta | 1023×1023 @ 2 m | 2044 × 2044 | (−872, 0) | (876, 0) | W → E |
  | dangerous_crossing_ta | 1023×1023 @ 2 m | 2044 × 2044 | (0, −872) | (0, 876) | S → N |
  | arx_novena_ta | 1023×1023 @ 2 m | 2044 × 2044 | (0, −872) | (0, 876) | S → N |
  | drydock_ta | 1023×1023 @ 2 m | 2044 × 2044 | (−872, 0) | (876, 0) | W → E |
  | rolling_hills | 401×401 @ 4 m | 1600 × 1600 | zone team 1 at y ∈ [480, 800] (north), team 2 at [−800, −480] | | N → S |
  | cave | 101×101 @ 4 m | 400 × 400 | team 1 triangle NW, team 2 SE (`gen_cave.py`) | | NW → SE |

  The five `_ta` maps are stub missions: their flags are a heuristic (`stub_mission_from_heightmap`), their structures are the two pedestals only. The T2 maps carry base blocks classified from the `.mis` (bunkers, pads, towers), bridges dropped. The T1 twins share the T2 port's `.mis`, so their `structures`/`spawn_zones`/`objectives` arrays are identical to the T2 twin's.
- `world/classic_maps_test.cc` (`TEST_P` over the eleven names): two flag stands one per team, two polygon zones inside the map and over terrain, flags on opposite halves at 400–2100 m, a pedestal box under each flag, 512 skybox, every structure a well-formed box inside the map, cell pitch 2 m (`_ta`) / 4 m, extent > 600 m; T2-only: > 2 structures.
- `maps/cave_source/gen_cave.py`: the two triangles are fitted to the walkable disk (every vertex ≤ 126 491 mm from the origin, 25 m inside `RIM_INNER`) and clear the solid wall region at y = −70 m (x ∈ [−30, 30] m, half-width 1.5 m) and the divider at x = 70 m (y ∈ [−30, 30] m).
- STATUS sections: "Skybox", "Eleven classic maps", "Three classic maps", the "Team spawn selection is server-side" paragraph naming rolling_hills' north/south squares and cave's NW/SE triangles. ISSUES touched: "Tribes 2 terrain is faceted" leftover (b) (no tool reads a PNG16 back — `--rezone` reads only the IHDR, the leftover stays open), "Structure queries have no broad phase" (counts grow to a few dozen per map, still tiny — measure, do not index), "Layer-0-only helpers" (`spawnSurfaceHeight` already takes the highest structure top, so a spawn box overlapping a roof spawns on the roof — accepted), "Map objectives carry no logic" (objective z is never read; the coder does not re-snap it when moving a base). PLAYTEST: §AI 181–187, §AO 214–220 and the spawn-zone steps 7–8 are superseded by the steps below.

## Design

### Modules touched (dependency direction unchanged; no new package edge)

| Module | Change |
|---|---|
| `world` (`:world`) | new leaf `layer_style.hpp` (`LayerRgba`, `LayerStyle`); `MapLayer::style`; `.fpsmap` gains 12 floats per layer (`map_data.cpp` save/load + layout comment). |
| `world` (`:map_compile_lib`) | `LayerSource::style`; `ManifestSpec::flip_x`, `::rotate_quarter_turns`; parse/serialize/export of both; `rotatePointQuarterTurns`, `transformMapOrientation` (public, pure); `bakeMap` applies the orientation after `validateSpawnZones` and bakes the skybox with `yaw_deg + 90·k`. |
| `render` (`:terrain_frag`, `:terrain_renderer`) | `terrain.frag` reads `fill_color`, `grid_color`, `height_line_color` uniforms (constants deleted); `.spv` regenerated with `tools/shaders/recompile.sh`; `TerrainFragUniforms` + `makeTerrainFragUniforms` public; `ChunkDraw::layer`; per-layer uniform push. `structure_renderer.cpp` unchanged (its own two-vec4 struct still matches `structure.frag`). |
| `maps/tools/ter_to_source.py` (+ `_test.py`, `README.md`) | `spawn_boxes` (deletes `spawn_strips`, `SPAWN_STRIP_FRACTION`), `rezone_manifest`, `read_png_size`, `--rezone` CLI; `classify_interior` "bridge" class + `BRIDGE_HALF_MM`; `build_manifest` bridge decks at absolute z. |
| `maps/<name>_source/<name>.json` (11 classic + rolling_hills) | colours, orientation keys, zones, structures, team ids. `maps/cave_source/gen_cave.py` + regenerated `cave.json`. |
| `world/classic_maps_test.cc`, `map_data_test.cc`, `map_compile_test.cc`, `render/terrain_renderer_test.cc` | contract below. |
| `docs/` (orchestrator only) | MAP.md (`world`: `layer_style.hpp`; manifest keys), STATUS/ISSUES/PLAYTEST moves listed under "Current state". |

`map_compile`'s stb/json deps stay out of the game graph; `render:terrain_renderer` already depends on `//src/unbound/world`.

### Threads and ownership

None: everything is build-time data plus the render thread reading `GameMap` at `TerrainRenderer` construction (as today). No sim change; `stepWorld` never reads `LayerStyle`.

### Formats (unversioned dev formats, no back-compat; GUIDELINES)

- Manifest, per layer object (all optional): `"fill_color": [r, g, b, a]`, `"grid_color": [r, g, b, a]`, `"height_line_color": [r, g, b, a]`, four numbers each in [0, 1]. Manifest, top level (optional): `"flip_x": bool` (default false), `"rotate_quarter_turns": int` in [0, 3] (default 0). `serializeManifest` emits each of these only when it differs from its default. `exportMap` emits styles, never an orientation (the baked map is already transformed).
- `.fpsmap`, per layer, after the `grid_width*grid_height` kind bytes: 12 `float`: fill r g b a, grid r g b a, height-line r g b a. Every `.fpsmap` grows; **rebake after pulling** (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`).
- Shader `FragParams` (set 3, binding 0): `vec4 camera_pos_mm; vec4 height_range_mm; vec4 fill_color; vec4 grid_color; vec4 height_line_color;` — 80 bytes, std140-trivial.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `LayerStyle::fill_color` default | (0, 0, 0, 0) — alpha 0 = height palette untouched | draft: "default to the current defaults"; today's shader has no fill | `world/layer_style.hpp` |
| `LayerStyle::grid_color` default | (0.5, 0.5, 0.6, 0.20) | today's `k_grid_line_color` × `k_grid_intensity` in `terrain.frag` | `world/layer_style.hpp` |
| `LayerStyle::height_line_color` default | (0.3, 0.3, 0.3, 0.30) | today's `k_contour_color` × `k_contour_intensity` | `world/layer_style.hpp` |
| grid spacing 5 m, contour spacing 2 m, line widths, palette, fog, overview greys | unchanged | existing shader tuning | `terrain.frag` |
| `SPAWN_BOX_ACROSS_FRACTION` | 0.25 (half-width across the axis, of L) | developer decision: 0.5 L wide | `ter_to_source.py` |
| `SPAWN_BOX_REAR_FRACTION` | 0.25 (rear edge behind the flag, of L) | developer decision | `ter_to_source.py` |
| `SPAWN_BOX_MIN_BEHIND_M` | 50.0 m (front edge behind the flag) | developer: "always at least 50 m behind the own flag" | `ter_to_source.py` |
| `BRIDGE_HALF_MM` | [30000, 6000, 750] (60 × 12 × 1.5 m deck) | engineering: a Tribes 2 bridge span; the `.mis` gives position + yaw only; PLAYTEST 10 judges | `ter_to_source.py` |
| bridge deck thickness (hand-placed decks) | 1500 mm (half 750) | same engineering choice | plan rule, manifests |
| aqueduct arc | `concave: true`, `sweep_deg: 180`, `sweep_start_deg: -90`, `thickness_mm` 300 (default), radius = channel width / 2 | draft: "half pipe"; `structure_primitive.hpp` sweep convention (0 = directly below the axis) | `arx_novena_ta.json` |
| cave triangles | team 1 S: (50000, −116000), (−50000, −116000), (0, −75000); team 2 N: (−50000, 116000), (50000, 116000), (0, 75000) mm | every vertex ≤ 126 491 mm from the origin (the generator's own disk bound); max |y| of the south triangle 75 m clears the wall at y = 70 ± 1.5 m; apex points at the centre | `gen_cave.py` |
| rotation per map (assuming the research reports "same" orientation) | katabatic_t2 3; riverdance_t2 0; dangerous_crossing_t2/_t1 1; raindance_t2/_t1 2; katabatic_ta 1; raindance_ta 1; dangerous_crossing_ta 0; arx_novena_ta 0; drydock_ta 1 | rule "k = argmax over {dy, dx, −dy, −dx}" applied to the table above | manifests |
| colours per map | table below | engineering/taste seeds from each map's sky theme (`gen_sky.py` table) and the draft's rolling-hills sentence; PLAYTEST 1–3 tune them | manifests |

Colour table (`[r, g, b, a]`, 0..1; a = blend/line strength):

| map(s) | fill_color | grid_color | height_line_color |
|---|---|---|---|
| rolling_hills | absent (default) | [0.30, 0.80, 0.35, 0.45] | [0.50, 0.32, 0.15, 0.45] |
| katabatic_t2, katabatic_ta | [0.86, 0.90, 0.96, 0.60] | [0.45, 0.60, 0.90, 0.25] | [0.30, 0.38, 0.55, 0.35] |
| raindance_t2, raindance_t1, raindance_ta, riverdance_t2 | [0.58, 0.46, 0.30, 0.55] | [0.90, 0.78, 0.50, 0.25] | [0.32, 0.22, 0.12, 0.40] |
| dangerous_crossing_t2, _t1, _ta | [0.42, 0.46, 0.40, 0.50] | [0.65, 0.78, 0.60, 0.25] | [0.20, 0.24, 0.20, 0.40] |
| arx_novena_ta | [0.66, 0.40, 0.26, 0.55] | [0.95, 0.65, 0.45, 0.25] | [0.32, 0.18, 0.12, 0.40] |
| drydock_ta | [0.56, 0.50, 0.38, 0.50] | [0.85, 0.80, 0.62, 0.25] | [0.30, 0.27, 0.20, 0.40] |
| cave, cave_stress, testbed, tutorial | absent | absent | absent |

### Algorithms

**Shader** (`terrain.frag`, replacing the four deleted constants):
```glsl
vec3 palette = vec3(shade, shade, shade * k_blue_attenuation);
vec3 base = mix(palette, u.fill_color.rgb, u.fill_color.a);        // before the key light
... lit = base * (ambient + diffuse * lambert); overview grey mix unchanged ...
lit = mix(lit, u.grid_color.rgb, grid_mask * u.grid_color.a);
lit = mix(lit, u.height_line_color.rgb, contour_mask * u.height_line_color.a);
```
With the defaults this is bit-for-bit today's arithmetic. `TerrainRenderer` copies every layer's `style` at construction, stamps `ChunkDraw::layer` (region-wall geometry uses layer 0), and in each of the two draw passes pushes `makeTerrainFragUniforms(...)` whenever the next chunk's layer differs from the last pushed one (SDL_GPU push uniforms apply to the draws recorded after them).

**Orientation** (`transformMapOrientation(map, flip_x, k)`, pure; flip first, then k CCW quarter turns seen from +z, i.e. one turn maps world (x, y) → (−y, x)):
- Grid, authored `w × h`: flip: `new[iy][ix] = old[iy][w−1−ix]`, normal `nx → −nx`. One turn: the result is `h` wide and `w` high with `new[iy'][ix'] = old[h−1−ix'][iy']` (derivation: new world (x', y') came from old (y', −x'), and grid index ↔ world is `x = (ix − (w−1)/2)·cell`), normal `(nx, ny) → (−ny, nx)`; apply the turn `k` times (or the composed index formula — same result). `kinds` and `heights_m` move together; `width_m`/`depth_m` swap on odd k; `cell_size_m` unchanged.
- Structures: flip = the existing `reflectX` (`center_x → −x`, `yaw → π − yaw`); one turn: `center (x, y) → (−y, x)`, `yaw += π/2`; the final yaw is wrapped to (−π, π] with `std::remainder(yaw, 2π)`. `center_z`, halves, arc fields unchanged (all primitives are yaw-only, so a rigid plan transform is exactly a centre + yaw change).
- `region_points`: rewritten IN PLACE (no appends): flip negates every `x_mm` and, for every polygon (region or spawn zone), reverses the order of ITS OWN points within `[first_point, first_point + point_count)` so the winding stays consistent (the same reason `reflectPlanShapeX` reverses); a turn rotates every point. Circle centres, wall endpoints, objectives `(x, y)`: same point transform; `z_mm`, radii, half-widths, extents, team ids unchanged.
- Skybox: untouched by the function. `bakeMap` compensates by baking with `spec.skybox->yaw_deg + 90·k` (per `bakeSkybox`'s own doc: +90 yaw shifts sampled longitude by −90°, so the sky turns with the world). A flip has no yaw equivalent; the sky is left unflipped (documented; the sun side may disagree, cosmetic).
- The function ends with `buildRegionIndex(&map)` so the result is complete; `bakeMap`'s own later call is harmless.
- Invariant (the test's anchor): for every plan point p inside the extent, `sampleGround(result, T(p)).height == sampleGround(map, p).height` and the normal is `T` of the old normal; `structureContainsPoint` agrees the same way for a structure and a point.

**Choosing the keys per map** (coder, step 6b and step 7): let `d = flag2 − flag1` after applying `flip_x` (x → −x) to both flags; `k = argmax over {dy (k=0), dx (k=1), −dy (k=2), −dx (k=3)}`. The baked map then has team 1's flag at the smaller y and `|dy| ≥ |dx|`. `flip_x` is set only when the research reports a mirrored source (and a "transposed" report is `flip_x: true` with three extra turns folded into k; the argmax rule still decides k from the flipped flags — recompute, do not add).

**Spawn boxes** (`spawn_boxes(area, flags, min_behind)`, same units as `area`/`flags`): `L = hypot(flag2 − flag1)`; axis = x when `|dx| ≥ |dy|` else y; for each team with own flag f and enemy flag e, `s = sign(e_axis − f_axis)`; along the axis the box runs from `f_axis − s·SPAWN_BOX_REAR_FRACTION·L` (rear) to `f_axis − s·min_behind` (front); across it spans `f_cross ± SPAWN_BOX_ACROSS_FRACTION·L`; then intersect with `area`. `ValueError` when `SPAWN_BOX_REAR_FRACTION·L <= min_behind` (no depth left) or when the clipped box is thinner than 1 unit in either dimension. Returns `{1: poly, 2: poly}`, each `[(x0,y0),(x1,y0),(x1,y1),(x0,y1)]` with `x0 < x1`, `y0 < y1` (the `rect_poly` order `build_manifest` already consumes). `build_manifest` calls it with `SPAWN_BOX_MIN_BEHIND_M` in metres; `rezone_manifest` calls it in millimetres (`min_behind = SPAWN_BOX_MIN_BEHIND_M * 1000`).

**Bridges from a `.mis`**: `classify_interior` returns `"bridge"` for a stem containing "brdg"/"bridge" (still after the rock/spire check, before tower/pad); `interior_half_mm("bridge")` = `BRIDGE_HALF_MM`; `build_manifest` writes a bridge as `{"kind": "box", "center_mm": [x, y, iz·1000], "half_mm": BRIDGE_HALF_MM, "ground_relative": false, "yaw_deg": …}` — absolute z from the mission (a bridge spans a chasm; `ground_relative` would sink it to the chasm floor).

**Encoding a `PLACEMENT.md` row** (coder, step 7; all lengths metres → mm, positions in the source frame — the frame the checked-in PNG and manifest already use, BEFORE `flip_x`/rotation, which the bake applies afterwards):
- `building`, `tower`, `pad`: `box`, `half_mm = [l/2, w/2, h/2]`, `center_mm = [x, y, h/2]`, `ground_relative: true`, `yaw_deg` as given.
- `ramp`: `wedge`, same fields; yaw such that local +x points uphill (the wedge rises along local +x).
- `bridge_deck` (given as endpoints `(x0, y0) → (x1, y1)`, width, deck-top height): `box`, centre = the midpoint, `yaw_deg = atan2(y1−y0, x1−x0)` in degrees, `half_mm = [span/2, width/2, 750]`, `center_mm.z = deck_top − 750`, `ground_relative: false`.
- `aqueduct` (endpoints, channel width, channel-floor height): `arc`, centre = the midpoint, `yaw_deg = atan2(y1−y0, x1−x0) − 90` (the arc extrudes along LOCAL +y), `radius_mm = width/2`, `length_mm = span`, `sweep_deg: 180`, `sweep_start_deg: -90`, `concave: true`, `center_mm.z = floor + radius` (the axis sits one radius above the channel floor), `ground_relative: false`.
- A row whose position falls outside the map extent is dropped and noted in `maps/tools/README.md`; a `_ta` base row moves that team's `flag_stand` objective (x, y only; z unchanged, nothing reads it) and its pedestal box, after which `--rezone` recomputes the zones and the k rule is re-applied.

### Art-critic research brief (the orchestrator dispatches this before step 7; verbatim)

> Task: for each of `katabatic_t2`, `riverdance_t2`, `dangerous_crossing_t2`, `raindance_t2`, `raindance_t1`, `dangerous_crossing_t1`, `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta`, `arx_novena_ta`, `drydock_ta`, find the original map's overview/screenshots (WebSearch: original name + "Tribes 2"/"Tribes"/"Tribes Ascend" + "map"/"overview"/"layout"), save them under `screenshots/reference/<map>/` with a `SOURCES.txt`, and write `screenshots/reference/<map>/PLACEMENT.md` in exactly this shape:
>
> ```
> # PLACEMENT: <map>
> source_frame: x east, y north, origin at the map centre, extent <W> x <D> m   (from PLAN-improve-maps-again "Current state")
> orientation: same | mirrored_ew | mirrored_ns | transposed   -- the checked-in source vs the original's overview; one sentence of evidence
> bases: team1 (x_m, y_m)  team2 (x_m, y_m)   -- _ta maps: the real base centres (today's flags are a stub); T2/T1 maps: "confirmed" or the discrepancy
> | id | class | x_m | y_m | z | yaw_deg | length_m | width_m | height_m | note | source |
> ```
> `class` ∈ building, tower, pad, ramp, bridge_deck, aqueduct. `z` is `ground` for anything standing on terrain, else an absolute metre height (bridge decks: deck top; aqueduct: channel floor). `bridge_deck`/`aqueduct` rows give endpoints `x0,y0 -> x1,y1` in the `x_m,y_m` columns instead of a centre, and the channel/deck width. Positions are metres in the source frame: convert from the original overview by fractions of its extent times the source extent above, after accounting for the `orientation` you found. Every building with an interior in the original is one row (a base is typically 3–8 rows); rocks and decoration are not rows. Where a dimension is a guess, say so in `note`. Use `bazel-bin/tools/scene_viewer/scene_viewer --map <name> --menu map-select --out …` (outside the sandbox) for a top-down view of the source, and `maps/classic_import/t2/<Name>.png` as a T2 heightmap thumbnail. Do not propose code or manifest JSON; the rows are the deliverable.

The orchestrator hands each `PLACEMENT.md` to the coder verbatim in the step-7 brief; the coder records the sources used per map under a new "Placement provenance" heading in `maps/tools/README.md`, so the repo carries the facts the gitignored reference folder holds.

**T2 regeneration decision rule** (step 6a): run the README's `curl -fsSL` fetch of the four `.mis`/`.ter` pairs into `maps/classic_import/t2mis/`. If all eight files arrive with the README's byte sizes, regenerate the four T2 sources with the README's exact commands (the converter now emits bridge decks and spawn boxes), then copy each T2 twin's `structures`, `spawn_zones` and `objectives` arrays verbatim into `raindance_t1.json` / `dangerous_crossing_t1.json` (same `.mis`, same crop — verify the flags are equal before copying). If the fetch is denied, skip regeneration: run `--rezone` on all six instead, and bridges on those maps come from `PLACEMENT.md` like every other structure. Record which path was taken in `maps/tools/README.md`. Regeneration happens BEFORE any hand edit of those manifests (it overwrites them), and the README states from now on that hand-authored keys (colours, orientation, extra structures) are lost on regeneration and must be re-applied from git.

### Public API sketch

```cpp
// world/layer_style.hpp  (new leaf; DATA only, no functions beyond the defaults)
/// \brief A straight RGBA colour in 0..1, the map's own vocabulary (world never sees a renderer type).
struct LayerRgba {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
    [[nodiscard]] constexpr bool operator==(LayerRgba const&) const = default;
};

/// \brief How one heightmap layer is drawn by the 3D terrain pass: a fill blended over the height
///   palette by its alpha, and the x/y grid and height-line colours whose alpha is the line strength.
/// \detail The defaults ARE today's terrain.frag constants (grid (0.5, 0.5, 0.6) at 0.20, height
///   lines (0.3, 0.3, 0.3) at 0.30, no fill), so an unstyled layer renders exactly as before this
///   field existed. `fill_color.a == 0` leaves the height palette untouched; `a == 1` replaces it.
///   Read by render only; the sim never sees it.
struct LayerStyle {
    LayerRgba fill_color{0.0f, 0.0f, 0.0f, 0.0f};
    LayerRgba grid_color{0.5f, 0.5f, 0.6f, 0.20f};
    LayerRgba height_line_color{0.3f, 0.3f, 0.3f, 0.30f};
    [[nodiscard]] constexpr bool operator==(LayerStyle const&) const = default;
};

// world/map_data.hpp  (inside MapLayer, after `kinds`)
LayerStyle style;  // per-layer draw style; defaults = the unstyled look (world/layer_style.hpp)
// saveMap/loadMap: 12 floats per layer after the kind bytes; round-trips exactly (floats copied raw).

// world/map_compile_lib.hpp
struct LayerSource {
    // ... existing fields ...
    LayerStyle style;  // parsed from the layer's optional colour keys; bakeMap copies it verbatim
};
struct ManifestSpec {
    // ... existing fields ...
    bool flip_x = false;          // "flip_x": reflect the whole baked map east<->west (nothing duplicated, unlike `mirror`)
    int rotate_quarter_turns = 0; // "rotate_quarter_turns": 0..3 CCW quarter turns seen from +z, after the flip
};

/// (parseManifest, added to its \detail) Each layer object may carry `fill_color`, `grid_color`,
///   `height_line_color`: an array of exactly four numbers, each in [0, 1] (`layer.<key>: expected
///   [r, g, b, a] in [0, 1]` otherwise); a missing key keeps LayerStyle's default. The top level may
///   carry `flip_x` (boolean) and `rotate_quarter_turns` (integer in [0, 3]; `manifest.rotate_
///   quarter_turns: expected an integer in [0, 3]` otherwise).
/// (serializeManifest, added) Emits a colour key, `flip_x` or `rotate_quarter_turns` only when it
///   differs from its default; parse(serialize(spec)) == spec for every field.

/// \brief Rotates a plan point about the origin by `quarter_turns` counter-clockwise quarter turns
///   seen from +z: one turn maps (x, y) -> (-y, x); 0 is the identity.
/// \pre `quarter_turns` in [0, 3]; otherwise throws std::invalid_argument.
[[nodiscard]] RegionPoint rotatePointQuarterTurns(RegionPoint p, int quarter_turns);

/// \brief The whole baked map reflected east<->west when `flip_x`, then turned `quarter_turns`
///   times as rotatePointQuarterTurns turns a point: every layer's grid, normals and kinds,
///   width_m/depth_m (swapped on an odd turn count), structures (centre + yaw, yaw wrapped to
///   (-pi, pi]), regions and spawn zones (footprints; polygon points rewritten in place, a flip
///   reversing each polygon's own vertex order), objectives (x, y). Skybox, cell_size_m and every
///   z/height field are untouched; the region index is rebuilt.
/// \detail Grid rule for one turn on a w x h layer: the result is h wide, w high and
///   new[iy'][ix'] = old[h-1-ix'][iy'], normal (nx, ny) -> (-ny, nx); a flip is
///   new[iy][ix] = old[iy][w-1-ix], nx -> -nx. Rigid: sampleGround(result, T(p)) equals
///   sampleGround(map, p) in height with the transformed normal for every p inside the extent, and
///   structureContainsPoint agrees likewise. `flip_x == false && quarter_turns == 0` returns the
///   map unchanged (index rebuilt). Pure, no I/O.
/// \pre `quarter_turns` in [0, 3] (std::invalid_argument otherwise); every layer's grid matches
///   layer 0's dimensions (bakeMap guarantees it; violated -> std::invalid_argument).
[[nodiscard]] GameMap transformMapOrientation(GameMap map, bool flip_x, int quarter_turns);

/// (bakeMap, added to its \detail) After validateSpawnZones the map passes through
///   transformMapOrientation(spec.flip_x, spec.rotate_quarter_turns); the skybox is then baked with
///   `spec.skybox->yaw_deg + 90 * spec.rotate_quarter_turns` so the sky turns with the world (a
///   flip leaves the sky as authored). Layer styles are copied from spec.layers[i].style.

// render/terrain_renderer.hpp
/// \brief The terrain fragment uniform block, std140-trivial (five vec4, 80 bytes): camera xyz + the
///   overview flag in w, height range min/max in xy, then the layer's fill, grid and height-line
///   colours as straight RGBA.
struct TerrainFragUniforms {
    float camera_pos_mm[4];
    float height_range_mm[4];
    float fill_color[4];
    float grid_color[4];
    float height_line_color[4];
};
static_assert(sizeof(TerrainFragUniforms) == 80);

/// \brief Packs one layer's uniforms: `camera_pos_mm = {x, y, z, overview ? 1 : 0}`,
///   `height_range_mm = {range.min_mm, range.max_mm, 0, 0}`, and the three colours of `style`
///   copied r, g, b, a in order.
/// \detail Pure; the only place the host-side order of the block is decided, so a gtest can pin it
///   against the GLSL declaration without a GPU.
[[nodiscard]] TerrainFragUniforms makeTerrainFragUniforms(float camera_x_mm, float camera_y_mm,
                                                          float camera_z_mm, bool overview,
                                                          HeightRangeMm range,
                                                          LayerStyle const& style);
// TerrainRenderer::render(): signature unchanged; pushes makeTerrainFragUniforms per layer change.
```

```python
# maps/tools/ter_to_source.py
SPAWN_BOX_ACROSS_FRACTION = 0.25
SPAWN_BOX_REAR_FRACTION = 0.25
SPAWN_BOX_MIN_BEHIND_M = 50.0
BRIDGE_HALF_MM = [30000.0, 6000.0, 750.0]

def spawn_boxes(area, flags, min_behind):
    """One spawn rectangle behind each flag, replacing spawn_strips.

    \\pre `area` is `(x, y, w, h)`; `flags` holds exactly one `(team, x, y, z)` for team 1 and one
    for team 2, all in the same units as `min_behind` (metres from build_manifest, millimetres
    from rezone_manifest); `SPAWN_BOX_REAR_FRACTION * L > min_behind` where L is the flag-to-flag
    distance, else ValueError.
    \\detail Axis = x when |dx| >= |dy| else y (d = flag2 - flag1). For a team with own flag f and
    enemy flag e, s = sign(e - f) along the axis: the box runs along the axis from
    f - s * SPAWN_BOX_REAR_FRACTION * L (rear) to f - s * min_behind (front), and across it
    f +- SPAWN_BOX_ACROSS_FRACTION * L, intersected with `area`. ValueError when the clipped box is
    thinner than 1 unit in either dimension. Returns {1: poly, 2: poly}, each
    [(x0, y0), (x1, y0), (x1, y1), (x0, y1)] with x0 < x1 and y0 < y1.
    """

def read_png_size(path):
    """(cols, rows) from a PNG's IHDR (bytes 16..24, big-endian), the only thing --rezone needs
    from the heightmap. \\throws ValueError on a file without the PNG signature."""

def rezone_manifest(manifest, cols, rows):
    """The manifest dict with its team-1 and team-2 spawn zones replaced by spawn_boxes over the
    map's own extent, other zones kept.

    \\pre `manifest["objectives"]` has exactly one flag_stand for team 1 and one for team 2 (else
    ValueError); `manifest["cell_size_mm"]` present; cols, rows >= 2.
    \\detail area = (-w/2, -h/2, w, h) mm with w = (cols - 1) * cell_size_mm, h likewise (map_compile's
    fence-post extent, centred on the origin); flags are the objectives' position_mm x/y;
    min_behind = SPAWN_BOX_MIN_BEHIND_M * 1000. Zones with team 1 or 2 are removed, the two new
    polygon zones appended as {"shape": "polygon", "points_mm": [...], "team": t} in team order;
    every other zone is kept in place. Pure: returns a new dict, the input is not mutated.
    """
# CLI: `--rezone <manifest.json>` -- exclusive with every route flag and with --name/--skybox/--out;
# reads the manifest, sizes its layer 0 PNG via read_png_size (path relative to the manifest),
# writes the rezoned manifest back in place (indent 2, trailing newline), prints both boxes, exit 0;
# exit 2 with a message on any ValueError or when combined with a route flag.
```

## Acceptance criteria

- `world/layer_style.hpp` exists as a leaf (standard headers only, nothing from `world`); `MapLayer::style` round-trips through `saveMap`/`loadMap`; every checked-in `.fpsmap` is rebaked by `bazel build //maps:all`.
- `parseManifest` accepts the three colour keys and the two orientation keys with the documented validation messages, and `serializeManifest` round-trips them (`parse(serialize(spec)) == spec`); `exportMap` carries styles.
- `terrain.frag` has no `k_grid_line_color`, `k_grid_intensity`, `k_contour_color`, `k_contour_intensity`; `terrain.frag.spv` is regenerated (`tools/shaders/recompile.sh --check` passes); with every layer at `LayerStyle{}` the rendered frame of `flat`/`testbed` in the scene viewer is byte-identical to `main` (the orchestrator compares two viewer runs).
- `TerrainRenderer` pushes the uniforms per layer; `makeTerrainFragUniforms` packs as documented; `structure_renderer.cpp` is untouched.
- `transformMapOrientation` satisfies the rigid invariant on a heightfield with distinct samples and on structures/regions/zones/objectives; `bakeMap` applies it and compensates the skybox yaw by 90·k.
- `spawn_strips`/`SPAWN_STRIP_FRACTION` no longer exist; `spawn_boxes`, `rezone_manifest`, `read_png_size`, `--rezone` behave per their docstrings; `classify_interior("sbrdg1.dif") == "bridge"` and `build_manifest` writes it as an absolute-z deck.
- Every one of the eleven classic manifests: colours per the table (fill present on all eleven), `rotate_quarter_turns` (and `flip_x` where the research says mirrored) such that the BAKED map has team 1's flag at y < 0, team 2's at y > 0 and |dy| ≥ |dx|; two spawn zones from `spawn_boxes` (every vertex of team 1's zone at y ≤ flag1.y − 50 000 mm in the baked frame, team 2's at y ≥ flag2.y + 50 000); more than two structures; every structure inside the map extent and well-formed for its kind.
- `arx_novena_ta.json` contains exactly one `arc` (the aqueduct) with the documented sweep fields; every other classic structure is a box or wedge.
- `rolling_hills.json`: the y ∈ [−800, −480] m square is team 1, the northern one team 2, colours per the table, no fill. `cave.json` (regenerated by `gen_cave.py`): team 1's triangle south, team 2's north, vertices per the Numbers table.
- `maps/tools/README.md`: the two new manifest keys, `--rezone`, the bridge class, the regeneration caveat, the T2 fetch outcome, and a "Placement provenance" section listing per map the sources the encoded rows came from.
- `world/classic_maps_test.cc` pins the contract below over all eleven maps; `bazel test //...` green; `scripts/dependency-graph.sh --check` unchanged.

## Test contract

Tests are written from the headers and this section only. Do not test: the colour values of any map, the 50 m / 0.25 constants' values (test the behaviour with the constants as symbols), `BRIDGE_HALF_MM`'s numbers, shader output, GPU objects, the exact structure list of a map (only its well-formedness and count > 2), the aqueduct's radius.

- `LayerStyle` / `map_data` (`map_data_test.cc`): a map whose layer 0 has a non-default style and layer 1 the default round-trips through `saveMap`/`loadMap` with `style ==` on both; a default-constructed `LayerStyle` equals `{{0,0,0,0}, {0.5,0.5,0.6,0.2}, {0.3,0.3,0.3,0.3}}` (this IS the contract "defaults = today's look", so the values are the test's business here and nowhere else).
- `parseManifest` (`map_compile_test.cc`): a layer without colour keys → `LayerStyle{}`; `"fill_color": [0.1, 0.2, 0.3, 0.4]` → those floats; three elements, five elements, a non-number, a component of 1.5 or −0.1 → `std::runtime_error` whose message names the key; `"rotate_quarter_turns": 3` and `"flip_x": true` parse; `4`, `-1`, `1.5`, `"1"` → error naming `manifest.rotate_quarter_turns`; a non-boolean `flip_x` → error. `serializeManifest`: a spec with defaults emits none of the five keys (assert the JSON text lacks them); a spec with all five non-default round-trips through `parseManifest` equal.
- `rotatePointQuarterTurns`: (1000, 0) → k=1 (0, 1000), k=2 (−1000, 0), k=3 (0, −1000), k=0 unchanged; k=4 and k=−1 throw `std::invalid_argument`.
- `transformMapOrientation` (fixtures from `testing/map_fixtures.hpp` or an inline 3×2 layer with distinct heights):
  - identity: `(false, 0)` → grid, structures, points equal the input.
  - one turn on a 3×2 grid (w=3, h=2): result is 2 wide, 3 high; pin every cell by the index rule; `width_m`/`depth_m` swapped; a normal (0.6, 0, 0.8) → (0, 0.6, 0.8).
  - flip on the same grid: columns reversed, `width_m` unchanged, normal (0.6, 0, 0.8) → (−0.6, 0, 0.8).
  - composition: k=1 applied four times equals the input; k=2 maps a structure's centre (x, y) → (−x, −y) (a rotation, not two flips); a polygon's vertex ORDER is unchanged under any pure rotation and reversed under a flip.
  - structure: centre (1000, 2000) yaw 0.3 → k=1: (−2000, 1000), yaw 0.3 + π/2; flip: (−1000, 2000), yaw π − 0.3; wrapped: a yaw of 3.0 + π/2 comes back in (−π, π].
  - region wall endpoints, circle centre, spawn-zone polygon, objective: transformed by the point rule; z fields, radius, half_width, team ids unchanged; `region_points.size()` unchanged (in-place rewrite, no appends).
  - rigid invariant: for a tilted-plane fixture (`buildTiltedLayer`) and five interior points p, `sampleGround(result, T(p)).height_mm == sampleGround(map, p).height_mm` within 1e-6 mm and the normal equals T(normal) within 1e-6; for a box at (3000, 1000) and a point inside/outside it, `structureContainsPoint` agrees before/after.
  - region index: after k=1 the index of the result satisfies the existing superset property test (`MirroredMapRegionIndexSatisfiesSupersetProperty`'s helper) against the rotated regions.
  - preconditions: k=4 → `std::invalid_argument`; two layers with different grid sizes → `std::invalid_argument`.
- `bakeMap` with orientation (`map_compile_test.cc`): a manifest with `rotate_quarter_turns: 1`, a structure and a spawn zone → the baked map's structure/zone are at the rotated positions and `width_m`/`depth_m` are swapped; with a skybox spec and the left/right-split test image from `YawNinetySwapsPlusXPlusYDominantColour`, `rotate_quarter_turns: 1` and `yaw_deg: 0` yields the same +X/+Y face colours as `yaw_deg: 90` without rotation.
- `makeTerrainFragUniforms` (`terrain_renderer_test.cc`): `sizeof == 80`; `overview=true` → `camera_pos_mm[3] == 1`, false → 0; the style `{{1,2,3,4},{5,6,7,8},{9,10,11,12}}` lands in `fill_color[0..3] = 1..4`, `grid_color = 5..8`, `height_line_color = 9..12`; range min/max in `height_range_mm[0..1]`.
- Python (`ter_to_source_test.py`):
  - `spawn_boxes` E→W flags (1: (−800, 0), 2: (800, 0)) on area (−1024, −1024, 2048, 2048), min_behind 50: team 1 x-range `[−800 − 0.25·1600, −800 − 50] = [−1200 → clipped −1024, −850]`, y-range `[−400, 400]`; team 2 mirrored `[850, 1024]`; S→N flags give the same on y. An off-axis pair (1: (0, −800), 2: (300, 700)) snaps to y (|dy| > |dx|) with L = hypot. `min_behind` too large for L (rear ≤ front) → `ValueError`; a flag so near the edge that the clipped box is thinner than 1 unit → `ValueError`; the returned polygons have `x0 < x1`, `y0 < y1`.
  - `read_png_size`: a `write_png16`-written 5×3 grid → (5, 3); a non-PNG file → `ValueError`.
  - `rezone_manifest`: a manifest with two flag_stand objectives at (−300 000, 0)/(300 000, 0) mm, cell 4000, cols=rows=257 → two zones with the boxes computed in mm (front edge at ∓350 000 = 300 000 + 50 000), a pre-existing team-0 zone kept, the input dict unchanged (deep-compare); missing team-2 flag → `ValueError`.
  - `classify_interior`: "sbrdg2.dif" → "bridge", "rockbridge.dif" → None (rock first), "stowr4.dif" → "tower"; `interior_half_mm("bridge") == BRIDGE_HALF_MM` and is a copy.
  - `build_manifest` with a bridge interior at z = 42 m: the structure has `ground_relative` false and `center_mm[2] == 42000`; a building interior keeps `ground_relative` true.
  - CLI: `--rezone` on a temp dir with a written PNG + manifest rewrites the zones and exits 0; `--rezone` together with `--r16` exits 2; `--rezone` on a manifest with one flag exits 2.
- `classic_maps_test.cc` (all eleven): keep the existing tests except `EveryStructureIsAWellFormedBoxInsideTheMap` (→ `EveryStructureIsWellFormedAndInsideTheMap`: box/wedge halves > 0; arc radius, length > 0 and sweep in (0, 2π]; centre inside the extent) and `FlagsAreOnOppositeHalves…` (→ `FlagsAreSouthAndNorth`: team 1 y < 0 < team 2 y, |dy| ≥ |dx|, 400–2100 m). New: `SpawnZonesSitBehindTheirFlag` (every vertex of team 1's zone has y ≤ flag1.y − 50 000 mm, team 2's y ≥ flag2.y + 50 000; every vertex's x within flag.x ± 0.25·L + 1 mm); `LayerZeroIsStyled` (`layers[0].style != LayerStyle{}`); `HasMoreStructuresThanJustThePedestals` moves from the T2-only suite to all eleven (in step 6 it stays T2-only and is widened in step 7); `ArxNovenaHasOneAqueductArc` (exactly one `k_arc` on `arx_novena_ta`, none elsewhere).
- Smoke (the entry points the app uses): `compileMap("maps/katabatic_t2_source/katabatic_t2.json")` via the `//maps:katabatic_t2_fpsmap` build product → `loadMap` → `layers[0].style` non-default, `objectives` team 1 south, zones behind flags, `TerrainRenderer`-free assertion that `buildTerrainChunks(map)` still yields chunks whose `layer` indices index `map.layers` (so the per-layer style lookup cannot go out of range).

## Playtest steps

Settings: `render_mode = 3d`, `game_mode = tdm`, `team_count = 2`; rebake first (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`); `map_path = maps/<name>.fpsmap`.

1. **Colours, rolling_hills.** Ground shade as before (grey height palette, no tint); the 5 m x/y grid reads green, the 2 m height lines brown, both a touch stronger than the old grey lines. Wrong: a green tint over the whole ground (the fill leaked); lines still grey (uniform not pushed). Over-corrected: lines so strong the terrain reads as a wireframe — say by how much to lower `a`.
2. **Colours, classic maps.** Katabatic reads snow-white with a blue grid; Raindance/Riverdance ochre-brown; Dangerous Crossing grey-green rock; Arx red mesa; Drydock dusty tan. Height shading is still visible through the fill (hills lighter than valleys). Wrong: flat single-colour ground (fill alpha too high); the map-select overview no longer grey-by-height (the overview mix must still dominate).
3. **Structures unchanged.** On Katabatic the base blocks keep the old grey grid look (structures are not styled).
4. **North vs south.** Open the map screen (north-up) on every classic map, rolling_hills and cave: team 1's zone is the southern one, team 2's the northern; the flag pedestals are inside the play field, each zone a rectangle behind its own flag (classic maps) — no zone touches the far map edge unless the map is small (`riverdance_t2` may clip). Wrong: zones left/right of each other; a zone in front of its flag.
5. **Orientation vs the original.** For each classic map, spawn team 1 and ski to the enemy base: the terrain reads like the original (Katabatic: down the base hill, flat middle, the two side ridges; Dangerous Crossing: the chasm between the bases; Raindance: the two mesas). Mirrored/transposed → say which; the fix is `flip_x`/`rotate_quarter_turns` in that map's manifest, not a regeneration.
6. **Spawn box distance.** Pick the point nearest the enemy in your zone: you are ≥ 50 m behind your own flag; the far edge of the zone is about a quarter of the base-to-base distance behind the flag. Over-corrected: a zone so deep the rear half is outside the interesting terrain — name the map.
7. **Bases.** Each classic map shows its two bases as clusters of blocks (bunker, towers, pads) where the original had them; the flag pedestal sits within the cluster; blocks stand on the ground (no floating, no burying more than their skirt). T:A maps: bases where you remember them, not on the map edge.
8. **Bridges.** On maps with a bridge (Dangerous Crossing family, Katabatic where the research lists one): a flat deck spans the chasm at the right height; you can walk/ski across; ends meet the terrain within a jump. Wrong: deck buried in the terrain or floating high (say by how much, in metres).
9. **Aqueduct (arx_novena_ta).** A half-pipe trough runs where the original's aqueduct runs; you can ski inside it and ride the walls; it is open at the top. Wrong: the pipe is on its side (yaw off by 90°) or upside down (a convex roof — sweep start wrong).
10. **Sky follows the turn.** On `dangerous_crossing_t2` (photo sky, rotated 1 turn) the sun/bright side of the sky is where it was relative to the terrain before this plan (compare with an old screenshot) — the sky turned with the world.
11. **cave.** The two triangles are south and north, walkable floor throughout, the solid wall at y = −70 m is not inside team 1's triangle.
12. **2D.** `render_mode = 2d`: every map loads; the ground colours are unchanged (2D is out of scope).

## Sequencing

Each step leaves `bazel build //... && bazel test //... && scripts/dependency-graph.sh --check` green. Steps 1–5 need no research; step 0 runs in parallel with them.

0. **Orchestrator**: dispatch the art critic with the research brief above for all eleven maps; collect `screenshots/reference/<map>/PLACEMENT.md`. Not a coder step.
1. `world`: `layer_style.hpp`, `MapLayer::style`, `.fpsmap` save/load + layout comment, BUILD (`:world` hdrs), `map_data_test` round trip.
2. `world/map_compile_lib`: `LayerSource::style`, parse/serialize/export of the colour keys, `bakeMap` copies styles; tests.
3. `render`: `terrain.frag` uniforms, `recompile.sh`, `TerrainFragUniforms`/`makeTerrainFragUniforms`, `ChunkDraw::layer`, per-layer push; `terrain_renderer_test`. (Needs 1.)
4. `world/map_compile_lib`: `rotatePointQuarterTurns`, `transformMapOrientation`, `flip_x`/`rotate_quarter_turns` parse/serialize, `bakeMap` wiring + skybox yaw; tests. (Needs 1 only for the style field to travel through; independent of 2–3 otherwise.)
5. `maps/tools/ter_to_source.py`: `spawn_boxes` (delete `spawn_strips`), bridge class, `read_png_size`, `rezone_manifest`, `--rezone`; `ter_to_source_test.py`; README sections for the new keys and flags. (Independent of 1–4.)
6. Manifests, part 1 (needs 2, 4, 5):
   a. T2 regeneration decision rule (fetch, regenerate or `--rezone`), T1 twins copied; `--rezone` on the five `_ta` maps.
   b. Colours per the table on all twelve; `rotate_quarter_turns` per the Numbers table; `rolling_hills` team swap; `gen_cave.py` triangles + regenerated `cave.json`; `classic_maps_test.cc` new contract with `HasMoreStructuresThanJustThePedestals` still T2-only. Check `net/messages_test.cc` and any test naming `rolling_hills` for a north/south assumption (none is expected).
7. Manifests, part 2 (needs 0 and 6): per `PLACEMENT.md` — `flip_x` where mirrored and k recomputed by the rule; `_ta` base relocation (objectives x/y, pedestals, `--rezone`, k re-check); structures encoded by the rules; the aqueduct; README "Placement provenance" + fetch outcome; widen `HasMoreStructuresThanJustThePedestals` to all eleven and add `ArxNovenaHasOneAqueductArc`. If a map's `PLACEMENT.md` is missing or lists nothing, the coder encodes the two bases as one `building` block each from the flag positions (24 × 24 × 10 m centred on the pedestal, yaw 0) so the count contract holds, and notes it in the README.
8. Orchestrator docs: MAP.md, STATUS (new "Layer style", "Map orientation at bake", classic-map paragraph rewritten), ISSUES (the `serializeManifest` rounding entry; the follow-ups under Scope/Out), PLAYTEST (§AI/§AO/7–8 superseded by the steps above).

Parallel-safe with PLAN-spawn-funnel (disjoint files: that plan touches `server/spawn_select`, `app/main.cpp`, `render/renderer3d_impl.cpp`, `renderer_api.hpp`, `renderer.cpp`; this one never does). Not parallel-safe with any other plan touching `world/map_compile_lib.*`, `world/map_data.*`, `render/terrain_renderer.*`, `render/shaders/terrain.frag`, `maps/`.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (colour seeds are stated as engineering/taste with the playtest as the tuner).
- [x] No new dependency edge violates MAP.md; no include cycle (`layer_style.hpp` is a leaf under `world`; `render:terrain_renderer` already depends on `world`; `map_compile_lib` gains nothing).
- [x] Simulation invariants hold: nothing here is read by `stepWorld`; the orientation transform is a bake-time, pure function; fixed-point state untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not checked by the planner: the build was not run; the per-map `k` values were derived by hand from the manifests' flag coordinates (the coder re-derives them with the rule and the test pins the outcome); whether the sandbox proxy admits `raw.githubusercontent.com` for the T2 fetch (the decision rule covers both outcomes); the quality of the art critic's placement rows (the step-7 fallback covers an empty result); `python3` could not be run in the planning session, so `read_png_size`'s IHDR offsets were taken from the PNG spec, not verified against a file.
