# PLAN-classic-maps: Katabatic, Dangerous Crossing and Raindance from Tribes 2 terrain, plus per-map skyboxes

Status: in-progress (engine half landed 2026-09-04 `f2c4c84` — skybox, converter, viewer probe, STATUS "Skybox"; REMAINING: the three map sources, which need the developer's decision on `maps/<name>_source/` ownership (ISSUES "Classic-maps engine-half leftovers" (c)), plus optionally a `--heightmap-png` route for the mega pack (d); then `maps/BUILD.bazel` genrules/filegroups, rolling_hills' skybox entry, `world/classic_maps_test.cc`, playtest steps 1–6)
Backlog source: docs/backlog/add-classic-maps-for-feeling-comparison.md
Concept sources: `csvs/unbound - gametypes.csv` rows "ctf / maps — are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)", "ctf / spawn zones — usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones", "ctf / bases — consist of a flagstand that can have varibale protection", "routes — there should be plenty. since the game features high visibility, sight-blocking elements are to be placed generously"; `docs/TARGET.md` "a jetpack shooter in the Starsiege: Tribes lineage (fast skiing + jetting movement ...)"; ISSUES "A mirrored map cannot mirror a team's spawn zone ... decide it with the first ctf map", "Map objectives carry no logic ... the format is ready so ctf/control need no format change"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Movement feel can only be judged against terrain the developer knows by heart. This plan imports the heightfields of three classic Tribes maps — **Katabatic**, **Dangerous Crossing** and **Raindance** (its Tribes 2 remake is named *Riverdance*) — from the freeware Tribes 2 mission data through a checked-in converter into our own map source format, with flag stands, pedestal blocks, first-10 %-strip spawn zones and, new to the engine, a **skybox per map** baked into the `.fpsmap` and drawn by the 3D backend. Nothing in the game graph gains an image decoder; only the derived sources and the CC0 sky images are checked in.

## Scope

- In:
  - `maps/tools/ter_to_source.py` (pure Python, stdlib only like `gen_cave.py`): Tribes 2 `.ter` + `.mis` → `maps/<name>_source/<name>_layer0.png` (16-bit) + `<name>.json` (objectives, spawn zones, pedestal/base boxes, skybox reference). `maps/tools/ter_to_source_test.py` (`py_test`) on synthetic inputs.
  - `maps/classic_import/` (gitignored) as the drop folder for extracted Tribes 2 files; the fetch/extract steps are documented in `maps/tools/README.md`.
  - Three new maps: `katabatic_t2`, `dangerous_crossing_t2`, `raindance_t2` (from `Riverdance.mis/.ter`), each a `genrule` + public `filegroup` in `maps/BUILD.bazel`, plus a baked-fixture test per map (`world/classic_maps_test.cc`).
  - Skybox: manifest section `skybox`, decoding + equirectangular→cubemap in `map_compile` (stb_image, tool-scoped), a `Skybox` block in `GameMap` and the `.fpsmap`, `render/skybox_renderer` in `render:backend_3d` (cube texture, drawn first, depth write off; stars stay), shaders `skybox.vert/.frag` (+ `.spv`). CC0 equirect JPGs from Poly Haven under `maps/<name>_source/skybox/` with a `LICENSE.txt` naming the asset id and CC0; `rolling_hills` also gets one so the default map shows the feature.
  - Spawn-zone convention for two-base maps (closes the ISSUES question): both teams' zones authored explicitly by the converter; no mirror.
- Out (non-goals and follow-ups):
  - CTF logic (flag entity, capture, scoring) — the maps declare `flag_stand` objectives only (ISSUES "Map objectives carry no logic" stays).
  - Interiors, textures, Tribes materials, water, the T2 `emptySquares` holes (none of the three maps needs them; a hole would need a kind mask — follow-up if a converted map turns out to have one).
  - Tribes 1 / Tribes: Ascend variants (`*_t1`, `*_ta`); the converter is T2-only. Follow-up if wanted.
  - Skybox in the 2D backend; time-of-day; sun/fog. The skybox is a static cubemap.
  - Terrain LOD: 256×256 samples at 8 m (≤ 65k cells per layer) is below rolling_hills' 401×401, so no LOD work is needed (ISSUES "Terrain LOD + chunk culling" untouched).
  - Redistributing any Tribes 2 file: only the derived PNG/JSON is committed; `maps/classic_import/` is gitignored.

## Current state

- Map source = `maps/<name>_source/<name>.json` + 16-bit grayscale PNG per layer (`z = z_zero_mm + px · z_step_mm`, row 0 = south edge, column 0 = west edge, map centre at (0, 0)); `world/map_compile_lib.hpp`: `parseManifest` (pure), `loadHeightmapPng`, `bakeMap`, `compileMap`; `ManifestSpec{name, cell_size_mm, mirror, layers, structures + placements (ground_relative, mirror), regions, spawn_zones + zone_placements (mirror opt-in), objectives, region_points}`. Manifest keys today: `name, cell_size_mm, mirror, layers[heightmap, z_zero_mm, z_step_mm, kind_mask], structures[kind box|wedge|arc, center/position_mm, half_mm, yaw_deg, radius_mm, sweep_deg, ..., ground_relative, mirror], regions[...], spawn_zones[shape circle|polygon|wall, center_mm/radius_mm | points_mm, team], objectives[kind flag_stand, team, position_mm]`. Structures: `world/structure_primitive.hpp` box/wedge/pipe(arc); spawn zones `world/spawn_zone.hpp` `SpawnZone{footprint, team_id}`, `MapObjective{kind, team_id, x/y/z_mm}`.
- `.fpsmap` (`world/map_data.cpp` header comment): magic `UNBNDMAP`, width/depth/cell size, layers (height + normal per cell, kind byte), structures, regions, region points, region index, spawn zones, objectives. Unversioned dev format; `saveMap`/`loadMap`. `maps/BUILD.bazel`: one `genrule` per map calling `//src/unbound/world:map_compile`, public `filegroup`s for tests; `.fpsmap` files are build products (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`). stb_image / nlohmann-json are tool-scoped deps of `map_compile` and never enter the game graph (`world` reaching stb fails `scripts/dependency-graph.sh --check`).
- Existing maps: `rolling_hills` (401×401 at 4 m, `z_step_mm 4`), `cave`, `cave_stress`, `testbed` (generators `gen_*.py`, stdlib `struct`/`zlib` PNG writers — the converter reuses that writer style). Each has team spawn zones; `objectives` are empty everywhere.
- Sky today: `render/star_renderer.hpp` (`StarRenderer`, 400 fixed directions, `star.vert/.frag`, depth test on / write off), drawn in `renderer3d_impl.cpp` ~548 after the clear; no textures beyond the depth/screenshot targets in `render/gpu_context.cpp`. Shaders: GLSL under `render/shaders/`, `.spv` checked in, `tools/shaders/recompile.sh`, embedded via `tools/shaders/shader.bzl`.
- Modes: `world/game_mode.hpp` `ModeKind::k_ctf` declared; `rulesFor`; team ids 1..`k_max_teams`; `server/spawn_select.hpp` places spawns in the team's zones.
- Tribes 2 data (verified 2026-09-03): the community-maintained full game is at `https://depot.tribes2.net/legacy/tribes2gsi.exe` (linked from tribesnext.com; Sierra released Tribes 2 as freeware in 2004). Missions and terrains ship inside `base/*.vl2` archives (zip). Torque `TerrainFile` (TGE reference): `BlockSize` 256, `mHeightMap` of `U16` fixed-point heights (value / 32 = metres), `mBaseMaterialMap`, material names, alpha maps, `mHeightfieldScript`; the `.mis` `TerrainBlock` has `terrainFile`, `squareSize = "8"` (metres per cell → 2048 m per block), and `MissionArea.area = "x y w h"` bounds the playable part. `7z` and `unzip` are on the dev machine; Python 3 with stdlib (Pillow is present but must not be required).

## Design

### Converter `maps/tools/ter_to_source.py`

```
python3 maps/tools/ter_to_source.py --mis maps/classic_import/Katabatic.mis --ter maps/classic_import/Katabatic.ter \
    --name katabatic_t2 --skybox skybox/snowy_park_01.jpg --out maps/katabatic_t2_source
```
- `.ter` heights: byte 0 is the file version; bytes 1..131072 are 256·256 little-endian `U16`, row-major, height in metres = `value / 32`. The script asserts file length ≥ 131073 and, as a self-check, that the terrain height sampled at each flag-stand (x, y) is within 2 m of the flag's own `position` z from the `.mis`; on failure it prints both and exits 2 (the coder then inspects the header — the block may be preceded by more header bytes in a later version; find the 131072-byte run whose decoded range is plausible and adjust the offset constant with a comment).
- `.mis` (TorqueScript, parsed with regular expressions over `new <Class>(<name>) { key = "value"; ... }` blocks, nesting depth tracked by braces): `TerrainBlock.position` ("x y z", the block's SW corner, typically `-1024 -1024 0`), `squareSize`, `MissionArea.area` ("x y w h"); flag stands = blocks with `dataBlock = "FlagStand"` (fallback: `dataBlock = "Flag"` items) with `team = "1"|"2"` and `position = "x y z"`; interiors = `InteriorInstance` blocks with `position`, `rotation = "ax ay az deg"`, `interiorFile`.
- Crop: the exported grid covers `MissionArea` expanded by 64 m on every side, snapped to 8 m cells, so nothing beyond the playable area is baked. World origin = the crop centre; a T2 point `(x, y)` maps to `(x − cx, y − cy)` in metres → mm. Row 0 of the PNG is the south (min-y) edge. Heights: raw `U16` written unchanged, `z_step_mm = 31.25`, `z_zero_mm = 0` (exact affine; `z_step_mm` is a double in `LayerSource`).
- Manifest written: `cell_size_mm = 8000`, one layer, `mirror = "none"`; `objectives`: one `flag_stand` per team at the flag position (z = terrain height at (x, y) + 1000 mm); `structures`: per flag a pedestal box `half_mm [4000, 4000, 500]`, `ground_relative = true`, centre z offset 500 mm, `yaw_deg 0`; per `InteriorInstance` within 100 m of either flag a box `half_mm [12000, 12000, 5000]`, `ground_relative = true`, centre z offset 5000, `yaw_deg` from the rotation when the axis is `(0 0 ±1)` else 0 (blocks stand in for buildings, per the draft; no interiors); `spawn_zones`: one polygon per team — the **10 % strip**: let `d` be the unit vector from team 1's flag to team 2's flag snapped to the nearer world axis (x or y); team 2's zone is the rectangle of the cropped map covering the 10 % of the map's extent along `d` at the `+d` edge (full width across), team 1's the mirror strip at the `−d` edge; `team` 1 / 2; `mirror` false (explicit authoring, the convention for two-base maps); `skybox`: `{ "equirect": "<--skybox>", "face_size": 512, "yaw_deg": 0 }`.
- The converter refuses (exit 2, message) a mission without exactly two flag stands on teams 1 and 2, or a `squareSize` ≠ 8.
- `maps/tools/README.md`: fetch `tribes2gsi.exe` (~600 MB), `7z x` it into a scratch dir, `unzip` every `base/*.vl2`, copy the three `.mis`/`.ter` pairs into `maps/classic_import/` (gitignored), run the converter three times, `bazel build //maps:all`. If the sandbox cannot fetch or store the installer, the coder stops at this step and reports it in the hand-over; the developer drops the six files into `maps/classic_import/` (his decision 2026-09-03: web first, hand-authoring only as the last resort — if a `.ter` is genuinely unobtainable, sculpt that one map with a `gen_<name>.py` from reference images and say so in the manifest's `name` comment field).

### Skybox

- Manifest: `"skybox": { "equirect": "<path relative to manifest>", "face_size": 512, "yaw_deg": 0.0 }` (optional; absent = no skybox). `ManifestSpec` gains `std::optional<SkyboxSource>{path, face_size, yaw_deg}`. `map_compile_lib`: `loadSkyboxImage(path)` (stb_image, 8-bit RGB/RGBA, any size — JPG or PNG) → `SkyboxImage{width, height, rgba}`; `bakeSkybox(image, face_size, yaw_deg)` (pure) → `Skybox`: six `face_size²` RGBA8 faces sampled from the equirect by direction → (lon, lat), bilinear, `yaw_deg` rotating about world +Z. Face order and orientation follow SDL_GPU's cube layer order `+X, −X, +Y, −Y, +Z, −Z`, with the engine's **z-up world**: the image's top row is world +Z (zenith), and the image's centre column is world +Y (north) at `yaw_deg 0`. `face_size` ∈ {64..2048}, power of two (validated).
- `GameMap` gains `Skybox skybox` (`world/map_data.hpp`: `struct Skybox { std::uint32_t face_size = 0; std::vector<std::uint8_t> rgba; }`, `face_size == 0` = none). `.fpsmap` appends after objectives: `uint32 skybox_face_size`, then `6·face_size²·4` bytes. `saveMap`/`loadMap` round-trip it; the header comment is updated.
- Render (`render/skybox_renderer.hpp/.cpp`, `render:skybox_renderer` in `backend_3d`, deps `gpu_context`/`camera3d`/shaders, rule lines added to `scripts/dependency_rules.txt` like `render:star_renderer`): `SkyboxRenderer(device, color_format, depth_format, Skybox const&)` uploads a `SDL_GPU_TEXTURETYPE_CUBE` texture; `render(cmd, pass, view_rotation_only, proj)` draws a 36-vertex unit cube around the camera, depth test off, depth write off, before `StarRenderer`. Constructed in `renderer3d_impl.cpp` when the loaded map has a skybox; when it does not, the current clear colour remains. Shaders `skybox.vert` (position → direction, camera translation stripped) / `skybox.frag` (`samplerCube`); NDC convention per `camera3d.hpp` (y-up; no baked flips).
- Assets: Poly Haven tonemapped JPGs (CC0), fetched from `https://api.polyhaven.com/files/<id>` → `tonemapped.url`, downscaled to 2048×1024 (any tool; Pillow is on the machine — a one-off, not a build step) so each file stays ≤ 1.5 MB, stored as `maps/<name>_source/skybox/<id>.jpg` + `LICENSE.txt` ("<id>, Poly Haven, CC0 1.0, <url>"). Picks (the coder verifies each id exists via the API and swaps for a same-theme id if not): Katabatic → `snowy_park_01` (snow, verified 2026-09-03); Dangerous Crossing → an overcast alpine sky (e.g. `kiara_1_dawn` or any `overcast` + `snow` tagged id); Raindance → a badlands/desert sky (e.g. `kloofendal_48d_partly_cloudy_puresky`); rolling_hills → a clear-day sky (`kloppenheim_06_puresky` or similar).

### Numbers

| Value | Source |
|---|---|
| 8000 mm cell | T2 `squareSize = 8` |
| height = U16 / 32 m → `z_step_mm 31.25` | Torque `TerrainFile` fixed-point heights |
| 64 m crop margin | engineering seed (one jet-hop of slack beyond the mission area) |
| pedestal 8 × 8 × 1 m, base block 24 × 24 × 10 m, 100 m interior radius | engineering seeds ("buildings just blocks"), hand-tuned by playtest |
| flag z = ground + 1 m | engineering seed |
| spawn strip 10 % | draft ("first 10% shall be fine") |
| face_size 512, equirect 2048×1024, ≤ 1.5 MB | engineering seeds (repo size vs. visible banding) |

### Public API sketch

```cpp
// world/map_data.hpp
/// \brief A baked cubemap: six square RGBA8 faces in SDL_GPU layer order +X,-X,+Y,-Y,+Z,-Z, z-up
///   world (+Z face is the zenith). face_size 0 = the map has no skybox and `rgba` is empty.
struct Skybox { std::uint32_t face_size = 0; std::vector<std::uint8_t> rgba; };
struct GameMap { /* ... */ Skybox skybox; };

// world/map_compile_lib.hpp
struct SkyboxSource { std::string equirect_path; std::uint32_t face_size = 512; double yaw_deg = 0.0; };
struct ManifestSpec { /* ... */ std::optional<SkyboxSource> skybox; };
struct SkyboxImage { std::uint32_t width = 0, height = 0; std::vector<std::uint8_t> rgba; };
/// \brief Loads an 8-bit JPG/PNG as RGBA8 (stb_image). Throws std::runtime_error on any read error.
SkyboxImage loadSkyboxImage(std::string const& path);
/// \brief Resamples an equirectangular image into six cube faces.
/// \pre `image.width * image.height > 0`; `face_size` is a power of two in [64, 2048].
/// \detail For every face texel the outward direction d (SDL_GPU cube convention, z-up world) is
///   mapped to lon = atan2(d.y, d.x) - yaw, lat = asin(d.z); u = 0.5 - lon/2pi wraps, v = 0.5 -
///   lat/pi; bilinear sample. Pure. A single-colour image yields six single-colour faces; an
///   image whose top half is white and bottom half black yields a white +Z face and a black -Z
///   face, and the four side faces white above their middle row and black below it.
[[nodiscard]] Skybox bakeSkybox(SkyboxImage const& image, std::uint32_t face_size, double yaw_deg);
// parseManifest: the "skybox" object (optional). Errors: missing "equirect", face_size not a
// power of two in range, unknown key. bakeMap/compileMap fill GameMap::skybox.

// render/skybox_renderer.hpp (render:backend_3d)
/// \brief Uploads `skybox` as a cube texture and draws it as the far background.
/// \pre `skybox.face_size > 0`; `skybox.rgba.size() == 6 * face_size * face_size * 4`.
class SkyboxRenderer {
   public:
    SkyboxRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                   SDL_GPUTextureFormat depth_format, Skybox const& skybox);
    /// \brief Draws the cube around the camera: `view_rotation` is the camera's rotation only
    ///   (translation stripped), depth test and write both off, so it never occludes anything.
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, Mat4 const& view_rotation,
                Mat4 const& projection);
};
```

Converter contract (Python, tested by `ter_to_source_test.py`):
- `parse_mis(text) -> Mission{terrain_origin_m, square_size_m, area_m(x, y, w, h), flags[(team, x, y, z)], interiors[(x, y, z, yaw_deg, file)]}`; `read_ter(bytes) -> list[list[float]]` (256×256 metres); `crop_grid(heights, mission) -> (grid_u16, origin_m)`; `spawn_strips(area, flags) -> {1: polygon, 2: polygon}`; `build_manifest(...) -> dict`; `write_png16(path, grid)`.

## Acceptance criteria

- `bazel build //maps:all` produces `katabatic_t2.fpsmap`, `dangerous_crossing_t2.fpsmap`, `raindance_t2.fpsmap`; `./play` with `map_path = maps/katabatic_t2.fpsmap` loads and shows the terrain, the two pedestals, and the skybox in 3D.
- Each new map: exactly two `flag_stand` objectives (teams 1, 2), two spawn zones (teams 1, 2) whose polygons lie inside the map, every zone vertex over terrain (not a hole), flag stands on opposite halves along the base axis and equidistant from the centre within 10 %; a pedestal box under each flag.
- `maps/classic_import/` is gitignored; no `.ter`, `.mis`, `.vl2` or `.exe` is committed.
- `ter_to_source.py` uses only the standard library; `py_test` passes; it exits 2 with a message for a mission without two flag stands.
- `parseManifest` accepts the `skybox` object and rejects bad `face_size`; `bakeSkybox` meets the contract; `saveMap`/`loadMap` round-trip a skybox byte-for-byte; a map without a skybox loads with `face_size 0`.
- The 3D backend draws the cubemap behind everything (stars still visible over it); the 2D backend is unchanged; no skybox → today's clear colour.
- Every sky image has a `LICENSE.txt` beside it naming the CC0 source; each file ≤ 1.5 MB.
- `scripts/dependency-graph.sh --check` passes; `world` does not reach stb.
- Hand-over lists the travel time base-to-base by skiing/jetting (from playtest step 4) per map.

## Test contract

- `read_ter`: a synthetic 1 + 131072-byte buffer with known U16 values → the decoded metres equal value/32 at spot indices (0,0), (255,255), (17, 200); a short buffer → `ValueError`.
- `parse_mis`: a fixture with a `TerrainBlock`, `MissionArea`, two `FlagStand` shapes (teams 1, 2), one `InteriorInstance` with rotation `0 0 1 90` → fields as written; missing `MissionArea` → error; one flag → error; `squareSize = "4"` → error.
- `crop_grid`: area `-512 -512 1024 1024` with margin 64 → 144×144 cells, origin at the area centre; a point outside the terrain block is clamped to the edge value.
- `spawn_strips`: flags at (−800, 0) and (800, 0) on a 2048 m extent → team 1 strip = west 10 % (x from the west edge to west edge + 204.8 m, full y range), team 2 the east strip; flags at (0, −800)/(0, 800) → south/north strips.
- `build_manifest`: keys/values per Design (cell size, z_step, objectives, structures count = 2 + interiors within 100 m, zone teams, skybox object); JSON round-trips through `parseManifest` (a C++ test compiles a converter-produced manifest fixture checked into `world/testdata/`).
- `bakeSkybox`: single colour → all texels that colour; top-white/bottom-black → the +Z face all white, −Z all black, each side face white for rows < face_size/2 and black for rows ≥ face_size/2 (the row exactly at the equator may be either); `yaw_deg = 90` rotates a left-red/right-blue image so the +X and +Y faces swap their dominant colours; preconditions (face_size 100, 0, 4096) are rejected by `parseManifest`, undefined at `bakeSkybox`.
- `saveMap`/`loadMap`: with skybox `face_size 64` → identical bytes and size; without → `face_size 0`, `rgba.empty()`.
- `classic_maps_test.cc` (one `TEST_P` over the three fixtures): the acceptance geometry checks above, plus `map.skybox.face_size == 512`.
- `SkyboxRenderer`: not unit-tested (GPU); playtest.
- Must not test: exact heights of the imported terrain, pedestal sizes, the chosen sky ids.

## Playtest steps

1. `map_path = maps/katabatic_t2.fpsmap`, `render_mode = 3d`, `game_mode = tdm`, `team_count = 2`: join team 1 → your spawn zone is the strip at your edge of the map; the flag pedestal is visible from spawn; the sky is a snow scene that does not move when you translate and rotates with the camera; stars still show. Repeat for the other two maps (badlands sky on raindance_t2, overcast on dangerous_crossing_t2).
2. Ski the classic route on Katabatic (down the base hill, across the middle, up the enemy hill): the terrain reads like the original (the front hill, the flat middle, the two side ridges). Wrong: mirrored or transposed terrain (check the flag on YOUR side is on the side the mission places it: team 1 south/west).
3. Heights: the pedestal sits on the ground (no float, no burial) at both flags.
4. Time a base-to-base run without dash: Katabatic should land near the 30 s the CSV names for a ctf map; record the three numbers in the hand-over.
5. `render_mode = 2d`: the maps load and play; no sky (expected).
6. rolling_hills: the new clear-day sky shows; screenshot for the README.

## Sequencing

1. `world`: `Skybox` in `GameMap`, `.fpsmap` write/read + header comment, tests. Green.
2. `world/map_compile_lib`: `SkyboxSource`/manifest parse, `loadSkyboxImage`, `bakeSkybox`, `bakeMap`/`compileMap` wiring, tests (a 4×2 synthetic PNG fixture under `world/testdata/`).
3. `render`: shaders + `.spv`, `SkyboxRenderer`, backend wiring, rules file, `rolling_hills` skybox asset + manifest entry. Playtest step 6 possible here.
4. `maps/tools/ter_to_source.py` + `py_test` + README; `.gitignore` entry for `maps/classic_import/`.
5. Fetch/extract/convert the three maps; skybox assets + licences; `maps/BUILD.bazel` genrules/filegroups; `world/classic_maps_test.cc`.
6. Hand-over: travel times, ISSUES "mirrored spawn zone" question closed by the explicit-authoring convention, KEYS/STATUS notes for the orchestrator.

Parallel with: PLAN-weapons-balance, PLAN-jetpack-blast (disjoint files). Not parallel with anything else touching `map_data.cpp` or `renderer3d_impl.cpp`.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md (stb stays in `map_compile`; `render:skybox_renderer` mirrors `star_renderer`'s edges); no include cycle.
- [x] Simulation invariants hold (no sim change; maps are data).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
