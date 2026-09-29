# PLAN-add-glow: HDR scene target and bloom for glowing elements (3D)

Status: ready
High pair: yes (a new render-pass architecture that every 3D pipeline goes through; review needs GPU/SDL_GPU care that pure tests cannot catch)
Backlog source: docs/backlog/add-glow.md ("investigate if we can get enable "glow" in the renderer. Idea: thrusters, projectile traces, shields etc. "shine". ... decide if and how to extend the engine to enable this")
Concept sources: csvs/unbound - armors - public summary.csv rows
",commonalities,"... furthermore all armors have a fair amount of emissive highlights."",
",style,"thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail."",
",modes,"when omnidirectional: round glowing 'shild' below feet, ..."";
csvs/unbound - hud.csv row ",colors,"... Emissives of armors/weapons can be locally modified in great detail. ..."" (context only: colour overrides are NOT this plan, see Out).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (2026-09-29, planning session): HDR scene target + threshold bloom (not fake halo geometry, no dynamic point lights in this plan); glowing set = thrusters, projectiles and trails, shield flash and overcharge rim, explosions and ski dish; 3D backend only; one graphics key `glow_percent` 0..200, default 100, 0 skips the bloom passes.

## Goal

The 3D view gets real glow: thrusters, projectiles, tracers, beam trails, explosions, the shield flash, the overcharge rim and the ski dish give off a soft coloured halo that spreads past their silhouette. The concept (armors CSV) calls for emissive thrusters that glow faintly when idle and brightly when firing, and a glowing ski disc. Glow is also the answer ISSUES "Night9 leftovers" (a) asks for: a shield flash that reads as light, not as a darkening. Everything that does not glow must look the same as today.

## Scope

- In:
  - The 3D scene renders into an offscreen `R16G16B16A16_FLOAT` target. A bloom chain (bright-pass, downsample, upsample) spreads every pixel brighter than 1.0 into a halo. A composite pass writes `clamp(scene + bloom)` to the swapchain (or the screenshot texture), and the ImGui HUD draws after the composite, un-bloomed.
  - `entity.frag` gets a per-draw emissive term (`glow`). Every `EntityRenderer::add*` takes an optional trailing `float glow` (default 0).
  - Glow levels for the elements in the table under Design / "Which draws glow". Nothing else glows.
  - Graphics config key `glow_percent` (0..200, default 100, applied live), `FrameScene::glow_percent`, and a scene-viewer flag `--glow-percent N`.
  - Pure, tested helpers: `glowPeak`, `glowForAlpha`, `glowStrength`, `bloomMipChain`.
- Out (non-goals and follow-ups, see the last section):
  - Dynamic point lights (thrusters or explosions lighting terrain and suits).
  - Tonemapping, sRGB or exposure changes. Non-glowing pixels are clamped as today.
  - A 2D-backend glow.
  - Colour overrides for emissives (backlog NEXT--4).
  - Glow on anything not in the table (weapon bodies, visors, marker laser, trajectory tube, melee trail, grapple, backfire dome, deployables at rest).
  - The smoke-trail particles (ISSUES "Smoke trail").
  - MSAA.

## Current state

- `src/unbound/render/gpu_context.{hpp,cpp}` (`:gpu_context`, deps SDL3 and ImGui only). `renderFrame(clear_color, scene_draw, screenshot_out)` runs one render pass that clears color and depth, calls `scene_draw`, then `ImGui_ImplSDLGPU3_RenderDrawData` in the same pass. The color target is:
  - the swapchain texture (`B8G8R8A8_UNORM`, SDR, `colorTargetFormat()`);
  - or `m_screenshot_texture` when a screenshot is requested (then blitted to the swapchain);
  - or `m_screenshot_texture` alone when the window is `SDL_WINDOW_HIDDEN` (the scene viewer's headless mode).

  Depth is `k_depth_format = D32_FLOAT`, recreated lazily on a size change.
- `src/unbound/render/renderer3d_impl.cpp` is the only owner of `GpuContext`. Lines ~187-206 build every scene renderer with `m_gpu->colorTargetFormat()`: terrain, structure, entity, star, skybox, spawn_zones, bounds_grid. The `renderFrame` call (~L1352) passes the clear colour `(20,20,30)/255` and a lambda that draws skybox, stars, terrain, structures, spawn zones, entities and the bounds grid.
- Lighting: one fixed directional key light, duplicated in `shaders/terrain.frag` and `shaders/entity.frag` (`k_ambient 0.65 + k_diffuse 0.35 * lambert`, so ≤ 1.0). No emissive term exists. Every translucent pipeline uses straight alpha (`SRC_ALPHA, ONE_MINUS_SRC_ALPHA`), and every colour source is in [0,1]. Hence **no pixel of today's scene exceeds 1.0**, which is what makes a threshold of 1.0 select exactly the glowing draws.
- `src/unbound/render/entity_renderer.{hpp,cpp}`: `add*` calls fill per-frame lists of `PendingDraw` (with `float color[4]`). `render()` pushes `EntityVertUniforms` (vertex slot 0) and `EntityFragUniforms` (fragment slot 0, one vec4) from `entity_shader_uniforms.hpp`, which `spawn_zone_renderer.cpp` also pushes.
- Draw sites of the glowing elements:
  - `entity_effects.cpp` `addThrusters`: outlet sphere idle is `addTranslucentSphere` at `k_thruster_outlet_idle_alpha` (0.35); outlet firing is `addSphere` whitened. Flames are `addTranslucentOrientedCone` at `k_thruster_flame_alpha` (0.55), or `k_thruster_dash_flame_alpha` (1.0) while `dashFlashActive`. The backfire is `addTranslucentSphere`.
  - `entity_effects.cpp` `addSkiDish` is `addTranslucentDish` at `draw->alpha` (≤ `k_ski_dish_alpha` 0.45).
  - `renderer3d_impl.cpp`:
    - shield flash shell: `addTranslucentCapsule` with `agentShieldShellColor` (alpha ≤ `k_shield_flash_peak_alpha` 1.0), for remote agents (~L1237) and the ego (~L1281);
    - overcharge rim: `addOutlineCapsule` with `k_overcharge_shell_color` (alpha `k_overcharge_outline_alpha` 0.85), same two places;
    - `drawBeamTrail` (`addTranslucentOrientedCylinder`, alpha fades from 1);
    - `drawTracer` (cones or spheres, alpha ≤ 1);
    - `drawProjectiles` heads (every head draw in that function, opaque or translucent);
    - `drawExplosions` (`addTranslucentSphere`, alpha `1 - age_fraction`).
- Shaders are GLSL under `src/unbound/render/shaders/` with checked-in `.spv`, regenerated by `tools/shaders/recompile.sh` (`glslc` is on PATH here). Each is wrapped by `glsl_shader(...)` in `src/unbound/render/BUILD.bazel`. SDL_GPU SPIR-V conventions: fragment samplers are `set = 2`, fragment uniforms `set = 3`, vertex uniforms `set = 1`.
- Config: `src/unbound/config/game_config.hpp` (`GameConfig`) and `game_config_fields.cpp` (the `IntField{member,min,max}` table, `ConfigSection::k_graphics`). An out-of-range or malformed value keeps the default and adds a warning. `configs/default.graphics.cfg` must list every graphics key exactly once (`default_config_files_test.cc`). `FrameScene` lives in `src/unbound/render/renderer_api.hpp`; `suit_model` is the precedent for a live graphics setting that `main.cpp` (~L3047) copies from config each frame.
- Scene viewer: `tools/scene_viewer/scene_script.{hpp,cpp}` `parseSceneArgs`. `--suit-model` is the precedent for a flag that lands in `SceneScript` and is copied into `FrameScene` (`scene_viewer.cpp` ~L661).
- Dependency rules: `scripts/dependency_rules.txt` keeps `render` at target granularity (every `render:<target> -> render:<target>` edge is listed). ISSUES notes that `scripts/dependency-graph.sh --check` is already red on main for 11 unrelated render edges.
- ISSUES touched:
  - "Night9 leftovers" (a): the shield flash reads as a darkening; this plan makes it emit.
  - "Lighting beyond one directional light": unchanged; point lights stay a follow-up.
  - "Arm-alternatives leftovers" (a2): the ego's beam fills the right-centre quadrant; glow makes this more visible, see Playtest.

## Design

### Frame structure (after this plan)

`GpuContext::renderFrame(clear_color, glow_strength, scene_draw, screenshot_out)`:

1. **Scene pass.** Target `m_scene_color_texture`: format `k_scene_color_format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT`, usage `COLOR_TARGET | SAMPLER`, window-sized, recreated lazily on a size mismatch exactly like the depth texture. Load op CLEAR with `clear_color`, depth cleared to 1.0. `scene_draw` records into it. No ImGui here.
2. **Bloom passes**, only when `glow_strength > 0` and `bloomMipChain(w, h)` is non-empty (`BloomRenderer::renderBloom`):
   - Level 0 is filled by the downsample shader reading the scene texture, with the bright-pass applied **per tap**: `bright(c) = c * max(maxc(c) - k_bloom_threshold, 0) / max(maxc(c), 1e-4)`. Applying it per tap keeps one-pixel tracers.
   - Levels 1..n-1 each downsample the previous level, threshold uniform 0 (a pass-through).
   - Then the upsample runs from level n-1 up to level 0. Each step draws level i+1, tent-filtered, into level i with additive blend (`ONE, ONE`), on top of level i's own downsample result (load op LOAD).
   - Level 0 ends up holding the bloom.
   - Each level is its own `SDL_GPUTexture` (`k_scene_color_format`, `COLOR_TARGET | SAMPLER`), never a mip of one texture, so no pass samples the texture it renders into. One render pass per step. One linear clamp-to-edge sampler.
3. **Composite + HUD pass.** Target: the color target `renderFrame` uses today (swapchain, screenshot texture, or the hidden-window screenshot texture), load op DONT_CARE, no depth.
   - The composite pipeline draws one fullscreen triangle: `out = vec4(clamp(scene.rgb + bloom.rgb * bloom_gain, 0, 1), 1)`, where `bloom_gain = glow_strength * k_bloom_intensity / chain_size`. When bloom is skipped, the bloom texture is a 1x1 black texture and `bloom_gain` is 0.
   - Then `ImGui_ImplSDLGPU3_RenderDrawData` in the same pass.
   - Screenshot blit and download are unchanged after this pass.

Filters (decided):
- Downsample: the 13-tap filter (Jimenez 2014, "Next generation post processing in Call of Duty: Advanced Warfare"). Taps at offsets {0, ±1, ±2} source texels. Weights: 0.125 for the centre box of 4 half-texel taps, 0.03125 for the 4 corners at ±2, 0.0625 for the 4 edge midpoints at ±2 and the centre tap.
- Upsample: the 9-tap 3x3 tent, radius 1 source texel, weights 1/16 · [1 2 1; 2 4 2; 1 2 1].

Fullscreen triangle: `shaders/fullscreen.vert` has no vertex buffer and derives positions from `gl_VertexIndex`: (-1,-1), (3,-1), (-1,3). NDC is y-up on every backend (`camera3d.hpp` header) and texture row 0 is the top of the image, so `uv = vec2(0.5 * ndc.x + 0.5, 0.5 - 0.5 * ndc.y)`. Do not flip anything else.

`R16G16B16A16_FLOAT` as a blendable colour attachment with linear sampling is a mandatory Vulkan format feature, so the Linux and Windows (Vulkan via SDL_GPU, SPIR-V) paths both have it; no fallback path.

### The emissive term

`shaders/entity.frag` `FragParams` becomes `{ vec4 color; vec4 glow; }`, where `glow.x` is the emissive peak before alpha and yzw are unused.

```
float peak_channel = max(max(u.color.r, u.color.g), u.color.b);
vec3 emissive = peak_channel > 0.0 ? u.color.rgb / peak_channel * u.glow.x : vec3(0.0);
out_color = vec4(u.color.rgb * (k_ambient + k_diffuse * lambert) + emissive, u.color.a);
```

- **Hue-normalised**: a dark effect colour glows as strongly as a bright one of the same hue. Emissive brightness is set by `glow`, not by the colour's value.
- With `glow = 0` the output equals today's formula exactly.
- Straight-alpha blending multiplies the whole source by `a`, so the glow fades with the draw's alpha (tracers, beams, explosions and the shield flash fade their halo for free).

`EntityFragUniforms` (`entity_shader_uniforms.hpp`) mirrors it: `float color[4]; float glow[4];` with `static_assert(sizeof == 32)`. `spawn_zone_renderer.cpp` pushes `glow = {0,0,0,0}`. Every `EntityRenderer::add*` gains a trailing parameter `float glow = 0.0f`, stored in `PendingDraw::glow`. Calls with `glow <= 0` behave exactly as today.

### Glow levels and what glows

Leaf `src/unbound/render/glow_tuning.hpp` (`:glow_tuning`, header-only, no deps) holds the data. `src/unbound/render/glow.hpp` / `glow.cpp` (`:glow`, pure, deps `:glow_tuning` only) holds the functions.

Glow is specified as the **peak**: the emissive amount in the brightest channel of the blended pixel over black at the element's nominal alpha. It equals `alpha * glow`. A call site passes `glowForAlpha(level, nominal_alpha)`, which returns `glowPeak(level) / nominal_alpha`. The halo therefore has the level's size at the element's steady alpha and fades with any alpha below it.

| Constant (glow_tuning.hpp) | Value | Source |
|---|---|---|
| `k_bloom_threshold` | 1.0f | Engineering: the max any non-emissive pixel reaches today (Current state), so only emissive draws bloom |
| `k_glow_peak_faint` | 1.25f | Engineering: a quarter unit over threshold, a small halo ("slightly glowing", armors CSV style row) |
| `k_glow_peak_bright` | 2.0f | Engineering: one full unit over threshold ("brightly when active") |
| `k_glow_peak_flash` | 3.0f | Engineering: two units, for short-lived flashes |
| `k_bloom_intensity` | 1.0f | Engineering starting point, tuned in playtest |
| `k_bloom_min_mip_side_px` | 8 | Engineering: below 8 px a level adds no visible spread |
| `k_bloom_max_mips` | 6 | Engineering: the last level at 1/64 of the window gives a halo tail of roughly 1/10 of the screen height, the same at 720p and 1080p |
| `k_glow_percent_default` / `k_glow_percent_max` | 100 / 200 | Developer decision 2026-09-29 |

Which draws glow (level constants in `glow_tuning.hpp`, nominal alpha from the named existing constant):

| Element | Draw site | Level constant = value | Nominal alpha |
|---|---|---|---|
| Thruster outlet, idle | `addThrusters` translucent sphere | `k_glow_thruster_outlet_idle = k_faint` | `k_thruster_outlet_idle_alpha` |
| Thruster outlet, firing | `addThrusters` opaque sphere | `k_glow_thruster_outlet_firing = k_bright` | 1.0 |
| Thruster flame | `addThrusters` cones | `k_glow_thruster_flame = k_bright` | `k_thruster_flame_alpha` |
| Thruster flame, dash | same, while `dashFlashActive` | `k_glow_thruster_dash_flame = k_flash` | `k_thruster_dash_flame_alpha` |
| Projectile head | every head draw in `drawProjectiles` | `k_glow_projectile_head = k_bright` | 1.0 |
| Projectile tracer | `drawTracer` cones and streak spheres | `k_glow_projectile_tracer = k_bright` | 1.0 |
| Beam trail | `drawBeamTrail` | `k_glow_beam_trail = k_bright` | 1.0 |
| Explosion | `drawExplosions` | `k_glow_explosion = k_flash` | 1.0 |
| Shield flash shell | both `agentShieldShellColor` sites | `k_glow_shield_flash = k_flash` | `k_shield_flash_peak_alpha` |
| Overcharge rim | both `addOutlineCapsule` sites | `k_glow_overcharge_rim = k_bright` | `k_overcharge_outline_alpha` |
| Ski dish | `addSkiDish` | `k_glow_ski_dish = k_faint` | `k_ski_dish_alpha` |

The backfire dome, thruster bodies and every other draw pass no glow (default 0). Ego and remote agents are treated alike.

### Config and plumbing

- `GameConfig::glow_percent` (int, default 100). The field is `{"glow_percent", ConfigSection::k_graphics, IntField{&GameConfig::glow_percent, 0, 200}}`, placed after `suit_model`. Add `glow_percent = 100` to `configs/default.graphics.cfg` after `suit_model`. `config` may not depend on `render` (MAP.md), so the config side spells 100 and 200 as literals. They are the same numbers as `k_glow_percent_default` / `k_glow_percent_max`, and both come from the developer decision above. Out of range keeps the default through the existing `IntField` behaviour.
- `FrameScene::glow_percent` (int, default 100): "Bloom strength in percent for this frame (`graphics` config `glow_percent`, applied live); 0 skips the bloom passes; the 2D backend ignores it." `main.cpp` sets `scene.glow_percent = config.glow_percent;` next to `scene.suit_model`.
- `renderer3d_impl.cpp` passes `render::glowStrength(s.glow_percent)` to `renderFrame`, and builds every scene renderer with `render3d::k_scene_color_format` instead of `m_gpu->colorTargetFormat()`. ImGui keeps the swapchain format.
- `SceneScript::glow_percent` (int, default 100); flag `--glow-percent N`, integer 0..200. Anything else returns `"invalid --glow-percent '<v>'"`. `scene_viewer.cpp` copies it into `FrameScene` next to `suit_model`.
- No key binding (KEYS.md unchanged). No wire or map format change. No sim change: `stepWorld` and every `physics`/`world` file stay untouched.

### Modules, files, edges

New files:
- `render/glow_tuning.hpp` (`:glow_tuning`)
- `render/glow.hpp`, `render/glow.cpp`, `render/glow_test.cc` (`:glow`, `:glow_test`)
- `render/bloom_renderer.hpp`, `render/bloom_renderer.cpp` (`:bloom_renderer`, deps `:glow`, `:gpu_context`'s SDL deps, and the shader targets `:fullscreen_vert`, `:bloom_downsample_frag`, `:bloom_upsample_frag`, `:bloom_composite_frag`)
- `shaders/fullscreen.vert`, `shaders/bloom_downsample.frag`, `shaders/bloom_upsample.frag`, `shaders/bloom_composite.frag`, each with its `.spv`

To avoid a cycle, `BloomRenderer` does not include `gpu_context.hpp`: it takes the format as a parameter, and `GpuContext` owns a `std::optional<BloomRenderer>`. The `k_scene_color_format` constant lives in `bloom_renderer.hpp` and `gpu_context.hpp` re-exports it by including it.

New edges, added to `scripts/dependency_rules.txt` with a `# PLAN-add-glow` comment:
- `render:gpu_context -> render:bloom_renderer`
- `render:bloom_renderer -> render:glow`
- `render:glow -> render:glow_tuning`
- `render:entity_effects -> render:glow`
- `render:entity_effects -> render:glow_tuning`
- `render:backend_3d -> render:glow`
- `render:backend_3d -> render:glow_tuning`

`render:gpu_context -> render:bloom_renderer` is the only new target that `gpu_context` reaches.

No edge into `physics`/`world`; `config` gains no edge. The 2D backend gains nothing.

### Public API sketch

`src/unbound/render/glow_tuning.hpp`:

```cpp
namespace unbound::render {

/// \brief How strongly a draw glows: none, a faint halo, a bright halo, or a short-lived flash.
enum class GlowLevel : std::uint8_t { k_none, k_faint, k_bright, k_flash };

inline constexpr float k_bloom_threshold = 1.0f;
inline constexpr float k_glow_peak_faint = 1.25f;
inline constexpr float k_glow_peak_bright = 2.0f;
inline constexpr float k_glow_peak_flash = 3.0f;
inline constexpr float k_bloom_intensity = 1.0f;
inline constexpr int k_bloom_min_mip_side_px = 8;
inline constexpr int k_bloom_max_mips = 6;
inline constexpr int k_glow_percent_default = 100;
inline constexpr int k_glow_percent_max = 200;

inline constexpr GlowLevel k_glow_thruster_outlet_idle = GlowLevel::k_faint;
inline constexpr GlowLevel k_glow_thruster_outlet_firing = GlowLevel::k_bright;
inline constexpr GlowLevel k_glow_thruster_flame = GlowLevel::k_bright;
inline constexpr GlowLevel k_glow_thruster_dash_flame = GlowLevel::k_flash;
inline constexpr GlowLevel k_glow_projectile_head = GlowLevel::k_bright;
inline constexpr GlowLevel k_glow_projectile_tracer = GlowLevel::k_bright;
inline constexpr GlowLevel k_glow_beam_trail = GlowLevel::k_bright;
inline constexpr GlowLevel k_glow_explosion = GlowLevel::k_flash;
inline constexpr GlowLevel k_glow_shield_flash = GlowLevel::k_flash;
inline constexpr GlowLevel k_glow_overcharge_rim = GlowLevel::k_bright;
inline constexpr GlowLevel k_glow_ski_dish = GlowLevel::k_faint;

}  // namespace unbound::render
```

`src/unbound/render/glow.hpp`:

```cpp
namespace unbound::render {

/// \brief The emissive peak of `level`: the brightest channel's emissive amount of a draw at its
///   nominal alpha, over black.
/// \detail `k_none` returns 0. `k_faint`, `k_bright` and `k_flash` return `k_glow_peak_faint`,
///   `k_glow_peak_bright` and `k_glow_peak_flash`. These are strictly increasing in that order, and every level
///   other than `k_none` has a peak strictly greater than `k_bloom_threshold` (it blooms).
[[nodiscard]] float glowPeak(GlowLevel level);

/// \brief The per-draw `glow` value (EntityRenderer's trailing parameter) that gives a draw of
///   nominal alpha `nominal_alpha` the emissive peak of `level`: `glowPeak(level) / nominal_alpha`,
///   so `nominal_alpha * glowForAlpha(level, nominal_alpha) == glowPeak(level)`.
/// \detail Total over its inputs. `k_none` returns 0 for every alpha. `nominal_alpha <= 0` (or
///   NaN) returns 0 (such a draw is invisible). `nominal_alpha > 1` is treated as 1. For fixed
///   `level != k_none` the result is non-increasing in `nominal_alpha` over (0, 1].
[[nodiscard]] float glowForAlpha(GlowLevel level, float nominal_alpha);

/// \brief The bloom strength multiplier for a `glow_percent` setting: `percent / 100`, with
///   `percent` clamped to [0, k_glow_percent_max] first.
/// \detail 0 means "no glow" (the renderer skips the bloom passes). 100 returns 1, the maximum
///   returns `k_glow_percent_max / 100`. Negative inputs return 0; inputs above the maximum return the
///   maximum's value. Non-decreasing in `percent`.
[[nodiscard]] float glowStrength(int glow_percent);

/// \brief One level of the bloom chain, in pixels.
struct BloomMipSize {
    int width = 0;
    int height = 0;
    friend bool operator==(BloomMipSize const&, BloomMipSize const&) = default;
};

/// \brief The bloom chain's level sizes for a `width` x `height` scene target, largest first.
/// \detail Level 0 is `(ceil(width / 2), ceil(height / 2))`. Each next level is the ceil-half of
///   the previous one in both dimensions. A level is appended only while both of its sides are
///   `>= k_bloom_min_mip_side_px`, and at most `k_bloom_max_mips` levels are returned. So the
///   result is empty when `width` or `height` is `<= 0`, or when level 0's shorter side is below
///   `k_bloom_min_mip_side_px` (the renderer then skips bloom). Every window whose shorter side
///   is at least `k_bloom_min_mip_side_px << k_bloom_max_mips` (512 px, so 1280x720 and
///   1920x1080) gets exactly `k_bloom_max_mips` levels, so the halo covers the same fraction of
///   the screen at every such resolution.
[[nodiscard]] std::vector<BloomMipSize> bloomMipChain(int width, int height);

}  // namespace unbound::render
```

`src/unbound/render/entity_shader_uniforms.hpp` (changed):

```cpp
/// \brief Mirrors `shaders/entity.frag`'s fragment uniform block: `color` (rgba, straight alpha)
///   and `glow` (x: emissive peak before alpha, the value `glowForAlpha` returns; y, z, w unused
///   and zero). With `glow[0] == 0` the shader's output equals the unlit-plus-key-light colour of
///   before PLAN-add-glow.
struct EntityFragUniforms {
    float color[4];
    float glow[4];
};
static_assert(sizeof(EntityFragUniforms) == 32);
```

`src/unbound/render/entity_renderer.hpp` (changed): every `add*` gets a trailing `float glow = 0.0f`. The class comment gets one paragraph:

```cpp
/// ... Every add* takes a trailing `glow` (default 0): the emissive peak before alpha
///   (render/glow.hpp glowForAlpha). The entity shader adds `color.rgb / max(color.rgb) * glow` to
///   the lit colour, so a glowing draw can exceed 1.0 in the HDR scene target and the bloom pass
///   spreads it into a halo. `glow <= 0` draws exactly as without it.
```

`src/unbound/render/bloom_renderer.hpp` (new, GPU; not unit-tested):

```cpp
namespace unbound::render3d {

/// \brief Format of the HDR scene target and every bloom level: every scene pipeline is built
///   against it, never against the swapchain format.
inline constexpr SDL_GPUTextureFormat k_scene_color_format =
    SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;

class BloomRenderer {
   public:
    /// \brief Creates the downsample, upsample (additive) and composite pipelines, the linear
    ///   clamp sampler and a 1x1 black texture. The composite pipeline targets `output_format`
    ///   (the swapchain format).
    /// \pre `device` outlives this renderer.
    /// \throws std::runtime_error on any GPU-object creation failure.
    BloomRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat output_format);

    /// \brief Records the bright-pass/downsample and upsample passes over `scene_hdr`
    ///   (`width` x `height`, format k_scene_color_format) into `cmd`, outside any render pass.
    ///   Returns the level-0 texture holding the bloom, or nullptr when
    ///   `render::bloomMipChain(width, height)` is empty (nothing recorded).
    /// \detail Level textures are (re)created when the chain for this size differs from the last
    ///   one. Level 0 uses threshold `k_bloom_threshold` per tap; later levels pass through.
    SDL_GPUTexture* renderBloom(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* scene_hdr,
                                std::uint32_t width, std::uint32_t height);

    /// \brief Draws the fullscreen composite into `pass` (already begun on the output target):
    ///   `clamp(scene + bloom * bloom_gain, 0, 1)`, alpha 1. `bloom == nullptr` uses the black
    ///   texture.
    void composite(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, SDL_GPUTexture* scene_hdr,
                   SDL_GPUTexture* bloom, float bloom_gain);

    /// \brief Number of levels of the most recent renderBloom call (0 if it recorded nothing).
    [[nodiscard]] int levelCount() const;
};

}  // namespace unbound::render3d
```

`src/unbound/render/gpu_context.hpp` (changed):

```cpp
/// \brief Acquires a command buffer and the swapchain texture, renders the scene into the HDR
///   scene target, applies bloom, composites to the output target, draws ImGui, submits.
/// \pre Call after `ImGui::Render()`.
/// \detail Pass 1 clears the HDR scene target (k_scene_color_format) to `clear_color` and depth
///   to 1.0, then runs `scene_draw`. When `glow_strength > 0`, the bloom passes follow. Pass 2
///   composites `clamp(scene + bloom * glow_strength * k_bloom_intensity / levels, 0, 1)` into
///   the output target, then draws the ImGui data (the HUD is never bloomed). The output target
///   is the swapchain, the screenshot texture, or (hidden window) the screenshot texture, as
///   before. Screenshot capture, the minimized-window skip and the hidden-window path behave as
///   before. The HDR, depth and bloom textures are recreated when the target size changes.
///   `glow_strength <= 0` records no bloom pass.
void renderFrame(SDL_FColor clear_color, float glow_strength, SceneDraw const& scene_draw = {},
                 std::vector<std::uint8_t>* screenshot_out = nullptr);
```

`src/unbound/config/game_config.hpp` (changed): `int glow_percent = 100;` documented as "Bloom strength of the 3D view in percent, 0 (off, bloom passes skipped) to 200; graphics section; applies live. Out-of-range or non-integer values keep the default and warn."

`src/unbound/render/renderer_api.hpp` `FrameScene` (changed): `int glow_percent = 100;` with the doc line from "Config and plumbing".

`tools/scene_viewer/scene_script.hpp` `SceneScript` (changed):

```cpp
/// `--glow-percent N` (PLAN-add-glow): the 3D bloom strength copied into
///   `FrameScene::glow_percent`, an integer in [0, 200]; anything else (out of range,
///   non-integer, empty) is a parse error `"invalid --glow-percent '<v>'"`. Defaults to 100, the
///   game's default.
int glow_percent = 100;
```

## Acceptance criteria

1. `bazel build //...` and `bazel test //...` pass. `tools/shaders/recompile.sh --check` exits 0 (every `.spv`, including `entity.frag.spv` and the four new shaders, matches its GLSL).
2. `glow.hpp` / `glow_tuning.hpp` exist as sketched, with `:glow` depending only on `:glow_tuning`. `glow_test` covers the Test contract below.
3. `EntityFragUniforms` is 32 bytes with `color` then `glow`. `entity.frag`'s `FragParams` matches it. `spawn_zone_renderer.cpp` pushes glow 0.
4. With `glow = 0`, `entity.frag` computes exactly the pre-plan colour (reviewer reads the shader diff).
5. Every 3D scene pipeline (terrain, structure, entity (all four), star, skybox, spawn zones, bounds grid) is created with `k_scene_color_format`. ImGui and the composite target the swapchain format.
6. ImGui draws after the composite, in the output pass; no ImGui draw enters the HDR target.
7. **No change where nothing glows.** For each `S` in light, medium, heavy and each `R` in 1280x720, 1920x1080, compare the three screenshots of `bazel run //tools/scene_viewer -- --out <dir> --map testbed --suit S --spawn ground --camera side --size R --at 500`: this plan's build with `--glow-percent 0`, this plan's build with `--glow-percent 100`, and pre-plan main without the flag. They agree within 2/255 per channel over the whole image. The ego stands, so its thruster outlets glow faintly; exclude their screen-space bounding boxes, padded by 1/10 of the image height. Everything else, HUD included, must match.
8. **Glow shows.** For each `S` and `R` as in 7: `--suit S --spawn ground --camera side --size R --do jet:1000@0 --at 500` with `--glow-percent 100` shows a halo in the ego's effect colour around its flames and firing outlets, extending past the flame silhouette onto the background. The same command with `--glow-percent 0` shows none. The halo is centred on its source, not mirrored vertically.
9. Each element in the "Which draws glow" table passes exactly `glowForAlpha(<its level constant>, <its nominal alpha constant>)`, and no other draw passes a non-zero glow (reviewer reads the call sites). The idle outlet's peak is lower than the firing outlet's (`k_faint` < `k_bright`), as the armors CSV style row asks.
10. `glow_percent` is a graphics key: in the default graphics file exactly once with value 100; editable in the config menu and the browser config UI (schema-derived); takes effect on the next frame without restart.
11. `--glow-percent` parses as sketched; the scene viewer passes it to `FrameScene`.
12. The screenshot key and the scene viewer's hidden-window screenshots contain the composited frame with glow and HUD.
13. Changing the window size (window mode change) re-creates the HDR, depth and bloom textures without a crash or a stale-size frame.
14. No file in the 2D backend (`renderer.cpp`, `renderer2d_impl.cpp`) and no file under `physics/`, `world/`, `net/`, `sync/`, `server/` changes.
15. `scripts/dependency_rules.txt` lists the seven new edges. `scripts/dependency-graph.sh --check` reports no violation that involves `render:glow`, `render:glow_tuning` or `render:bloom_renderer` (it is red on main for unrelated edges; do not fix those here).

## Test contract

Test from `glow.hpp`, `glow_tuning.hpp` (level constants and threshold only as named symbols), `game_config.hpp` and `scene_script.hpp`. Do not assert the numeric values of any `k_` constant, the filter weights, or GPU output.

`glowPeak(level)`
- Classes: each of the four levels.
- Assert:
  - `glowPeak(k_none) == 0`;
  - strictly increasing `k_faint < k_bright < k_flash`;
  - each non-none level `> k_bloom_threshold`;
  - the concept relation: `glowPeak(k_glow_thruster_outlet_idle) < glowPeak(k_glow_thruster_outlet_firing)`.

`glowForAlpha(level, nominal_alpha)`
- Classes: `k_none` with any alpha; non-none with alpha in (0,1); alpha exactly 1; alpha > 1; alpha 0, negative, NaN.
- Boundaries: alpha 1 gives `glowPeak(level)`; alpha just above 0 gives a large finite value.
- Assert:
  - `nominal_alpha * glowForAlpha(level, nominal_alpha)` equals `glowPeak(level)` (float tolerance) for alpha in (0,1];
  - `k_none` returns 0 for every alpha;
  - alpha ≤ 0 or NaN returns 0;
  - alpha 1.5 equals alpha 1;
  - non-increasing over a sweep of alphas in (0,1].

`glowStrength(percent)`
- Classes: negative, 0, (0, max), max, above max.
- Assert:
  - 0 → 0;
  - 100 → 1;
  - `k_glow_percent_max` → `k_glow_percent_max / 100.0f`;
  - -5 → 0;
  - `k_glow_percent_max + 1` → same as max;
  - non-decreasing over a sweep from -10 to max+10.

`bloomMipChain(w, h)`
- Classes: zero or negative size; tiny (level 0 below the min side); small (chain shorter than the max); large (≥ 512 px shorter side); odd sizes; non-square.
- Assert:
  - empty for (0, h), (w, 0), (-1, 5), and for `w = h = 2 * k_bloom_min_mip_side_px - 2`;
  - level 0 is the ceil-half (e.g. for 1281x721 the ceil-halves of each side, computed in the test from the inputs);
  - each level is the ceil-half of the previous;
  - every level's both sides `>= k_bloom_min_mip_side_px`;
  - size `<= k_bloom_max_mips`;
  - 1280x720 and 1920x1080 both have size `k_bloom_max_mips`;
  - a chain that stopped early stopped because the next ceil-half would have had a side below the minimum (assert on the last level: `ceil(min_side / 2) < k_bloom_min_mip_side_px`, or the size equals max).

Config `glow_percent`
- Assert:
  - `GameConfig{}.glow_percent == 100`;
  - `parseGameConfig("glow_percent = 0\n")` → 0, and `= 200` → 200;
  - `= 201`, `= -1`, `= abc` keep 100 and add one warning each;
  - serialize/parse round-trips (existing `DefaultConfigFileTest` already checks the default file lists it once).

`parseSceneArgs` `--glow-percent`
- Assert:
  - absent → 100;
  - `0` and `200` accepted;
  - `201`, `-1`, `1.5`, `x` return the error string `"invalid --glow-percent '<v>'"` with `<v>` the given value.

Smoke (extend `tools/scene_viewer/scene_viewer_smoke_test.cc`)
- Run `scene_viewer` headless twice, with `{"--out", dir, "--map", testbedMapPath(), "--do", "jet:1000@0", "--at", "500", "--glow-percent", "0"}` and the same with `"200"`.
- Each run exits 0 and writes a non-empty image of the requested size. Exit 3 → `GTEST_SKIP` as the existing tests do.
- Do not compare pixel values.

Must not be tested: the `k_` numbers themselves, filter weights, the level each element uses beyond the idle-vs-firing relation above, `EntityRenderer`/`BloomRenderer`/`GpuContext` internals (GPU), or the exact look.

## Playtest steps

All in `./play`, local, `render_mode = 3d`, bots on. Run at `window_width/height` 1280x720 and again at 1920x1080. Toggle `glow_percent` between 0, 100 and 200 in the config menu; it applies live.

1. **Thrusters.** Third person (Z), stand, then jet up and sideways, then dash (double-tap jet with a direction), once for each suit (light, medium, heavy via loadouts).
   - Correct: idle outlets carry a faint coloured halo; firing flames and outlets glow clearly in your effect colour; the dash flame flashes brighter.
   - Wrong: no halo at 100; halo offset or mirrored from the flame; HUD text glowing.
   - Over-corrected: at 100 the jetting heavy's flames wash out the screen centre or hide the suit body.
2. **Projectiles.** Fire every weapon in a loadout at a wall about 30 m away, in first and third person.
   - Correct: heads and tracers glow along their path and fade with their trail; the railgun beam glows and fades; explosions flash and fade.
   - Wrong: the tracer's glow outlives its trail.
   - Over-corrected: your own first-person beam or tracer covers the quadrant near the camera (ISSUES "Arm-alternatives leftovers" (a2)); note the weapon.
3. **Shield and overcharge.** Take a hit that the shield blocks, then overcharge yourself (dash) and look at a bot in the same state.
   - Correct: the shield flash reads as a light burst around the body, even on a blue suit; the overcharge rim glows while it blinks.
   - Wrong: the flash still reads as a darkening.
4. **Ski dish.** Ski downhill.
   - Correct: the dish under the feet has a faint glow.
   - Over-corrected: the glow hides the suit's feet or the terrain grid under it.
5. **Nothing else changed.** With glow at 0 and at 100, look at terrain, sky, structures, the HUD, the minimap and the scoreboard. They must look identical between the two settings and to before.
6. **Cost.** On the Windows test machine at 1920x1080, compare the FPS readout with glow 0 against glow 100. Correct: no drop you can feel. Report the two numbers.

## Sequencing

Each step builds and tests green on its own.

1. **Pure helpers.** Add `glow_tuning.hpp`, `glow.hpp` / `glow.cpp`, `glow_test.cc`, the BUILD targets, and the rules-file edge `render:glow -> render:glow_tuning`. Disjoint from every other open plan; can run in parallel.
2. **Config and plumbing.**
   - `GameConfig::glow_percent` and its field, `configs/default.graphics.cfg`, and config tests.
   - `FrameScene::glow_percent`, `main.cpp` wiring, `SceneScript::glow_percent` with `--glow-percent`, and scene-script tests.
   - Nothing reads the value yet.
   - `main.cpp` and `scene_script.cpp` are also touched by other plans: merge-order conflicts only, no semantic overlap.
3. **Emissive term, still LDR.**
   - `EntityFragUniforms` grows; edit `entity.frag`; `recompile.sh`; commit `entity.frag.spv`.
   - `EntityRenderer` gets the `glow` parameter and `PendingDraw::glow`, and `render()` pushes it.
   - `spawn_zone_renderer` pushes 0.
   - No caller passes glow yet, so the output is identical.
4. **HDR target and bloom.**
   - Add the four shaders and their `.spv`, the `glsl_shader` targets, and `bloom_renderer.{hpp,cpp}`.
   - Change `GpuContext`: scene HDR texture, bloom, and the composite + ImGui pass; `renderFrame` gains `glow_strength`.
   - In `renderer3d_impl.cpp`, build the scene renderers with `k_scene_color_format` and pass `render::glowStrength(s.glow_percent)`.
   - Add the rules edges `gpu_context -> bloom_renderer`, `bloom_renderer -> glow`, `backend_3d -> glow`.
   - Output is still visually identical (criterion 7 can be checked here), because nothing exceeds 1.0 yet.
5. **Glow at the call sites.** In `entity_effects.cpp` (`addThrusters`, `addSkiDish`) and `renderer3d_impl.cpp` (shield flash, overcharge rim, `drawProjectiles`, `drawTracer`, `drawBeamTrail`, `drawExplosions`), pass `glowForAlpha(...)` per the table. Add the rules edges `entity_effects -> glow`, `entity_effects -> glow_tuning`, `backend_3d -> glow_tuning`. Extend the smoke test.

Steps 3-5 touch `entity_renderer.hpp`, `entity_effects.cpp` and `renderer3d_impl.cpp`, which PLAN-suit-pack-and-arms, PLAN-weapon-models and PLAN-wrist-laser (all `ready`) also touch. Run steps 3-5 serially with those plans, not in parallel worktrees. Steps 1-2 can run beside them.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (the pure helpers are total; their out-of-domain outcomes are in `\detail`).
- [x] Every number has a source (constant table: engineering choices with reasons, or the developer decision of 2026-09-29).
- [x] No new dependency edge violates MAP.md; no include cycle. Seven new render-internal edges are listed; `config` gains none; `bloom_renderer` does not include `gpu_context`.
- [x] Simulation invariants hold: no sim, physics, world or net file changes; render stays untyped.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

## Out of scope / follow-ups

- Dynamic point lights: jet flames, explosions and projectiles lighting terrain, structures and suits. Needs a per-frame light list in `terrain.frag`, `structure.frag` and `entity.frag`. This also partly answers ISSUES "The valley renders near-black" and "Lighting beyond one directional light".
- Emissive suit highlights (visor, suit "emissive highlights" from the armors CSV commonalities row) and weapon emissives, once colour overrides (backlog NEXT--4) decide who owns emissive colour.
- 2D backend glow: additive halo circles behind the same elements.
- Tonemapping or exposure, once anything non-emissive is meant to exceed 1.0.
- Smoke-trail particles as glowing points (ISSUES "Smoke trail").
