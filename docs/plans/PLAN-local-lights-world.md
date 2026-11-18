# PLAN-local-lights-world: explosions and projectiles light terrain and structures

Status: ready
Pair: normal
Backlog source: none (developer request in the planning session; piece VF-32 of docs/plans/PLAN-RUNWAY-visual-fidelity.md)
Concept sources: none (render-only; no guidance row describes lighting)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Explosions and flying rounds light the ground and the structures around them, so a blast or a disc skimming a slope reads as a light source and not only as a glowing shape.
This is the first of four plans; it delivers the light list every later plan reads.

## Scope

- In:
  - A per-frame list of point lights, packed into one fragment uniform block of at most 128 lights.
  - `terrain.frag` and `structure.frag` add those lights to the lit colour.
  - Emitters: every explosion over its visual lifetime, every live round whose head is drawn.
  - `FrameScene::local_lights`, the most lights drawn this frame (default 32, 0 switches the feature off).
  - A development switch, the environment variable `UNBOUND_TEST_LIGHTS`, that adds a fixed grid of test lights.
- Out (non-goals and follow-ups):
  - Thruster lights: `PLAN-local-lights-thrusters` (next; `render/entity_effects` and the backend).
  - The graphics key `local_lights` (0 to 128, a normal, not advanced, graphics setting), the scene viewer flag `--local-lights` and the frame-time measurement on the integrated GPU: `PLAN-local-lights-key` (config, app, shell, serve, tools; `Pair: low`).
  - Suits and other entity draws receiving light: `PLAN-local-lights-entities` (per-draw fold on the CPU, after the measurement).
  - Shadows from local lights, beam and rail trails as lights, deployables, the shield and buckler, the ski dish, the 2D backend.
  - Capping locally lit surfaces at 1: the developer accepted that they exceed 1 and bloom; this may be revoked once a per-map sun (runway VF-30) lowers the general light.
  - No tone mapping, no change to `k_ambient` or `k_diffuse`.

## Current state

Read for this plan at `9d1220c`.

- The scene renders into an `R16G16B16A16_FLOAT` target (`render/bloom_renderer.hpp` `k_scene_color_format`); the bloom bright pass takes what exceeds `k_bloom_threshold` 1.0 (`render/glow_tuning.hpp`), and the composite clamps to 1.
- `shaders/terrain.frag` and `shaders/structure.frag` compute `lit = base * light` with `light = ambient + diffuse * lambert` (0.65, 0.35, the constant `k_light_dir`), then grid, contour or outline lines, rubber patches and fog. Both have `v_world_pos` (world mm), `v_normal` and `u.camera_pos_mm`.
- Rubber patches are the precedent: `render/rubber_patch_visual.hpp` packs up to 16 patches nearest the camera into `RubberPatchFragUniforms`; `TerrainRenderer::render` and `StructureRenderer::render` take it by reference and push it at fragment slot 1 after every pipeline bind (`terrain_renderer.cpp` four binds, `structure_renderer.cpp` `draw_runs`).
- Fragment uniform slots in use: terrain 0, 1, 2 (`num_uniform_buffers` 3, `terrain_renderer.cpp`); structure 0, 1 (`num_uniform_buffers` 2, `structure_renderer.cpp`).
- SDL 3.4.14 (`MODULE.bazel` `sdl3_src`), Vulkan only (`gpu_context.cpp` creates the device with `SDL_GPU_SHADERFORMAT_SPIRV`): `MAX_UNIFORM_BUFFERS_PER_STAGE` is 4 (`src/gpu/SDL_sysgpu.h`) and a bound uniform section is `MAX_UBO_SECTION_SIZE` 4096 bytes (`src/gpu/vulkan/SDL_gpu_vulkan.c`). `render/terrain_paint_uniforms.hpp` already asserts its block `<= 4096`.
- `renderer3d_impl.cpp` `drawWorld`: builds the rubber block, adds every draw to `m_entity`, then, only while `playing`, calls `drawProjectiles` and `drawExplosions`, then `m_gpu->renderFrame`, whose scene callback calls `m_terrain->render(..., map_select, rubber)` and `m_structure->render(..., map_select, rubber)`.
- `drawExplosions`: per `s.explosions` entry, `age_ns = s.snapshot_ns - toNanos(spawn_timestamp)`, skipped outside `[0, k_explosion_visual_lifetime_ns)` (350 ms, `render/visuals.hpp`); `age_fraction`, colour `colorForProjectile(source_weapon)`, radius `explosionRadius(explosion) * age_fraction`. Blast radii in `common/weapon/weapon_table.hpp` are 3 to 6 m.
- `drawProjectiles`: skips `k_flag`; a `k_shockwave` part and a beam-trail kind `continue` before the head; every other live round reaches the head draw with `head` (interpolated position), `color` (`roundColor`), `radius_mm` (`discDrawRadius` or `projectileHeadRenderRadiusMm`) and `fade` (`outOfMapFade`). Drawn radii: bullets 12 mm (`k_bullet_draw_radius`), discs 90 to 160 mm, others the physics radius (`modelling/weapon/round_size.hpp`).
- `FrameScene::glow_percent` (`render/renderer_api.hpp`) is the precedent for a live per-frame graphics value.
- `render/gpu_debug.hpp` is the precedent for an environment switch as a pure leaf (`k_gpu_debug_env`, `gpuDebugRequested(char const*)`).
- Shaders are GLSL plus checked-in `.spv`, regenerated with `tools/shaders/recompile.sh` (needs `glslc`).
- Scene scripts in `tools/scene_viewer/scenes/` are not registered in any BUILD file.
- ISSUE 26-07-16-00 (a) ("only one directional light exists") stays open: this plan adds local lights, not shadows or materials.

## Design

All code is in `src/unbound/render`, namespace `unbound::render`, on the render thread. No sim, wire, map-format or config change. No new package edge.

### Files

- New `local_light.hpp`, target `:local_light` (data leaf; dep `//unbound/common:types`): `LocalLight`, `LocalLightFragUniforms`, the two limits.
- New `local_lights.hpp`, `local_lights.cpp`, target `:local_lights` (pure algorithms; deps `:local_light`, `//unbound/common:types`): emitters, ranking, packing, the written definition of the shader term, the test grid.
- `renderer_api.hpp`: `FrameScene::local_lights`.
- `shaders/terrain.frag`, `shaders/structure.frag` and their `.spv`.
- `terrain_renderer.hpp/.cpp`, `structure_renderer.hpp/.cpp`: one more `render` parameter, one more fragment slot.
- `renderer3d_impl.cpp`: collect, pack, pass.
- `glow_tuning.hpp`: the comment on `k_bloom_threshold`.
- New `tools/scene_viewer/scenes/local_lights_a_world.sh`.
- `BUILD.bazel`: the two new targets and their test targets' deps; `:terrain_renderer`, `:structure_renderer` and `:backend_3d` gain `:local_light` or `:local_lights`.

### The light term

For a fragment at `p` with unit normal `n`, camera at `c`:

- `m = dot(n, c - p) < 0 ? -n : n` (the normal of the side the camera sees; structures are drawn from both sides and ceilings from below).
- Per light with radius `r > 0`: `to = position - p`, `d = |to|`; nothing when `d >= r`; else `falloff = (1 - (d/r)^2)^2`, `facing = d > 0 ? 0.5 + 0.5 * dot(m, to/d) : 1`, contribution `color * falloff * facing`.
- `facing` is a half Lambert on purpose: an explosion's centre lies on the surface it hit, so `to` lies in that surface and a plain Lambert would give 0 there; the half Lambert gives 0.5.
- `local` is the sum; `lit = base * (vec3(light) + local)` replaces `lit = base * light`. Everything after it (overview grey, grid, contours, outline, rubber, fog) is unchanged. With no light `local` is 0 and the colour is today's.
- Lights have no shadow: a light behind a thin wall lights the far side. Accepted.

The shader block and function, the same in both shaders (terrain at `binding = 3`, structure at `binding = 2`):

```glsl
layout(set = 3, binding = 3) uniform LocalLights {
    vec4 position_radius[128];  // xyz: position (mm); w: radius (mm), <= 0 ends the list
    vec4 color[128];            // rgb: colour times intensity
} lights;

vec3 localLight(vec3 p, vec3 n, vec3 camera) {
    vec3 m = dot(n, camera - p) < 0.0 ? -n : n;
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 128; ++i) {
        float r = lights.position_radius[i].w;
        if (r <= 0.0) break;
        vec3 to = lights.position_radius[i].xyz - p;
        float d = length(to);
        if (d >= r) continue;
        float q = d / r;
        float falloff = (1.0 - q * q) * (1.0 - q * q);
        float facing = d > 0.0 ? 0.5 + 0.5 * dot(m, to / d) : 1.0;
        sum += lights.color[i].rgb * (falloff * facing);
    }
    return sum;
}
```

The block has no count field: 128 lights of two `vec4` are exactly 4096 bytes, SDL's section size, so the list ends at the first radius `<= 0`.
Terrain then uses all four fragment slots SDL allows; say so in the comment at `num_uniform_buffers`.

### Renderers

- `TerrainRenderer::render` and `StructureRenderer::render` gain a last parameter `render::LocalLightFragUniforms const& lights` and document it as `rubber` is documented.
- Terrain: `num_uniform_buffers` 3 becomes 4; `SDL_PushGPUFragmentUniformData(cmd, 3, &lights, sizeof(lights))` beside each of the four rubber pushes.
- Structure: `num_uniform_buffers` 2 becomes 3; push at slot 2 beside the rubber push in `draw_runs`.

### Backend (`renderer3d_impl.cpp`)

- Member `std::vector<render::LocalLight> m_local_lights`, cleared at the start of `drawWorld`.
- Member `int m_test_light_count = render::testLightCount(std::getenv(render::k_test_lights_env))`, read once at construction.
- `drawExplosions`: for each drawn explosion, append `explosionLight(position in mm, {color.r, color.g, color.b}, explosionRadius(explosion) in mm, age_fraction)` when it has a value (colour before its alpha is set).
- `drawProjectiles`: for each live round that reaches the head draw, append `projectileLight(head, {color.r, color.g, color.b}, radius_mm, fade)` when it has a value. Flags, shockwave parts and beam-trail kinds emit nothing.
- While `playing` and `m_test_light_count > 0`: append `testLightGrid(m_test_light_count, bounds_focus)`.
- After `drawExplosions`, inside a `phase.emplace("render.local_lights")` scope: `lights = packLocalLights(m_local_lights, camera position, s.local_lights, map_select)`; pass `lights` to both `render` calls.
- Nothing is collected while not `playing`, so menus and map select draw as today.

### Numbers

All in `local_light.hpp` or `local_lights.hpp`; engineering choices, tuned in playtest, except where a source is named.

| Constant | Value | Source |
|---|---|---|
| `k_max_local_lights` | 128 | developer; `128 * 32 B = 4096 B`, SDL's `MAX_UBO_SECTION_SIZE` |
| `k_local_lights_default` | 32 | developer, until the measurement in `PLAN-local-lights-key` |
| `k_explosion_light_reach` | 2.0 | light radius per blast radius: 6 to 12 m over the weapon table's 3 to 6 m |
| `k_explosion_light_intensity` | 2.0 | engineering |
| `k_projectile_light_reach` | 25.0 | light radius per drawn radius: a 160 mm disc gives 4 m |
| `k_projectile_light_min_radius_mm` | 1500.0 | a 12 mm bullet would get 0.3 m; the floor keeps every round a light |
| `k_projectile_light_max_radius_mm` | 5000.0 | engineering |
| `k_projectile_light_intensity` | 0.8 | engineering |
| `k_test_light_side` | 12 | 12 x 11 cells hold 128 |
| `k_test_light_spacing_mm` | 4000.0 | below the radius, so several lights reach every fragment |
| `k_test_light_height_mm` | 1500.0 | engineering |
| `k_test_light_radius_mm` | 6000.0 | engineering |

### Public API sketch

`local_light.hpp`:

```cpp
/// \brief The most local lights one frame draws: the array size of `LocalLightFragUniforms` and of
///   the shaders' `LocalLights` block.
inline constexpr std::size_t k_max_local_lights = 128;
/// \brief The default of `FrameScene::local_lights`.
inline constexpr int k_local_lights_default = 32;

/// \brief A point light without shadow: a fragment within `radius_mm` of `position_mm` (world mm)
///   receives `color` (rgb times intensity, channels may exceed 1) times a falloff and a facing
///   weight (`localLightAt`).
struct LocalLight {
    Vec3d position_mm{};
    double radius_mm = 0.0;
    std::array<float, 3> color{};
};

/// \brief The fragment uniform block terrain.frag reads at slot 3 and structure.frag at slot 2,
///   std140-trivial (256 vec4, 4096 bytes).
/// \detail `position_radius[i]` = position in world mm (xyz) and radius in mm (w); `color[i]` =
///   (r, g, b, 0). The lights are entries `0 .. n-1`, each with radius > 0; every entry at or past
///   `n` is all zero, so the first radius <= 0 ends the list. There is no count field.
struct LocalLightFragUniforms {
    float position_radius[k_max_local_lights][4];
    float color[k_max_local_lights][4];
};
static_assert(sizeof(LocalLightFragUniforms) == 4096);
```

`local_lights.hpp`:

```cpp
/// \brief `rgb` scaled so its largest channel is 1, or nullopt when the largest channel is not
///   greater than 0 or any channel is not finite. Channel ratios are kept. Pure.
[[nodiscard]] std::optional<std::array<float, 3>> lightHue(std::array<float, 3> const& rgb);

/// \brief The light of an explosion at `centre_mm` drawn in `rgb`, with blast radius
///   `blast_radius_mm`, at `age_fraction` of its visual lifetime.
/// \detail nullopt when `age_fraction` is outside [0, 1) or not finite, when `blast_radius_mm <= 0`
///   and when `lightHue(rgb)` is nullopt. Otherwise position `centre_mm`, radius
///   `k_explosion_light_reach * blast_radius_mm`, colour `lightHue(rgb) *
///   k_explosion_light_intensity * (1 - age_fraction)`: brightest at age 0, strictly dimmer with
///   age, the radius constant over the lifetime. Pure.
[[nodiscard]] std::optional<LocalLight> explosionLight(Vec3d const& centre_mm,
                                                       std::array<float, 3> const& rgb,
                                                       double blast_radius_mm, float age_fraction);

/// \brief The light of a round whose head is drawn at `head_mm` in `rgb` with drawn radius
///   `drawn_radius_mm`, faded by `fade` (the round's out-of-map fade).
/// \detail nullopt when `fade <= 0` or not finite, when `drawn_radius_mm <= 0` and when
///   `lightHue(rgb)` is nullopt. Otherwise position `head_mm`, radius `clamp(
///   k_projectile_light_reach * drawn_radius_mm, k_projectile_light_min_radius_mm,
///   k_projectile_light_max_radius_mm)`, colour `lightHue(rgb) * k_projectile_light_intensity *
///   min(fade, 1)`. So the radius is non-decreasing in `drawn_radius_mm` and never outside the two
///   bounds. Pure.
[[nodiscard]] std::optional<LocalLight> projectileLight(Vec3d const& head_mm,
                                                        std::array<float, 3> const& rgb,
                                                        double drawn_radius_mm, float fade);

/// \brief How much `light` matters to a camera at `camera_mm`: `peak * radius_mm / max(distance,
///   radius_mm)`, `peak` the largest colour channel, `distance` from the camera to the light.
/// \pre `light.radius_mm > 0`; every field finite.
/// \detail Equals `peak` for a camera within the light's radius and falls as `1 / distance`
///   beyond it. Non-decreasing in `peak` and in `radius_mm`, non-increasing in `distance`. Pure.
[[nodiscard]] double localLightImportance(LocalLight const& light, Vec3d const& camera_mm);

/// \brief Packs the lights drawn this frame.
/// \detail `overview` packs none. Otherwise a light is dropped when its radius is not greater than
///   0, when its largest colour channel is not greater than 0 or when any of its fields is not
///   finite. `limit` is clamped to [0, k_max_local_lights]. When more than `limit` lights remain,
///   the `limit` with the greatest `localLightImportance` are kept, most important first (ties:
///   earlier in `lights` first); otherwise all remain in `lights` order. Kept light `i` fills
///   `position_radius[i]` and `color[i]` as `LocalLightFragUniforms` documents; every other entry
///   is zero. So `limit <= 0` and an empty span give an all-zero block. Pure.
[[nodiscard]] LocalLightFragUniforms packLocalLights(std::span<LocalLight const> lights,
                                                     Vec3d const& camera_mm, int limit,
                                                     bool overview);

/// \brief The local light the terrain and structure shaders add at a fragment: the written
///   definition of their `localLight` function. The fragment's colour is `base * (key + result)`
///   where today it is `base * key`.
/// \pre `normal` unit; `point_mm`, `camera_mm` and `block` finite.
/// \detail `m = normal`, negated when `dot(normal, camera_mm - point_mm) < 0`. Entries of `block`
///   are read from index 0 up to, not including, the first whose radius is `<= 0` (all
///   `k_max_local_lights` when none is). Per entry with position `x`, radius `r`, colour `c`:
///   `d = |x - point_mm|`; it adds nothing when `d >= r`; otherwise `c * (1 - (d/r)^2)^2 * facing`
///   with `facing = 0.5 + 0.5 * dot(m, (x - point_mm) / d)` for `d > 0` and 1 for `d == 0`. The
///   result is the per-channel sum, in float. So an all-zero block gives (0, 0, 0); a light in the
///   fragment's own plane gives half of what the same light gives straight above it at that
///   distance; a light straight behind the seen side gives 0; and the result does not change when
///   `normal` is negated. Pure.
[[nodiscard]] std::array<float, 3> localLightAt(LocalLightFragUniforms const& block,
                                                Vec3d const& point_mm, Vec3d const& normal,
                                                Vec3d const& camera_mm);

/// \brief The environment variable that adds test lights to every played 3D frame.
inline constexpr char const* k_test_lights_env = "UNBOUND_TEST_LIGHTS";

/// \brief The number of test lights `value` (the variable's value, null when unset) asks for: the
///   integer it spells when the whole string is a decimal integer in [0, k_max_local_lights],
///   else 0 (null, empty, other characters, a sign, out of range). Pure.
[[nodiscard]] int testLightCount(char const* value);

/// \brief `count` test lights on a grid around `centre_mm`, for measuring and for pictures.
/// \detail `count` is clamped to [0, k_max_local_lights]. Light `i` has column `i %
///   k_test_light_side` and row `i / k_test_light_side`, position `centre_mm + ((column - 5.5) *
///   k_test_light_spacing_mm, (row - 5.5) * k_test_light_spacing_mm, k_test_light_height_mm)`,
///   radius `k_test_light_radius_mm` and colour red (1, 0.25, 0.1), green (0.2, 1, 0.3) or blue
///   (0.2, 0.4, 1) for `i % 3` 0, 1, 2. So the first `n` lights of a larger grid are the grid of
///   `n`, no two lights share a position, and every light passes `packLocalLights`' drop rule.
///   Pure.
[[nodiscard]] std::vector<LocalLight> testLightGrid(int count, Vec3d const& centre_mm);
```

`renderer_api.hpp`, in `FrameScene` beside `glow_percent`:

```cpp
    /// The most local lights (render/local_light.hpp) the 3D view draws this frame, clamped to
    /// [0, 128] by the renderer; 0 draws none, and terrain and structures then draw exactly as
    /// they do without local lights. The default equals `render::k_local_lights_default`.
    int local_lights = 32;
```

`TerrainRenderer::render` and `StructureRenderer::render`: the added parameter, documented as "`lights` is pushed as fragment uniform slot 3 (structure: 2) for every draw this frame (the shader's `LocalLights` block)".

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:api` | 197 | one `FrameScene` field; sequencing step 2, alone |
| `//src/unbound/render:glow_tuning` | 72 | one comment; step 6 |
| `//src/unbound/render:structure_renderer` | 15 | `render` signature |
| `//src/unbound/render:terrain_renderer` | 14 | `render` signature |
| `//src/unbound/render:backend_3d` | 12 | `renderer3d_impl.cpp` |
| `:local_light`, `:local_lights` | new | leaves |

Size: 13 source files plus two `.spv` and one scene script, one module (`render`) plus the script under `tools/`; about 100 coder turns.
Thrusters and the config key are separate plans because they add `entity_effects` and four more modules.

### Derived data

- `shaders/terrain.frag.spv`, `shaders/structure.frag.spv`: regenerated in step 3 (`tools/shaders/recompile.sh`); `tools/shaders/recompile.sh --check` must pass.
- Scene pictures that show a round or an explosion change (light on the ground); no test pins their pixels as far as `tools/scene_viewer/*_test.cc` shows (only `scene_viewer_smoke_test.cc` names a picture file). In scope as the art baseline, not as a fix.
- STATUS.md render section and MAP.md's render entry: the orchestrator adds `local_light`, `local_lights`.
- No hold table, layout, baked map, kernel hash, snapshot version or replay format is touched.

## Acceptance criteria

- `sizeof(LocalLightFragUniforms) == 4096` is asserted in `local_light.hpp`, and both shaders declare `LocalLights` with two `vec4[128]` and no other member.
- `terrain.frag` and `structure.frag` contain the same `localLight` function and use it only as `lit = base * (vec3(light) + localLight(v_world_pos, n, u.camera_pos_mm.xyz))`; no other line of their `main` changes.
- `terrain_renderer.cpp` creates its fragment shader with 4 uniform buffers and pushes the light block at slot 3 after each of its four pipeline binds; `structure_renderer.cpp` uses 3 and slot 2 in `draw_runs`.
- `renderer3d_impl.cpp` appends a light for every explosion `drawExplosions` draws and for every round whose head `drawProjectiles` draws, for no flag, shockwave part or beam-trail round, and passes the block `packLocalLights(m_local_lights, camera, s.local_lights, map_select)` to both renderers.
- With `FrameScene::local_lights == 0`, and in map select, both renderers receive an all-zero block.
- `UNBOUND_TEST_LIGHTS` is read once, at construction of the 3D backend, through `testLightCount`; unset, it adds no light.
- `tools/shaders/recompile.sh --check` passes.
- The comment on `k_bloom_threshold` says that a surface under a local light may exceed the threshold and bloom.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `local_light.hpp`, `local_lights.hpp` and `renderer_api.hpp` only.

- `lightHue`: a colour with one largest channel (that channel becomes 1, ratios kept); equal channels; black and a negative-only colour (nullopt); a non-finite channel (nullopt).
- `explosionLight`: age 0 (brightest), two ages inside (strictly dimmer later, same radius), age just below 1 (a value), age 1 and above, negative, NaN (nullopt); blast radius 0 and negative (nullopt); black colour (nullopt); radius equals the reach constant times the blast radius; position equals the centre.
- `projectileLight`: a drawn radius small enough for the lower bound, one between, one large enough for the upper bound (radius equals the named bound or the product); monotone in drawn radius; `fade` 1, between 0 and 1 (colour scales with it), above 1 (as 1), 0, negative, NaN (nullopt); drawn radius 0 (nullopt).
- `localLightImportance`: camera inside the radius (equals the peak channel), outside (smaller, falling with distance), monotone in peak and radius.
- `packLocalLights`:
  - empty span, `limit` 0, negative `limit`, `overview` true: all-zero block.
  - fewer lights than `limit`: input order kept, entries after them zero.
  - more lights than `limit`: exactly `limit` entries with radius > 0, the most important first, a tie resolved by input order; a far bright light against a near dim one in both orders.
  - `limit` above 128 with 129 lights: 128 entries.
  - dropped inputs: radius 0, negative radius, black colour, a NaN position; they take no slot and do not end the list early.
  - field layout: position xyz and radius in `position_radius[i]`, colour in `color[i]`, fourth colour float 0.
- `localLightAt`:
  - all-zero block: zero.
  - one light straight above a floor point at distances just inside the radius (positive), at the radius and beyond (zero), at distance 0 (the full colour).
  - the falloff relation at half the radius: `(1 - 0.25)^2` of the colour, for the light straight above.
  - a light in the fragment's plane gives half the straight-above value at the same distance; a light straight behind the seen side gives 0.
  - negating `normal` leaves the result unchanged; moving the camera to the other side of the surface swaps which side is lit.
  - two lights add per channel; an entry after a zero-radius entry is ignored.
  - round trip: `localLightAt(packLocalLights({light}, camera, 1, false), ...)` equals the single-light value.
- `testLightCount`: null, empty, `"0"`, `"1"`, `"128"` (the value); `"129"`, `"-1"`, `"+3"`, `"12a"`, `" 5"` (0).
- `testLightGrid`: count 0 and negative (empty), 1, 128, 200 (128 lights); prefix property (the first n of a larger grid); all positions distinct; every light survives `packLocalLights` with `limit` 128; the centre shifts every position by the same vector.
- `FrameScene{}.local_lights == k_local_lights_default`.
- Smoke: lights from `explosionLight` and `projectileLight` for one blast and three rounds, packed with `limit` 2 for a camera at the blast, then `localLightAt` on a floor point under the blast is non-zero and at a point farther than every radius is zero.
- Not to test: the values of the tuning constants (reach, intensity, radii, spacing, the three test colours), the shader text, GPU output, the order of private members, `m_local_lights`.

## Playtest steps

**P-REN-106 Explosions and rounds light the ground.**
Settings: 3D view, `glow_percent` 100, default graphics config. Maps: one with a dark sky colour or a tunnel (`cave`), and `rolling_hills` in daylight. Fire discs and mortars at the ground and at a wall from 10 to 30 m; fire a disc along a slope; throw a grenade into the tunnel.
- Correct: for the life of the blast a patch of ground and wall around it takes the blast's colour and fades with it; a disc drags a small coloured pool along the slope under it; inside the tunnel the walls light up on the side facing the blast. On the daylit map the effect is visible but modest.
- Wrong: nothing changes on the ground; the light sits at a different place than the blast; a hard-edged disc of light; the far side of a hill lit as brightly as the near side; light flickering on and off while rounds are in flight (more than 32 lights compete).
- Over-corrected: the ground under every blast clips to white and blooms into a ball that hides the fight; chaingun fire turns the whole slope into a strobe.
Then run once with `UNBOUND_TEST_LIGHTS=32 ./play` on `rolling_hills`: a 12-wide grid of red, green and blue pools 4 m apart follows the player, on terrain and on any structure inside it.

## Sequencing

Each step builds on its own and leaves `tools/run_tests.sh` green. No step overlaps `PLAN-mesh-lod` or the thruster plans outside `renderer3d_impl.cpp`; the orchestrator orders merges on that file.

1. `local_light.hpp`, `local_lights.hpp`, `local_lights.cpp` and the targets `:local_light` and `:local_lights` in `render/BUILD.bazel`.
2. `FrameScene::local_lights` in `renderer_api.hpp`. One commit, nothing else in it.
3. One commit: the `LocalLights` block and `localLight` in both shaders, regenerated `.spv`, the `render` parameter and slot in both renderers, and `renderer3d_impl.cpp` passing a value-initialised `LocalLightFragUniforms`. The shader, its `num_uniform_buffers` and the call site cannot be split; the picture is unchanged.
4. `renderer3d_impl.cpp`: `m_local_lights`, the appends in `drawExplosions` and `drawProjectiles`, `packLocalLights` under the `render.local_lights` scope.
5. `renderer3d_impl.cpp`: `m_test_light_count` and the grid append.
6. The `k_bloom_threshold` comment; `tools/scene_viewer/scenes/local_lights_a_world.sh`.

The scene script (header comment in the style of `disc_glow_a_flight.sh`, stating correct and wrong as in P-REN-106) runs, at 1280x720:

```sh
bazel-bin/tools/scene_viewer/scene_viewer --out "$out/disc_side" --suit heavy \
    --weapons "sword,pistol,disc_launcher_s,disc_launcher_m,disc_launcher_l" \
    --camera side --distance 6000 --size 1280x720 \
    --do "switch:4@0,fire@1000" --at 990,1010,1030,1060
UNBOUND_TEST_LIGHTS=32 bazel-bin/tools/scene_viewer/scene_viewer --out "$out/grid_top" \
    --suit light --camera top --distance 20000 --size 1280x720 --do "jet:800@0" --at 300
```

and the same two with `--map flat`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed; the facing rule is algebra stated in `localLightAt` and pinned by the tester. No probe was run.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: the look and the strength numbers (P-REN-106); the fragment cost on the integrated GPU (measured in `PLAN-local-lights-key`); the CPU cost of packing (argued, not measured: one sort of the frame's lights); that `glslc` is on the coder's PATH; that `--camera top` with `--distance 20000` frames the whole grid.
