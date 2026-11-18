# PLAN-scene-light-world: terrain and structures lit by the map's sun or moon

Status: ready
Pair: normal
Backlog source: none (developer request in the planning session of 2026-11-18; piece VF-30 of docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 24)
Concept sources: none (render-only; no guidance row describes lighting)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The light on terrain and structures comes from where the map's sun stands, in the sun's colour, and a map under a starry sky is lit by a dim, cool moon.
Today every map is lit from one fixed direction at one brightness, so a sun drawn in the south lights slopes from the north-east and a night map is as bright as a day map.
This is the first of two plans; it delivers the scene light every later lighting plan reads (entities next, sun shadows after).

## Scope

- In:
  - A per-map scene light (direction, key colour, ambient colour) derived from the map's sky: sun, moon, overcast or neutral.
  - `terrain.frag` and `structure.frag` read it instead of their constants `k_light_dir` and the untinted `k_ambient` / `k_diffuse`.
  - Map select (overview) and maps with a sky colour (the viewer stage) draw exactly as today.
  - A scene script that shoots one sun map, one night map and one overcast map.
- Out (non-goals and follow-ups):
  - Suits and other entity draws: `PLAN-scene-light-entities` (next plan, not written). Until it lands entities keep the fixed direction and today's brightness, so on a night map suits are brighter than the ground. Accepted as an intermediate state on `main`.
  - A drawn moon and a per-map moon position (a manifest key `skybox.moon`): a map-format change in `world:map_data` (639 dependents) and the bake; follow-up.
  - Sun shadows (runway VF-31), a fog colour that follows the sky (`k_fog_color` stays), re-tuning `k_suit_lighting` (runway VF-01), capping locally lit surfaces at 1.
  - No change to `k_ambient`, `k_diffuse`, local lights, the skybox pass, the sun disc, any manifest or baked map, the 2D backend.
  - Do not edit `shaders/entity.frag` in this plan.

## Current state

Read at `bc3119f`.

- `shaders/terrain.frag` and `shaders/structure.frag`: `const vec3 k_light_dir = vec3(0.4, 0.5, 0.75)` (normalised in `main`), `k_ambient` 0.65, `k_diffuse` 0.35; `float light = ambient + diffuse * lambert` with `ambient` 1 and `diffuse` 0 in overview; `lit = base * (vec3(light) + localLight(...))`; rubber patches use `rubber.color.rgb * light`. `shaders/entity.frag` repeats `k_light_dir`.
- Both shaders' `FragParams` (fragment slot 0) is five `vec4`; the host structs are `TerrainFragUniforms` (`render/terrain_renderer.hpp`, `static_assert(sizeof == 80)`) and `StructureFragUniforms` (`render/structure_renderer.hpp`, the same assert), filled only by `makeTerrainFragUniforms` and `makeStructureFragUniforms`. `height_range_mm.zw` is unused.
- Terrain uses all four fragment uniform slots SDL allows (`terrain_renderer.cpp` `createShader`: 0 params, 1 rubber, 2 paints, 3 local lights; SDL 3.4.14 `src/gpu/SDL_sysgpu.h` `MAX_UNIFORM_BUFFERS_PER_STAGE` 4). So the scene light cannot be a block of its own on terrain; it extends `FragParams`.
- `TerrainRenderer::render` pushes slot 0 per layer change (`terrain_renderer.cpp` line 326), `StructureRenderer::render` per draw run (line 292); `renderer3d_impl.cpp` `drawWorld` calls both inside `m_gpu->renderFrame` with `map_select` as `overview`.
- `world/map_data.hpp`: `Skybox::sun` is `std::optional<SkySun>` (azimuth counter-clockwise from +x, elevation up from the horizon, radians, baked frame); `Skybox::stars` defaults true; `GameMap::sky_color` is render-only and set only by `world/viewer_stage.cpp`.
- `render/sky.hpp`: `drawsStars(map)` is true iff `sky_color` is empty and `skybox.stars`; `sunDisc(map)` computes the direction `(cos e cos a, cos e sin a, sin e)` and is empty when the map has no baked faces.
- The shipped maps (manifests in `maps/*_source/`): 3 have a sun (`drydock_ta` elevation 35 degrees, `katabatic_ta` 40, `rabbit_hole` 50); 11 have no sun and draw stars (no skybox: `carve_slope`, `cave`, `cave_stress`, `drop`, `pipe_park`, `slice_valley`, `testbed`, `tutorial`; skybox with stars on: `arx_novena_ta`, `katabatic_t2`, `skatepark`); 8 have no sun and stars off, under grey day skies (`dangerous_crossing` x3, `raindance` x3, `riverdance_t2`, `rolling_hills`).
- The scene target is `R16G16B16A16_FLOAT`; the bloom bright pass takes what exceeds `k_bloom_threshold` 1.0 (`render/glow_tuning.hpp`).
- Shaders are GLSL plus checked-in `.spv`, regenerated with `tools/shaders/recompile.sh` (needs `glslc`); `--check` verifies them.
- ISSUE 26-07-16-00 stays open (shadows, materials, interior ambient); its code links stay.

## Design

All code is in `src/unbound/render`, on the render thread. No sim, wire, map-format or config change. One new target; no new package edge.

### Developer decisions (2026-11-18)

- A sunless map that draws stars is a night map and gets the moon light; a sunless map with stars off is overcast and keeps today's light.
- Light only: no moon is drawn; the moon light comes from today's fixed direction.
- Night level "medium": open flat ground at about half its colour (today about 92 %).
- The moon is the same mechanism as the sun: one key direction, a key colour and an ambient colour; only the numbers differ.

### The scene light

`SceneLight` is a unit `direction` (surface to light), a `key` colour and an `ambient` colour. `key` and `ambient` are multipliers on each shader's own diffuse and ambient weight, so (1, 1, 1) and (1, 1, 1) with the default direction reproduce today's light.

Kind of a map, first match wins:

| Order | Condition | Kind | direction | key | ambient |
|---|---|---|---|---|---|
| 1 | `overview` | neutral | default | (1, 1, 1) | (1, 1, 1) |
| 2 | `map.sky_color` set | neutral | default | (1, 1, 1) | (1, 1, 1) |
| 3 | `map.skybox.sun` set | sun | `sunDirection(*sun)` | `k_sun_color * k_sun_key_level` | `k_sun_ambient_tint * k_sun_ambient_level` |
| 4 | `drawsStars(map)` | moon | default | `k_moon_tint * k_moon_key_level` | `k_moon_tint * k_moon_ambient_level` |
| 5 | otherwise | overcast | default | (1, 1, 1) | (1, 1, 1) |

The sun kind does not ask for baked faces (unlike `sunDisc`): the light follows the authored sun.

### Numbers

All in `scene_light.hpp`; planner's engineering choices, tuned in P-REN-110, except where a source is named.

| Constant | Value | Source |
|---|---|---|
| `k_default_light_direction` | (0.405616, 0.507020, 0.760530) | the shaders' `normalize(0.4, 0.5, 0.75)` |
| `k_world_ambient_weight` | 0.65 | the shaders' `k_ambient` |
| `k_world_diffuse_weight` | 0.35 | the shaders' `k_diffuse` |
| `k_sun_key_level` | 1.35 | with the ambient level below a face turned to the sun reaches 0.9925, just under the bloom threshold |
| `k_sun_ambient_level` | 0.8 | a face turned away falls from 0.65 to 0.52 |
| `k_sun_ambient_tint` | (0.86, 0.92, 1.0) | sky blue against the warm `k_sun_color` (1, 0.96, 0.84) |
| `k_moon_key_level` | 0.5 | developer: medium night |
| `k_moon_ambient_level` | 0.55 | developer: medium night |
| `k_moon_tint` | (0.80, 0.88, 1.0) | cool |

Peak-channel light on open flat ground (`0.65 * ambient + 0.35 * key * normal.z`): neutral and overcast 0.916; moon `0.3575 + 0.175 * 0.7605` = 0.491; sun at 35 / 40 / 50 degrees `0.52 + 0.4725 * sin(e)` = 0.791 / 0.824 / 0.882.
For every kind `0.65 * peak(ambient) + 0.35 * peak(key) <= 1` (sun 0.9925, moon 0.5325, neutral 1): without a local light no face exceeds the bloom threshold. `scene_light.hpp` asserts this for the sun and moon constants.

### Shaders

In `terrain.frag` and `structure.frag`, `FragParams` gains three `vec4` after its fifth member:

```glsl
    vec4 light_dir;      // xyz: unit direction from a surface to the key light, world axes
    vec4 light_key;      // rgb: key light colour, times k_diffuse
    vec4 light_ambient;  // rgb: ambient colour, times k_ambient
```

`const vec3 k_light_dir` is removed from both. In `main`:

```glsl
    float lambert = max(dot(n, u.light_dir.xyz), 0.0);
    vec3 light = overview ? vec3(1.0)
                          : k_ambient * u.light_ambient.rgb + k_diffuse * lambert * u.light_key.rgb;
    vec3 lit = base * (light + localLight(v_world_pos, n, u.camera_pos_mm.xyz));
```

The local variables `ambient` and `diffuse` go. The two rubber lines keep `rubber.color.rgb * light` (now a `vec3` product). Nothing else in `main` changes. The comment block above `k_ambient` is rewritten to say the direction and colours come from `FragParams` (`render/scene_light.hpp` `worldLightAt` is the written definition); the ISSUE link stays.

### Files

- `sky.hpp`, `sky.cpp`: new `sunDirection`; `sunDisc` calls it.
- New `scene_light.hpp`, `scene_light.cpp`, target `:scene_light` (deps `:sky`, `//src/unbound/world:map_data`), namespace `unbound::render`.
- `shaders/terrain.frag`, `shaders/structure.frag` and their `.spv`.
- `terrain_renderer.hpp/.cpp`, `structure_renderer.hpp/.cpp`: the block grows to eight `vec4` (128 bytes); `make*FragUniforms` and `render` gain a last parameter `render::SceneLight const& light`. `render` passes it to every `make*FragUniforms` call. Both targets gain `:scene_light`.
- `terrain_renderer_test.cc`, `structure_renderer_test.cc`: existing call sites of the two `make*` functions pass `render::k_neutral_scene_light`; the two size cases expect 128 (compile and pin fixes only).
- `renderer3d_impl.cpp`: `render::SceneLight const scene_light = render::sceneLight(*m_map, map_select);` beside the `rubber` block in `drawWorld`, passed to both `render` calls. `:backend_3d` gains `:scene_light`.
- New `tools/scene_viewer/scenes/scene_light_a_maps.sh`.

### Public API sketch

`sky.hpp`:

```cpp
/// \brief The unit direction from the ground to `sun`, world axes (z up):
///   (cos(e) cos(a), cos(e) sin(a), sin(e)) for azimuth a and elevation e.
/// \pre `sun.azimuth_rad` and `sun.elevation_rad` finite.
/// \detail No clamp: an elevation of 0 gives a horizontal direction, pi / 2 gives (0, 0, 1) within
///   float rounding. `sunDisc(map)->direction` equals `sunDirection(*map.skybox.sun)` whenever
///   `sunDisc(map)` has a value. Pure.
[[nodiscard]] std::array<float, 3> sunDirection(SkySun const& sun);
```

`scene_light.hpp`:

```cpp
/// \brief The key light direction of a map without a sun: unit within 1e-6, parallel to
///   (0.4, 0.5, 0.75).
inline constexpr std::array<float, 3> k_default_light_direction = {0.405616f, 0.507020f,
                                                                   0.760530f};
/// \brief The ambient weight of shaders/terrain.frag and structure.frag (`k_ambient`).
inline constexpr float k_world_ambient_weight = 0.65f;
/// \brief The key light weight of shaders/terrain.frag and structure.frag (`k_diffuse`).
inline constexpr float k_world_diffuse_weight = 0.35f;
/// \brief The peak channel of a sun's key colour.
inline constexpr float k_sun_key_level = 1.35f;
/// \brief The peak channel of the ambient colour under a sun.
inline constexpr float k_sun_ambient_level = 0.8f;
/// \brief The hue of the ambient colour under a sun, peak channel 1.
inline constexpr std::array<float, 3> k_sun_ambient_tint = {0.86f, 0.92f, 1.0f};
/// \brief The peak channel of the moon's key colour.
inline constexpr float k_moon_key_level = 0.5f;
/// \brief The peak channel of the ambient colour under the moon.
inline constexpr float k_moon_ambient_level = 0.55f;
/// \brief The hue of the moon's key and ambient colour, peak channel 1.
inline constexpr std::array<float, 3> k_moon_tint = {0.80f, 0.88f, 1.0f};

/// \brief The light every lit surface of a frame shares: `direction` is the unit vector from a
///   surface to the key light (world axes, z up); `key` multiplies a shader's key light weight and
///   `ambient` its ambient weight, per channel.
/// \detail With `key` and `ambient` (1, 1, 1) and `direction` `k_default_light_direction` a
///   surface draws as it does without a scene light. Channels of `key` may exceed 1.
struct SceneLight {
    std::array<float, 3> direction = k_default_light_direction;
    std::array<float, 3> key = {1.0f, 1.0f, 1.0f};
    std::array<float, 3> ambient = {1.0f, 1.0f, 1.0f};
};

/// \brief The scene light that changes nothing: a default-constructed `SceneLight`.
inline constexpr SceneLight k_neutral_scene_light{};

/// \brief What lights a map.
enum class SkyLightKind : std::uint8_t { k_neutral, k_sun, k_moon, k_overcast };

/// \brief The kind of light `map` gets, first match: `k_neutral` when `overview` or when
///   `map.sky_color` is set; `k_sun` when `map.skybox.sun` has a value (with or without baked
///   faces, whatever `skybox.stars`); `k_moon` when `drawsStars(map)` (render/sky.hpp);
///   `k_overcast` otherwise. Pure.
[[nodiscard]] SkyLightKind skyLightKind(GameMap const& map, bool overview);

/// \brief The scene light of `map` for a frame; `overview` is the map-select camera.
/// \pre When `map.skybox.sun` has a value, its azimuth and elevation are finite.
/// \detail By `skyLightKind(map, overview)`:
///   `k_neutral` and `k_overcast`: `k_neutral_scene_light`.
///   `k_sun`: `direction = sunDirection(*map.skybox.sun)`, `key = k_sun_color * k_sun_key_level`
///   (render/sky.hpp), `ambient = k_sun_ambient_tint * k_sun_ambient_level`.
///   `k_moon`: `direction = k_default_light_direction`, `key = k_moon_tint * k_moon_key_level`,
///   `ambient = k_moon_tint * k_moon_ambient_level`.
///   So for every map `k_world_ambient_weight * max(ambient) + k_world_diffuse_weight * max(key)
///   <= 1`; the moon's key and ambient are below the neutral ones in every channel; the sun's
///   ambient is below the neutral one in every channel and its key's peak above 1. Pure.
[[nodiscard]] SceneLight sceneLight(GameMap const& map, bool overview);

/// \brief The light factor terrain.frag and structure.frag multiply a surface colour with, before
///   local lights: the written definition of their `light` term outside overview.
/// \pre `normal` unit; `light.direction` unit.
/// \detail Per channel `k_world_ambient_weight * light.ambient + k_world_diffuse_weight *
///   max(dot(normal, light.direction), 0) * light.key`. So a normal turned away from the light
///   gets the ambient part alone, the result is non-decreasing in `dot(normal, direction)`, and
///   with `k_neutral_scene_light` every channel equals `0.65 + 0.35 * max(dot(normal,
///   k_default_light_direction), 0)`. In overview the shaders use (1, 1, 1) instead. Pure.
[[nodiscard]] std::array<float, 3> worldLightAt(SceneLight const& light,
                                                std::array<float, 3> const& normal);
```

`terrain_renderer.hpp` (and the same three members and parameter on `StructureFragUniforms`, `makeStructureFragUniforms`, `StructureRenderer::render`):

```cpp
/// \brief The terrain fragment uniform block, std140-trivial (eight vec4, 128 bytes): camera xyz
///   plus the overview flag in w, height range min/max in xy, the layer's fill, grid and
///   height-line colours as straight RGBA, then the scene light: `light_dir` (xyz direction, w 0),
///   `light_key` (rgb, a 0) and `light_ambient` (rgb, a 0).
struct TerrainFragUniforms {
    float camera_pos_mm[4];
    float height_range_mm[4];
    float fill_color[4];
    float grid_color[4];
    float height_line_color[4];
    float light_dir[4];
    float light_key[4];
    float light_ambient[4];
};
static_assert(sizeof(TerrainFragUniforms) == 128);

/// (existing text kept) ... and `light_dir = {light.direction, 0}`, `light_key = {light.key, 0}`,
///   `light_ambient = {light.ambient, 0}`, copied whatever `overview` is.
[[nodiscard]] TerrainFragUniforms makeTerrainFragUniforms(float camera_x_mm, float camera_y_mm,
                                                          float camera_z_mm, bool overview,
                                                          HeightRangeMm range,
                                                          LayerStyle const& style,
                                                          render::SceneLight const& light);
```

`TerrainRenderer::render` and `StructureRenderer::render`: the added last parameter, documented as "`light` is the frame's scene light (render/scene_light.hpp), written into every slot 0 block; ignored by the shader in overview".

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:sky` | 16 | one added function; step 1, alone |
| `//src/unbound/render:structure_renderer` | 15 | block, `make`, `render` signature |
| `//src/unbound/render:terrain_renderer` | 14 | block, `make`, `render` signature |
| `//src/unbound/render:backend_3d` | 12 | `renderer3d_impl.cpp` |
| `:scene_light` | new | leaf |

Size: 12 source files (two of them existing test files, call-site fixes only), two `.spv`, one scene script; one module; about 80 coder turns.

### Derived data

- `shaders/terrain.frag.spv`, `shaders/structure.frag.spv`: regenerated in step 3; `tools/shaders/recompile.sh --check` must pass.
- Scene pictures taken on a sun or night map change; pictures on the viewer stage and `--map flat` do not (both carry a sky colour: `world/viewer_stage.cpp`). No test pins pixels.
- STATUS.md render section and MAP.md's render entry: the orchestrator adds `scene_light`.
- No hold table, layout, baked map, kernel hash, snapshot version or replay format is touched.

## Acceptance criteria

- `sunDisc` computes its direction through `sunDirection`; the formula appears once in `sky.cpp`.
- `scene_light.hpp` holds the constants of the Numbers table and a `static_assert` that `k_world_ambient_weight * level + k_world_diffuse_weight * key_level <= 1` for the sun pair and the moon pair.
- `terrain.frag` and `structure.frag` no longer contain `k_light_dir`; both declare the three added `vec4` in `FragParams` in the order direction, key, ambient, and compute `light` as in "Shaders"; their `main` differs from before only in those lines.
- `sizeof(TerrainFragUniforms) == 128` and `sizeof(StructureFragUniforms) == 128` are asserted in their headers.
- `renderer3d_impl.cpp` passes `render::sceneLight(*m_map, map_select)` to `m_terrain->render` and `m_structure->render`, computed once per frame.
- `shaders/entity.frag` and its `.spv` are unchanged.
- `tools/shaders/recompile.sh --check` passes.
- `tools/scene_viewer/scenes/scene_light_a_maps.sh` exists and its header states correct and wrong as P-REN-110 does.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `sky.hpp`, `scene_light.hpp`, `terrain_renderer.hpp` and `structure_renderer.hpp` only.

- `sunDirection`: elevation 0 (z is 0, unit), pi / 2 (z is 1 within rounding), one between; azimuth 0, pi / 2, pi, a negative one (x and y follow cos and sin); unit length in every case; equal to `sunDisc(map)->direction` for a map with baked faces and a sun.
- `skyLightKind`, each row of the kind table and each precedence:
  - `overview` true with a sun, with stars, with a sky colour: neutral.
  - sky colour set with a sun: neutral.
  - sun with `face_size` 0 and with faces, with `stars` true and false: sun.
  - no sun, `stars` true, with and without faces: moon.
  - no sun, `stars` false: overcast.
  - a default `GameMap`: moon (stars default true, no sun, no sky colour).
- `sceneLight`:
  - neutral and overcast: equal to `k_neutral_scene_light` field by field.
  - sun: direction equals `sunDirection`; key equals `k_sun_color` times the key level; ambient equals the tint times the ambient level; two suns of different azimuth give different directions and equal colours.
  - moon: direction equals the default; key and ambient equal the tint times their levels; both below neutral in every channel.
  - the bound `k_world_ambient_weight * max(ambient) + k_world_diffuse_weight * max(key) <= 1` for each kind.
- `worldLightAt`: normal along the direction (ambient part plus the full key part); normal opposite and normal perpendicular (ambient part alone); monotone over three normals of rising `dot`; neutral light with normal (0, 0, 1) equals `0.65 + 0.35 * k_default_light_direction.z` in every channel; a coloured key tints only the key part.
- `makeTerrainFragUniforms`, `makeStructureFragUniforms`: the three light members hold direction, key and ambient with fourth float 0, for `overview` false and true; every member documented before is unchanged by the light argument.
- Smoke: a `GameMap` with a sun at 40 degrees elevation, then the same map without the sun and with stars: `sceneLight` of each through `makeTerrainFragUniforms`, then `worldLightAt` on a flat-ground normal is lower under the moon than under the sun in every channel, and under the sun a normal facing the sun is brighter than flat ground.
- Not to test: the values of the level and tint constants, the digits of `k_default_light_direction` beyond unit length and parallelism, the shader text, GPU output, which shipped map has which kind.

## Playtest steps

**P-REN-110 Terrain and structures lit by the map's sun or moon.**
Settings: 3D view, default graphics config, 1280x720. Maps: `katabatic_ta` and `rabbit_hole` (sun), `katabatic_t2` and `drop` (night), `rolling_hills` (overcast), then map select.
- Correct: on the sun maps slopes and walls facing the sun disc are bright and slightly warm, those facing away clearly darker and slightly blue, and turning round the map the bright side always points at the disc. On the night maps the ground is about half as bright as before, bluish, with relief still readable; thruster and explosion light stands out more than on a day map. `rolling_hills` and map select look as before.
- Wrong: the bright side does not point at the sun disc; a night map as bright as a day map; `rolling_hills` or map select changed; a hard colour step between terrain and a structure standing on it.
- Over-corrected: sunlit slopes clip to white or bloom without any local light near them; shadow sides on a sun map so dark that the grid is all that shows; a night map where structures cannot be told from terrain at 50 m.
Suits are not part of this step: they are still lit as before.

## Sequencing

Each step builds on its own and leaves `tools/run_tests.sh` green. Steps 3 and 4 touch `renderer3d_impl.cpp`, which other render plans edit; the orchestrator orders merges on that file.

1. `sky.hpp`, `sky.cpp`: `sunDirection`, used by `sunDisc`. One commit, nothing else in it.
2. `scene_light.hpp`, `scene_light.cpp` and the target `:scene_light` in `render/BUILD.bazel`.
3. One commit: `FragParams` and `main` in both shaders, regenerated `.spv`, the three members, the `make*` and `render` parameters in both renderers with their BUILD deps, the call-site and size fixes in the two existing test files, and `renderer3d_impl.cpp` passing `render::k_neutral_scene_light`. Shader, block and call site cannot be split; the picture is unchanged.
4. `renderer3d_impl.cpp`: `sceneLight(*m_map, map_select)` in `drawWorld`, passed to both renderers; `:backend_3d` gains `:scene_light`.
5. `tools/scene_viewer/scenes/scene_light_a_maps.sh` (header comment in the style of `disc_glow_a_flight.sh`), which runs, for `map` in `rabbit_hole`, `drop`, `rolling_hills`:

```sh
bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$map" --map "$map" --suit medium \
    --camera side --distance 12000 --size 1280x720 --at 300
```

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed; the light term is algebra stated in `worldLightAt`. No probe was run.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`:scene_light` reads `:sky` and `world:map_data`, as `:sky` does).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: the look and every level and tint number (P-REN-110; nothing was rendered); that the scene viewer's `--map` accepts `rabbit_hole` and `rolling_hills` and loads them without a sky colour (only `flat`, `drop` and `pipe_park` were seen in existing scripts); that `glslc` is on the coder's PATH; how bright suits read against night ground until the entity plan lands.
