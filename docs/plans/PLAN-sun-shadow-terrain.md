# PLAN-sun-shadow-terrain: hills shade the terrain

Status: ready
Pair: normal
Requires: `PLAN-sun-shadow-fit` merged (`render/shadow_fit`).
Backlog source: none (developer request in the planning session of 2026-11-18; piece VF-31, stage 1, of docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 26)
Concept sources: none (render-only)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a map whose sun or moon has a disc, terrain that the terrain itself hides from the light loses the key light: hills throw shadows, the far side of a ridge and the ground under an overhang are in shade.
The shadow map is drawn once when the map loads, so a frame pays one filtered lookup per terrain fragment.
This is the first visible shadow plan; structures follow in `PLAN-sun-shadow-structures`.

## Scope

- In:
  - A depth texture with a comparison sampler, drawn once per map from the terrain's geometry.
  - `terrain.frag` multiplies its key term by the shadow lookup.
  - Off (terrain drawn exactly as before) on maps whose light casts no shadow, in map select, and with `UNBOUND_NO_SUN_SHADOWS` set.
- Out (non-goals and follow-ups):
  - Structures casting or receiving: `PLAN-sun-shadow-structures`. Until it lands a structure neither shades the ground nor is shaded. Accepted as an intermediate state.
  - Entities (stages 2 and 3), the contact shadow (stays), the graphics key (`PLAN-sun-shadow-key`), local lights (unshadowed), cascades.
  - No change to `structure.frag`, `entity.frag`, any manifest.

## Current state

Read at `947a6d7`; `render/shadow_fit` as `PLAN-sun-shadow-fit` leaves it.

- `render/terrain_renderer.cpp`: one vertex and one index buffer for every chunk and the region walls (`m_chunks`, each a `ChunkDraw {first_index, num_indices, vertex_offset, ...}`); four pipelines (plain, walls, ceiling, biased) from `terrain.vert` (`VertParams { mat4 mvp; }`, positions in world mm) and `terrain.frag`; the fragment shader is created with 4 uniform buffers and no sampler; `render` pushes slot 0 per layer change through `makeTerrainFragUniforms` (eight `vec4`, 128 bytes) and rubber, paints and local lights at slots 1 to 3 after each of its four pipeline binds.
- `terrain.frag`: `light = overview ? vec3(1.0) : k_ambient * u.light_ambient.rgb + k_diffuse * lambert * u.light_key.rgb`, `n = normalize(v_normal)`, `v_world_pos` in world mm.
- `render/gpu_context.hpp`: `k_depth_format` `D32_FLOAT`, `k_depth_compare_op` `GREATER`, `k_depth_clear` 0; `renderFrame` has one scene pass and no hook for another.
- `render/skybox_renderer.cpp` is the pattern for a sampler: `SDL_CreateGPUSampler`, the shader created with `num_samplers` 1, `SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1)`; fragment samplers live in `set = 2`.
- SDL 3.4.14: `SDL_CreateGPUGraphicsPipeline` refuses a null fragment shader (`src/gpu/SDL_gpu.c` line 1042) and accepts `num_color_targets` 0; `SDL_BeginGPURenderPass` accepts no colour target with a depth target (the check is `color_target_infos == NULL && num_color_targets > 0`); `SDL_GPUSamplerCreateInfo` has `enable_compare` and `compare_op`.
- `renderer3d_impl.cpp`: the backend is constructed per map (`m_map(&map)`); the constructor emplaces `m_terrain` and `m_structure` (line 325); `drawWorld` computes `scene_light` (line 1529) and the scene callback calls `m_terrain->render(..., rubber, lights, scene_light)`.
- Shaders: GLSL plus checked-in `.spv`; `tools/shaders/recompile.sh` compiles every `.vert` and `.frag` in `render/shaders/`; each is a `glsl_shader` target in `render/BUILD.bazel` (as `skybox_frag`).
- `terrain_renderer_test.cc` line 128 pins `sizeof(TerrainFragUniforms)` at 128 and calls `makeTerrainFragUniforms` with seven arguments.

## Design

Module `render`, render thread. No sim, wire, map or config change.
New targets `:shadow_map` and `:depth_only_frag`. New target edges, each needing its line in `scripts/dependency_rules.txt`: `render:shadow_map -> render:shadow_fit`, `render:shadow_map -> render:gpu_context`, `render:terrain_renderer -> render:shadow_fit`, `render:terrain_renderer -> render:shadow_map`, `render:terrain_renderer -> render:depth_only_frag`, `render:backend_3d -> render:shadow_map`, `render:backend_3d -> render:shadow_fit`.

### Pieces

- `shaders/depth_only.frag`: `#version 450`, an empty `main`, a comment that it is the fragment stage of depth-only passes. Its `.spv` and a `glsl_shader(name = "depth_only_frag")`.
- `shadow_map.hpp`, `shadow_map.cpp`, target `:shadow_map`, namespace `unbound::render3d`:
  - a depth texture (`k_depth_format`, usage `DEPTH_STENCIL_TARGET | SAMPLER`), 1 x 1 and cleared after construction;
  - a sampler: linear min and mag filter, clamp to edge on u and v, `enable_compare`, `compare_op` `SDL_GPU_COMPAREOP_GREATER_OR_EQUAL`;
  - `render(size, draw)`: recreates the texture at `size` x `size`, acquires a command buffer, begins a pass with no colour target and the texture as depth target (clear `k_depth_clear`, load `CLEAR`, store `STORE`), calls `draw(cmd, pass)`, ends the pass and submits.
- `TerrainRenderer`:
  - a fifth pipeline `m_pipeline_shadow`: `terrain.vert` with `depth_only.frag`, the same vertex layout, no colour target, cull none, depth test and write on with `k_depth_compare_op`, depth format `k_depth_format`, no depth bias;
  - `renderDepth(cmd, pass, matrix)`: pushes `matrix` as the vertex block and draws every `ChunkDraw` (walls included, no frustum test) through that pipeline;
  - `boundsMm()`: the box of every uploaded vertex position, kept from construction;
  - the fragment shader is created with 1 sampler; `render` takes a last parameter `ShadowBinding const& shadow`, binds its texture and sampler at fragment sampler slot 0 after each of the four pipeline binds and passes `shadow.uniforms` to `makeTerrainFragUniforms`.
- `terrain.frag`: the sampler, five more `vec4` in `FragParams`, `sunShadow`, one changed line.
- `renderer3d_impl.cpp`: owns the `ShadowMap` and the frame's `ShadowBinding`.

### Shader

After the existing blocks:

```glsl
// The map's sun shadow map (render/shadow_fit.hpp is the written definition of its layout, the
// lookup and the bias): depth is height, compared GREATER_OR_EQUAL, so a lookup returns 1 where
// the fragment is at least as high as what the light sees first.
layout(set = 2, binding = 0) uniform sampler2DShadow shadow_map;
```

`FragParams` gains, after `light_ambient`:

```glsl
    mat4 shadow_matrix;  // world mm -> shadow clip (x, y in -1..1, z = height in 0..1)
    vec4 shadow_params;  // x: 1 / size, y: texel (mm), z: height range (mm), w: 1 on, 0 off
```

```glsl
const float k_shadow_bias_base_mm = 30.0;  // source: render/shadow_fit.hpp. Keep in sync.
const float k_shadow_bias_texels = 1.5;
const float k_shadow_min_facing = 0.1;

// 1 where the key light reaches p, 0 where the map's geometry hides it, between at a shadow's
// edge (four comparison lookups half a texel apart, each filtered over 2 x 2 texels).
float sunShadow(vec3 p, vec3 n, vec3 l) {
    if (u.shadow_params.w < 0.5) return 1.0;
    float facing = dot(n, l);
    if (facing <= 0.0) return 1.0;
    vec4 c = u.shadow_matrix * vec4(p, 1.0);
    vec2 uv = vec2(0.5 + 0.5 * c.x, 0.5 - 0.5 * c.y);
    if (uv.x <= 0.0 || uv.x >= 1.0 || uv.y <= 0.0 || uv.y >= 1.0) return 1.0;
    float bias_mm = k_shadow_bias_base_mm + k_shadow_bias_texels * u.shadow_params.y *
                    length(n.xy) * l.z / max(facing, k_shadow_min_facing);
    float ref = c.z + bias_mm / u.shadow_params.z;
    float t = 0.5 * u.shadow_params.x;
    return 0.25 * (texture(shadow_map, vec3(uv + vec2(-t, -t), ref)) +
                   texture(shadow_map, vec3(uv + vec2(t, -t), ref)) +
                   texture(shadow_map, vec3(uv + vec2(-t, t), ref)) +
                   texture(shadow_map, vec3(uv + vec2(t, t), ref)));
}
```

In `main` the key term becomes `k_diffuse * lambert * sunShadow(v_world_pos, n, u.light_dir.xyz) * u.light_key.rgb`; nothing else changes. The overview branch is untouched (`shadow_params.w` is 0 there as well).

### Backend

- Members: `std::optional<render3d::ShadowMap> m_shadow` (emplaced after `m_structure`), `render::ShadowFragUniforms m_shadow_uniforms = render::noShadow()`.
- In the constructor, after `m_shadow` exists: when `render::castsSunShadow(map, false)` and not `render::sunShadowsDisabled(std::getenv(render::k_no_sun_shadows_env))`: `fit = render::shadowFit(m_terrain->boundsMm(), render::sunDirection(*map.skybox.sun))`; `m_shadow->render(fit.size, ...)` with a draw that calls `m_terrain->renderDepth(cmd, pass, fit.matrix.data())`; `m_shadow_uniforms = render::packShadow(fit)`. A terrain without vertices (empty bounds) skips it.
- Per frame: `ShadowBinding{m_shadow->texture(), m_shadow->sampler(), map_select ? render::noShadow() : m_shadow_uniforms}` passed to `m_terrain->render`.
- The 1 x 1 texture is what is bound when shadows are off: a pipeline with a sampler needs one bound.

### Public API sketch

`shadow_map.hpp`:

```cpp
/// \brief What a pass that reads the sun shadow map binds and pushes: the texture and its
///   comparison sampler (fragment sampler slot 0) and the shadow part of its `FragParams`.
struct ShadowBinding {
    SDL_GPUTexture* texture = nullptr;
    SDL_GPUSampler* sampler = nullptr;
    render::ShadowFragUniforms uniforms{};
};

/// \brief A map's sun shadow map on the GPU: a depth texture drawn once and its sampler.
class ShadowMap {
   public:
    /// \brief Creates the comparison sampler and a 1 x 1 depth texture cleared to `k_depth_clear`.
    /// \pre `device` outlives this object.
    /// \throws std::runtime_error when the depth format cannot be both a depth target and
    ///   sampled, or on any GPU-object failure.
    explicit ShadowMap(SDL_GPUDevice* device);

    /// \brief Draws the map: replaces the texture by one of `size` x `size` texels, clears it to
    ///   `k_depth_clear` and runs `draw` inside a pass whose only target is that texture, on a
    ///   command buffer of its own, submitted before returning.
    /// \pre `size >= 1`; called outside any pass of another command buffer.
    /// \detail `draw` records depth-only draws whose clip depth rises toward the light; with the
    ///   pipelines' `k_depth_compare_op` the texture then holds, per texel, the depth nearest the
    ///   light. An empty `draw` leaves every texel at `k_depth_clear`.
    /// \throws std::runtime_error on any GPU-object failure; the previous texture is kept then.
    void render(std::uint32_t size,
                std::function<void(SDL_GPUCommandBuffer*, SDL_GPURenderPass*)> const& draw);

    [[nodiscard]] SDL_GPUTexture* texture() const;
    [[nodiscard]] SDL_GPUSampler* sampler() const;
};
```

`terrain_renderer.hpp`:

```cpp
/// \brief The terrain fragment uniform block, std140-trivial (thirteen vec4, 208 bytes): the
///   eight members documented above, then `shadow` (render/shadow_fit.hpp ShadowFragUniforms).
struct TerrainFragUniforms {
    // ... the eight existing members ...
    render::ShadowFragUniforms shadow;
};
static_assert(sizeof(TerrainFragUniforms) == 208);

/// (existing text kept) ... and `shadow` copied unchanged, whatever `overview` is.
[[nodiscard]] TerrainFragUniforms makeTerrainFragUniforms(float camera_x_mm, float camera_y_mm,
                                                          float camera_z_mm, bool overview,
                                                          HeightRangeMm range,
                                                          LayerStyle const& style,
                                                          render::SceneLight const& light,
                                                          render::ShadowFragUniforms const& shadow);

    /// \brief The box of every vertex this renderer draws (chunks and region walls), world mm;
    ///   empty (`min > max`) for a map without terrain geometry.
    [[nodiscard]] render::ShadowBounds boundsMm() const;

    /// \brief Records every chunk and region wall into `pass` as depth only, transformed by
    ///   `matrix` (16 floats, column-major, world mm to clip; `render::ShadowFit::matrix`).
    /// \pre `pass` has a depth target of `k_depth_format` and no colour target.
    /// \detail No culling of any kind and no depth bias: both sides of every surface are drawn.
    void renderDepth(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const matrix[16]);
```

`render` gains the last parameter `ShadowBinding const& shadow`, documented as "`shadow.texture` and `shadow.sampler` are bound at fragment sampler slot 0 after every pipeline bind and `shadow.uniforms` is written into every slot 0 block; with `uniforms.params[3]` 0 the terrain draws as without shadows".

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:terrain_renderer` | 14 | block, `make`, `render` signature, two added members |
| `//src/unbound/render:backend_3d` | 12 | `renderer3d_impl.cpp` |
| `:shadow_map`, `:depth_only_frag` | new | leaves |

Size: 9 source files (one an existing test file, call-site and size fixes only), two new and one regenerated `.spv`, `BUILD.bazel`, seven rule lines; one module; about 120 coder turns.

### Derived data

- `shaders/terrain.frag.spv` regenerated, `shaders/depth_only.frag.spv` new; `tools/shaders/recompile.sh --check` must pass.
- Scene pictures on maps with a disc (`drydock_ta`, `katabatic_ta`, `rabbit_hole`, `skatepark`, and those `PLAN-sky-light-maps` authors) change. No test pins pixels.
- Memory: 64 MB of depth texture at 4096, 16 MB at 2048.
- STATUS.md, MAP.md, PLAYTEST.md: the orchestrator.

## Acceptance criteria

- `depth_only.frag` has an empty `main`; `terrain.frag` declares the sampler at `set = 2, binding = 0`, the two added `FragParams` members in that order, and `sunShadow` as in "Shader"; `main` differs only in the key term.
- `sizeof(TerrainFragUniforms) == 208` is asserted; the terrain fragment shader is created with 4 uniform buffers and 1 sampler.
- `TerrainRenderer::render` binds the shadow texture and sampler after each of its four pipeline binds.
- `renderer3d_impl.cpp` draws the shadow map only in the constructor, only when `castsSunShadow(map, false)` holds and the environment switch is off, and passes `noShadow()` in map select.
- `scripts/dependency_rules.txt` holds the seven new lines and no other.
- `structure.frag`, `entity.frag` and their `.spv` are unchanged.
- `tools/shaders/recompile.sh --check`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `terrain_renderer.hpp` and `shadow_fit.hpp` only (`ShadowMap` and the render calls need a device).

- `makeTerrainFragUniforms`: `shadow` equals the argument member by member, for `overview` false and true, for `noShadow()` and for `packShadow` of a fit; every member documented before is unchanged by it.
- `sizeof(TerrainFragUniforms)` equals the eight `vec4` plus `sizeof(ShadowFragUniforms)`.
- Smoke: `packShadow(shadowFit(bounds, sunDirection(sun)))` through `makeTerrainFragUniforms`: the block's `shadow.params[3]` is 1 and its matrix maps the bounds' centre to clip x, y inside (-1, 1).
- Not to test: the shader text, the constants mirrored in it, GPU output, `boundsMm` (needs a device), private members.

## Playtest steps

**P-REN-115 Hills shade the terrain.**
Settings: 3D view, default graphics config, 1280x720 and 1920x1080. Maps: `katabatic_ta` and `rabbit_hole` (sun), `skatepark` (moon), `rolling_hills` (no sun), map select. Then `UNBOUND_NO_SUN_SHADOWS=1 ./play` on `katabatic_ta`.
- Correct: behind every ridge, seen from the sun's side, lies a shadow on the ground that starts at the ridge line and points away from the sun disc; its edge is soft over about half a metre; ground inside it has the colour of slopes turned away from the sun. In `rabbit_hole` the hole's sunward wall shades part of the floor. On `skatepark` the lower floor is dark except under the entrances, where moonlit patches lie. `rolling_hills` and map select are unchanged; with the switch set `katabatic_ta` has no shadows.
- Wrong: stripes or speckle on sunlit slopes (bias too small); a lit gap between a ridge and its shadow wider than about a metre (bias too large); shadows pointing toward the sun or mirrored; a square shadow edge across open ground (the map's border); shadows that move with the camera; a hitch of more than a moment when the map loads.
- Over-corrected: not applicable (a shadow removes the key light by decision; if a shaded area is too dark, the map's `ambient` is the knob).
Structures do not shade or get shaded yet.

## Sequencing

Each step builds on its own and leaves `tools/run_tests.sh` green. Steps 3 and 4 touch `renderer3d_impl.cpp`; the orchestrator orders merges on that file.

1. `shaders/depth_only.frag`, its `.spv`, the `glsl_shader` target. `shadow_map.hpp`, `shadow_map.cpp`, the target `:shadow_map`, its rule line.
2. `terrain_renderer.hpp/.cpp`: `boundsMm`, the shadow pipeline, `renderDepth`; the BUILD deps and rule lines for `shadow_fit` and `depth_only_frag`. Nothing calls them yet.
3. One commit: `terrain.frag` and its `.spv`; `TerrainFragUniforms`, `makeTerrainFragUniforms`, the sampler count and binds, `render`'s parameter; the call-site and size fixes in `terrain_renderer_test.cc`; `renderer3d_impl.cpp` with `m_shadow` and a binding of `noShadow()`; the remaining BUILD deps and rule lines. Shader, block, sampler and call site cannot be split; the picture is unchanged.
4. `renderer3d_impl.cpp`: the constructor draws the map and stores `m_shadow_uniforms`; the frame passes them outside map select.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the constants are `shadow_fit`'s; the shader mirrors three).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] The layout rests on probe `generated/probe/sun-shadow-1/` (BASE `947a6d7`), cited in `PLAN-sun-shadow-fit`. No GPU probe was possible (the prober has no video device).
- [x] Playtest and issue IDs are free or exist (P-REN-115); no scene shots; no "with tests" in coder steps.
- [x] The seven new edges are inside `render` and named; no include cycle (`shadow_map` reads `shadow_fit` and `gpu_context` only).
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: anything that needs a GPU. In particular: that `D32_FLOAT` can be a depth target and sampled with a linear comparison sampler on the integrated GPU (the constructor throws if the format check fails); that a pipeline with no colour target and an empty fragment shader passes SDL's and the driver's validation (read from SDL's checks, not run; `UNBOUND_GPU_DEBUG=1` shows it); the bias numbers; the load-time cost of drawing up to four million terrain triangles once at 4096; the frame cost of four lookups per terrain fragment (to measure with the key plan); whether `glslc` is on the coder's PATH.
