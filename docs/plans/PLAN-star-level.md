# PLAN-star-level: the star field is drawn at the map's star level

Status: ready
Pair: low
Requires: nothing unmerged (`Skybox::stars` is a float level on `main`). `PLAN-sky-light-maps` gives the first map a level between 0 and 1 (`arx_novena_ta`, 0.4); either order works.
Backlog source: none (developer request in the planning session of 2026-11-18; piece VF-30 of docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 24)
Concept sources: none (render-only)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A map's `skybox.stars` level sets how strongly the stars show, so a dusk or dawn sky can carry a sun and faint stars.
Today any level above 0 draws every star as a full white point.

## Scope

- In:
  - `starLevel(map)`: the one rule for how strongly a map's stars are drawn.
  - The star pass blends each star over the sky by that level.
- Out (non-goals and follow-ups):
  - Star colour, size, count, twinkle, per-star brightness; stars fading near the sun disc; the map editor's stars checkbox.
  - No manifest change, no change to `Skybox::stars` or its file format.

## Current state

Read at `5e4768b`.

- `world/map_data.hpp`: `Skybox::stars` is a `float`, 1 by default; the bake accepts [0, 1].
- `render/sky.hpp`, `sky.cpp`: `drawsStars(map)` is true iff `map.sky_color` is empty and `map.skybox.stars > 0`.
- `renderer3d_impl.cpp` scene callback (line 2050): `if (render::drawsStars(*m_map)) m_star->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z);`, after the skybox pass and before terrain.
- `shaders/star.vert`: `VertParams { mat4 view_proj; vec4 camera_pos_mm; }` with `camera_pos_mm.w` unused; `gl_PointSize = 2.0`. `shaders/star.frag`: `out_color = vec4(1.0, 1.0, 1.0, 1.0)`, no input, no uniform.
- `render/star_renderer.cpp`: `VertUniforms {view_proj[16], camera_pos_mm[4]}` with `[3]` written 0; the fragment shader is created with 0 uniform buffers; the pipeline's colour target has no blend state (opaque), depth test on, depth write off.
- `render/entity_renderer.cpp` has a translucent pipeline whose `SDL_GPUColorTargetBlendState` is the pattern for alpha blending in this renderer.
- The scene target's alpha is 1 where the sky was cleared or the skybox drawn (`skyClearColor` alpha 1; `skybox.frag` writes the cube's alpha).
- Shaders are GLSL plus checked-in `.spv` (`tools/shaders/recompile.sh`, `--check`).

## Design

Module `render`, render thread. No new target, no new edge, no line in `scripts/dependency_rules.txt` (`star_renderer` takes a plain float; the backend already reads `sky`).

- A star is white with alpha equal to the level, alpha-blended over what the sky pass drew: the pixel becomes `mix(sky, white, level)`. So a star is never darker than the sky behind it (a grey point would be, on a bright dusk sky), level 1 is today's opaque white point, and a level near 0 fades out.
- The level travels in the vertex block's unused `camera_pos_mm.w` and reaches the fragment shader as a flat varying; no uniform buffer is added.
- `star.vert`: the block comment becomes `// xyz: camera world position (mm); w: star level in (0, 1]`; `layout(location = 0) flat out float v_level;` set from `u.camera_pos_mm.w`.
- `star.frag`: `layout(location = 0) flat in float v_level;` and `out_color = vec4(1.0, 1.0, 1.0, v_level);`; its header says the stars are white at the level's alpha.
- `star_renderer.cpp`, the colour target's blend state: `enable_blend = true`, `src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA`, `dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA`, `color_blend_op = SDL_GPU_BLENDOP_ADD`, `src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE`, `dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA`, `alpha_blend_op = SDL_GPU_BLENDOP_ADD` (the target's alpha stays 1 over an alpha of 1). `render` writes the clamped level into `camera_pos_mm[3]`.
- `renderer3d_impl.cpp`: `float const star_level = render::starLevel(*m_map);` and `if (star_level > 0.0f) m_star->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, star_level);`.
- `drawsStars` stays and is defined through `starLevel`.

### Public API sketch

`sky.hpp`:

```cpp
/// \brief How strongly the 3D frame draws the star field for `map`, in [0, 1]: 0 when
///   `map.sky_color` is set; otherwise `map.skybox.stars` clamped to [0, 1] (a NaN gives 0).
/// \detail 0 draws no star; 1 draws each star as an opaque white point; between, each star is
///   white blended over the sky by this weight. Independent of `map.skybox.face_size` and of the
///   sun. Pure.
[[nodiscard]] float starLevel(GameMap const& map);

/// \brief Whether the 3D frame draws the star field for `map`: `starLevel(map) > 0`.
[[nodiscard]] bool drawsStars(GameMap const& map);
```

`star_renderer.hpp`, `render`'s Doxygen gains: "`level` is the weight each star is blended over the sky with (`render::starLevel`): clamped to [0, 1]; at 0 or below, and for a NaN, nothing is drawn; at 1 the points are opaque white."

```cpp
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const view_proj[16],
                float camera_x_mm, float camera_y_mm, float camera_z_mm, float level);
```

The class comment's sentence on the fragment stage says the points are alpha-blended white.

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:sky` | 23 | one added function, one body |
| `//src/unbound/render:star_renderer` | 14 | `render` signature, blend state |
| `//src/unbound/render:backend_3d` | 12 | one call site |

Size: 7 source files and two `.spv`; one module; about 40 coder turns.

### Derived data

- `shaders/star.vert.spv`, `shaders/star.frag.spv`: regenerated; `tools/shaders/recompile.sh --check` must pass.
- No shipped map has a level between 0 and 1 until `PLAN-sky-light-maps` lands, so no picture changes before that.
- Nothing else.

## Acceptance criteria

- `star.frag` writes `vec4(1.0, 1.0, 1.0, v_level)` and `star.vert` passes `u.camera_pos_mm.w` as the flat varying; neither shader gains a uniform block.
- The star pipeline's colour target has the blend state of "Design"; depth test stays on and depth write off.
- `renderer3d_impl.cpp` calls `m_star->render` only for `starLevel(*m_map) > 0` and passes that level.
- `drawsStars` is `starLevel(map) > 0` in `sky.cpp`.
- `tools/shaders/recompile.sh --check`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `sky.hpp` and `map_data.hpp` only.

- `starLevel`: `stars` 0 (0), 1 (1), 0.4 (0.4), just above 0 (itself, positive); below 0 and above 1 on a hand-built map (0 and 1); NaN (0); a sky colour set with `stars` 1 (0); the same result with `face_size` 0 and with faces, with and without a sun.
- `drawsStars(map) == (starLevel(map) > 0)` over the same maps.
- Smoke: a default `GameMap` has level 1; setting `stars` to 0.4 gives 0.4; setting a sky colour gives 0.
- Not to test: the shaders, the blend state, GPU output, `StarRenderer::render` (needs a device).

## Playtest steps

**P-REN-114 Stars at the map's level.**
Settings: 3D view, default graphics config, 1280x720 and 1920x1080. Maps: `drop` or `katabatic_t2` (level 1), `arx_novena_ta` (0.4, once `PLAN-sky-light-maps` has landed), `raindance_t2` (0).
- Correct: on the level-1 maps the stars are the same crisp white points as before. On `arx_novena_ta` the stars are clearly fainter, visible against the dark upper sky and almost lost in the orange band at the horizon, none darker than the sky behind it. No star on `raindance_t2`.
- Wrong: dark or grey dots on the bright part of the dusk sky; stars on a level-1 map dimmer or softer than before; stars drawn over terrain or over the sun disc's map geometry; no stars on `arx_novena_ta`.
- Over-corrected: not applicable (the level is the map's; change it in the manifest).

## Sequencing

Each step builds on its own and leaves `tools/run_tests.sh` green.

1. `sky.hpp`, `sky.cpp`: `starLevel`; `drawsStars` through it.
2. One commit: both star shaders and their `.spv`, `star_renderer.hpp/.cpp` (parameter, uniform, blend state), and `renderer3d_impl.cpp`'s call site. Shader, pipeline and call site cannot be split.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: every input is defined).
- [x] Every number has a source; there is no new constant.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed. No probe was run.
- [x] Playtest and issue IDs are free or exist (P-REN-114); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no target; no rule line.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: the look (nothing rendered); that a 2-pixel point at alpha 0.4 is still visible after the bloom composite at 1080p (if not, the map's level goes up, or point size becomes a follow-up); that the scene target's alpha is 1 everywhere the stars draw on a map whose sky image has alpha below 1 (the blend then lowers nothing, but the star's weight would still be the level); that `glslc` is on the coder's PATH.
