# PLAN-shadow-edges: sun shadow edges without a staircase, flat ground without height-line flood

Status: ready
Pair: low
Backlog source: none; the developer's request in the planning session ("improve the map shadow resolution, the current one has too many sawtooth artifacts"), and "Sun shadows: edges" in docs/plans/PLAN-RUNWAY-visual-fidelity.md
Concept sources: none (no guidance row covers rendering of map shadows)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The shadows that buildings and hills cast on a map have staircase edges, with steps of about 0.8 m on `katabatic_ta` and 1.1 m on `arx_novena_ta`.
After this plan those edges read as smooth lines about as soft as they are now.
The same terrain shader also floods flat ground at an even height with the height-line colour, which leaves a second staircase around the cave plaza's pit; that goes too.

## Scope

In:
- The sun shadow map grows to at most 8192 x 8192 texels, aims for 125 mm texels, and is stored in 16-bit depth.
- The shadow lookup in `terrain.frag` and `structure.frag` becomes a 9-sample filter over 6 x 6 texels.
- When the GPU cannot create the map at its size, the next smaller size is used instead of failing the map load.
- Height lines are not drawn on flat ground.
- A scene script with the cameras this plan was judged by.

Out:
- A second, finer shadow map around the camera, cascades, or any per-frame shadow drawing. The map is still drawn once per map load.
- The jagged light and dark on `katabatic_t2`'s slopes seen from about 600 m. It is the key light on the terrain's own relief, not the shadow map (see "Current state"); ISSUE 26-11-22-17 keeps it.
- The `sun_shadows` config key, shadows of suits and deployables, suits receiving shadows (PLAN-RUNWAY-visual-fidelity).
- Any map edit or rebake. The cave plaza gets its authored floor colour, slightly darker and greener than the flood it shows now: accepted by the developer.
- The faint ripple that stays on edges nearly parallel to the map grid: accepted by the developer.

## Current state

Shadow map:
- `src/unbound/render/shadow_fit.hpp` (pure leaf): `k_shadow_target_texel_mm` 250, `k_shadow_sizes` {1024, 2048, 4096}, `k_shadow_bias_texels` 1.5, `shadowFit(bounds, direction)`, `shadowBiasMm`, `packShadow`.
- `src/unbound/render/shadow_map.{hpp,cpp}` owns the texture (format `k_depth_format`, D32_FLOAT, from `render/depth_convention.hpp`) and the comparison sampler. `ShadowMap::render` throws `std::runtime_error` on any GPU-object failure and keeps the previous texture then.
- The depth-only pipelines are `pipe_shadow` in `terrain_renderer.cpp` and `structure_renderer.cpp`; both set `depth_stencil_format = k_depth_format`.
- `Renderer3dImpl::buildShadowStage` in `renderer3d_impl.cpp` fits, draws once and packs the uniforms.
- `sunShadow` is the same function in `terrain.frag` and `structure.frag`: four comparison lookups half a texel apart.
- Texel size today, printed by the probe: `katabatic_ta` 791 mm, `arx_novena_ta` 1091 mm (both at the 4096 cap), `ubd_cave` 224 mm (2048).

Height lines:
- `terrain.frag` `contour_mask` is `lineMask(v_world_pos.z, 2000, 1)`. On flat ground whose z is a multiple of 2 m every fragment lies "on the line". The cave plaza lies at exactly 10 m (`plaza_m`), so it is filled with the height-line colour; the cells at the pit's rim have a lower corner, drop out and show the true floor colour as a staircase.
- `render/line_fade.hpp` is the written definition of the line fade the shaders mirror.

What was checked by rendering with and without `UNBOUND_NO_SUN_SHADOWS=1`:
- `katabatic_ta` building and hill shadow edges: gone without shadows, so they are the shadow map.
- `ubd_cave` plaza staircase (ISSUE 26-12-20-05): unchanged without shadows, so it is the height-line flood of ISSUE 26-11-09-05.
- `katabatic_t2` from 600 m (ISSUE 26-11-22-17): unchanged without shadows, so it is terrain relief.

Probe `probes/shadow-edge-1/` (`BASE` 7f823700f, sanity lines passed, no fixes by the prober):
- Edge wobble, peak to peak in texels, 4 samples against 9: 0.94 / 0.84 at 2 degrees to the texel grid, 0.75 / 0.43 at 10, 0.49 / 0.33 at 30, 0.05 / 0.02 at 45. The rule fixed before the run (at most half the wobble at every angle) is not met by the filter alone.
- Edge width from 10 to 90 %: 1.60 to 1.72 texels against 2.87 to 3.03.
- So the filter needs the smaller texel. On `katabatic_ta` at 2 degrees: wobble 0.74 m in a 1.28 m wide edge today, 0.33 m in a 1.15 m wide edge with both changes.
- The developer chose 8192 with 9 samples from before/after pictures of five cameras. They also showed: 8192 with 4 samples keeps a finer, sharper staircase; 4096 with 9 samples is smooth but clearly softer; the streaks on the sunlit slope of `katabatic_ta` are gone in the chosen variant.
- Rendered after that choice, at the close-range camera ISSUE 26-11-22-17 names on `arx_novena_ta`: today the shadow edge across the notch's ramp is a comb of teeth; in the chosen variant it is one soft edge, with faint streaks left along the ramp's right-hand edge.
- Texel size in the chosen variant: `katabatic_ta` 395 mm, `arx_novena_ta` 545 mm, `ubd_cave` 112 mm (4096).

Issue files:
- Closed by this plan: `docs/issues/low-26-12-20-05-wall-shadow-staircase-on-cave-plaza.md` and the file of ISSUE 26-11-09-05. Delete both files and every link: `shadow_map.hpp` (26-12-20-05), `terrain.frag` (26-11-09-05), `maps/ubd_rabbit_hole_source/gen_rabbit_hole.py` above `LIFT_M` (26-11-09-05; the comment line only, `LIFT_M` stays 1.0).
- Corrected: `docs/issues/low-26-11-22-17-far-shadow-stair-steps.md` (text in Sequencing step 5).
- Stays open: ISSUE 26-11-23-06 (stripes on sunlit tilted faces of `ta_arx_novena`). Its own camera was not rendered.

## Design

Modules: `//src/unbound/render` only, plus one scene script. No new target, no new dependency edge. Render thread only, at map load.

Numbers, all engineering choices of this plan:

| Constant | Where | Value | Why |
|---|---|---|---|
| `k_shadow_sizes` | `shadow_fit.hpp` | {1024, 2048, 4096, 8192} | halves the texel on every map at today's cap |
| `k_shadow_target_texel_mm` | `shadow_fit.hpp` | 125 | half of today's 250, so smaller maps move up one size as well |
| `k_shadow_bias_texels` | `shadow_fit.hpp` and both shaders | 3.0 | the filter reaches 3 texels instead of 1.5; with half the texel the bias in mm stays the same, so shadows stay attached as they are |
| `k_shadow_depth_format` | `shadow_map.hpp` | `SDL_GPU_TEXTUREFORMAT_D16_UNORM` | 128 MiB at 8192 instead of 256; SDL guarantees D16_UNORM as sampler and as depth target |
| `k_contour_flat_slope` | `line_fade.hpp` and `terrain.frag` | 0.002 | 2 mm height steps, the finest the shipped heightmaps store, over 1 m cells |
| `k_contour_full_slope` | `line_fade.hpp` and `terrain.frag` | 0.01 | a 1 % slope draws its lines as it does now |

- D16 step: the height range over 65535. At `arx_novena_ta`'s 277.5 m that is 4.2 mm, well under `k_shadow_bias_base_mm` (30 mm).
- Memory: 64 to 128 MiB on maps at the cap; `ubd_cave` 16 to 32 MiB.
- `k_depth_format` and every scene pipeline stay as they are. Only the shadow texture and the two `pipe_shadow` pipelines use the new format. `PLAN-depth-ab` edits lines beside them; whichever lands second keeps both edits.

Fallback in `buildShadowStage`, replacing the single fit and render:

```cpp
std::array<float, 3> const direction = render::sunDirection(*map.skybox.sun);
std::uint32_t max_size = render::k_shadow_sizes.back();
while (true) {
    render::ShadowFit const fit = render::shadowFit(shadow_bounds, direction, max_size);
    try {
        m_shadow->render(fit.size, [&](SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
            m_terrain->renderDepth(cmd, pass, fit.matrix.data());
            m_structure->renderDepth(cmd, pass, fit.matrix.data());
        });
        m_shadow_uniforms = render::packShadow(fit);
        break;
    } catch (std::runtime_error const& error) {
        std::optional<std::uint32_t> const smaller = render::smallerShadowSize(fit.size);
        if (!smaller.has_value()) throw;
        std::fprintf(stderr, "[render] sun shadow map %u failed (%s), trying %u\n", fit.size,
                     error.what(), *smaller);
        max_size = *smaller;
    }
}
```

Use the type `sunDirection` returns; add `#include <stdexcept>`. The Doxygen of `buildShadowStage` states the fallback.

Shader, in `terrain.frag` and `structure.frag` alike. `sunShadow` keeps its lines up to and including `float ref = ...`; what follows `ref` becomes:

```glsl
    vec2 q = uv / u.shadow_params.x;
    vec2 base = floor(q + 0.5);
    vec2 s = q + 0.5 - base;
    vec3 wx = vec3(4.0 - 3.0 * s.x, 7.0, 1.0 + 3.0 * s.x);
    vec3 wy = vec3(4.0 - 3.0 * s.y, 7.0, 1.0 + 3.0 * s.y);
    vec3 ox = vec3((3.0 - 2.0 * s.x) / wx.x - 2.0, (3.0 + s.x) / 7.0, s.x / wx.z + 2.0);
    vec3 oy = vec3((3.0 - 2.0 * s.y) / wy.x - 2.0, (3.0 + s.y) / 7.0, s.y / wy.z + 2.0);
    float sum = 0.0;
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 3; ++i) {
            vec2 tap = (base - 0.5 + vec2(ox[i], oy[j])) * u.shadow_params.x;
            sum += wx[i] * wy[j] * texture(shadow_map, vec3(tap, ref));
        }
    }
    return sum / 144.0;
```

This is the code the probe ran. The comment above the function says: nine comparison lookups, each filtered over 2 x 2 texels, together a tent over 6 x 6 texels; written definition `render/shadow_fit.hpp` `shadowFilterAxis`.

Height lines, in `terrain.frag` `main()`, directly after `contour_mask` is computed (uniform control flow, so the derivatives are defined):

```glsl
    vec3 step_x = dFdx(v_world_pos);
    vec3 step_y = dFdy(v_world_pos);
    float rise = length(vec2(step_x.z, step_y.z));
    float run = length(vec2(length(step_x.xy), length(step_y.xy)));
    contour_mask *= contourSlopeFade(rise / max(run, k_min_line_width_mm));
```

with a GLSL `contourSlopeFade` beside `lineFade` that mirrors the C++ one. The drawn triangle's own slope is used, not the smoothed vertex normal: the normals of flat cells beside a rim already lean.

### Public API sketch

`src/unbound/render/shadow_fit.hpp`:

```cpp
/// \brief The world size (mm) a shadow texel aims for.
inline constexpr float k_shadow_target_texel_mm = 125.0f;

/// \brief The shadow map sizes (texels per side), smallest first.
inline constexpr std::array<std::uint32_t, 4> k_shadow_sizes = {1024, 2048, 4096, 8192};

/// \brief The slope part of the bias, in texels of the sheared map: the filter's reach.
inline constexpr float k_shadow_bias_texels = 3.0f;

/// \brief The largest of `k_shadow_sizes` below `size`; nullopt when none is. Pure, constexpr.
/// \detail `size` need not be in the table: a size above the last entry gives the last entry, a
///   size at or below the first gives nullopt.
[[nodiscard]] constexpr std::optional<std::uint32_t> smallerShadowSize(std::uint32_t size);

/// \brief The shadow map for geometry inside `bounds` lit from `direction`, at most `max_size`.
/// \pre `bounds` not empty; `direction` unit with `direction[2] >=
///   sin(k_shadow_min_elevation_rad)`; `max_size` one of `k_shadow_sizes`.
/// \detail (the existing text, with this size rule:) `size` is the first of `k_shadow_sizes` not
///   above `max_size` with `side / (size - 2 * k_shadow_edge_texels) <=
///   k_shadow_target_texel_mm`, else `max_size`. A smaller `max_size` changes only `size`,
///   `texel_mm` and the matrix's x and y scale: the same rectangle stays covered. Pure.
[[nodiscard]] ShadowFit shadowFit(ShadowBounds const& bounds,
                                  std::array<float, 3> const& direction,
                                  std::uint32_t max_size = k_shadow_sizes.back());

/// \brief Three lookup positions (texels, along one axis of the map) and their weights.
struct ShadowFilterAxis {
    std::array<float, 3> position{};
    std::array<float, 3> weight{};
};

/// \brief Where and how strongly a fragment reads the map along one axis: the written definition
///   of the shaders' 9-sample filter, whose samples are the products of the two axes' entries,
///   divided by 144.
/// \param coord The fragment's place along the axis in texels (`uv * size`); texel k spans k to
///   k + 1, so its centre is k + 0.5.
/// \detail With `base = floor(coord + 0.5)` and `s = coord + 0.5 - base` (in [0, 1)), three
///   linearly filtered lookups at `position` with `weight` give the texels base - 3 to base + 2
///   the weights 1 - s, 3 - 2 s, 4 - s, 3 + s, 1 + 2 s and s. They sum to 12, none is negative,
///   their weighted mean centre is `coord`, and the result is continuous in `coord`. Positions
///   rise strictly. Pure.
/// \pre `coord` finite.
[[nodiscard]] ShadowFilterAxis shadowFilterAxis(float coord);
```

`src/unbound/render/line_fade.hpp`:

```cpp
/// \brief The ground slope (rise over run) at or below which no height line is drawn.
inline constexpr float k_contour_flat_slope = 0.002f;
/// \brief The ground slope from which height lines are drawn in full.
inline constexpr float k_contour_full_slope = 0.01f;

/// \brief How much of a height line's coverage survives on ground of slope `slope` (rise over
///   run). The terrain shader's `contourSlopeFade`, whose written definition this is.
/// \detail Flat ground at a height-line level lies on the line everywhere, so without this it
///   fills with the line colour. 0 for `slope <= k_contour_flat_slope` (NaN and negative values
///   included), 1 for `slope >= k_contour_full_slope` (+infinity included), between them the
///   smoothstep `t * t * (3 - 2 t)` with `t = (slope - flat) / (full - flat)`: continuous and
///   non-decreasing. Pure, constexpr.
[[nodiscard]] constexpr float contourSlopeFade(float slope);
```

`src/unbound/render/shadow_map.hpp`:

```cpp
/// \brief The shadow map's depth format. 16 bits over a map's height range are finer than the
///   lookup's constant bias (render/shadow_fit.hpp) for ranges under 1.9 km. SDL guarantees the
///   format as a depth target and as a sampled texture.
inline constexpr SDL_GPUTextureFormat k_shadow_depth_format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
```

The `ShadowMap` constructor's and class's Doxygen name `k_shadow_depth_format` where they name `k_depth_format`; `k_depth_clear` and `k_depth_compare_op` stay.

### Blast radius

`rdeps(//..., X)` at the probe's base, with the scene viewer's map data removed:
- `//src/unbound/render:shadow_fit` 28 targets, `:shadow_map` 26, `:terrain_renderer` 22, `:structure_renderer` 23. None is a header the whole tree includes, and no map bakes again.
- `:line_fade` has one direct user in `render/BUILD.bazel`, its test.

Size: about 13 files plus two `.spv`, one module, about 50 coder turns.

### Derived data

- `terrain.frag.spv` and `structure.frag.spv`: recompiled (`tools/shaders/recompile.sh`) in the same commit as their source.
- No snapshot, kernel hash, map format, baked map or hold table changes.
- `shadow_fit_test.cc` `SizeIsOneOfTheTableAndTexelMeetsTheTargetUnlessLast` lists the sizes by index 0 to 2 and fails for 8192. The coder adapts that one comparison (Sequencing step 1).
- `docs/status/presentation.md` (sun shadows; height lines) and `docs/MAP.md` lines on `shadow_map` and `shadow_fit`: the orchestrator rewrites them at merge.

## Acceptance criteria

1. `k_shadow_sizes` ends with 8192, `k_shadow_target_texel_mm` is 125 and `k_shadow_bias_texels` is 3.0; both shaders carry the same bias constants.
2. The shadow texture and both `pipe_shadow` pipelines use `k_shadow_depth_format`; no other pipeline changes its format.
3. `sunShadow` is the same code in `terrain.frag` and `structure.frag`, and both mirror `shadowFilterAxis`.
4. When `ShadowMap::render` throws, `buildShadowStage` retries with `smallerShadowSize`, logs one line per retry, and rethrows once no smaller size is left.
5. `terrain.frag` multiplies `contour_mask` by `contourSlopeFade` of the drawn triangle's slope.
6. `tools/shaders/recompile.sh --check` exits 0.
7. No file links ISSUE 26-12-20-05 or 26-11-09-05 outside `docs/reports/`, and both issue files are gone.
8. `tools/scene_viewer/scenes/shadow_a_edges.sh` exists with the five shots of Sequencing step 4.
9. For the art critic, on that script's pictures:
   - `a_base1`, `b_base2`: building shadow edges read as smooth lines with no staircase. A faint ripple on the sides of `b_base2`'s deck shadow is accepted.
   - `c_slope`: no thin dark streaks on the sunlit ground beside the shadow.
   - `d_deck` (team 1's notch, sun 8 degrees up): the shadow edge down the left of the sunlit ramp and across the face below it is one soft line without comb-like teeth. Faint thin streaks along the right-hand edge of the ramp and the face below it are accepted.
   - `e_plaza`: the floor is one even colour up to the pit's round edge, with no stepped blocks and no dotted lines there; 5 m grid lines still show.

## Test contract

`shadow_fit_test`:
- `smallerShadowSize`: each table entry after the first gives the entry before it; the first gives nullopt; 0 gives nullopt; a value above the last gives the last; a value between two entries gives the lower one. Usable in a constant expression.
- `shadowFit` with `max_size`: for every table entry and every test direction, `size <= max_size`. A box too large for the target at `max_size` gets exactly `max_size`. A box that meets the target at a smaller size gets the same fit as without the argument. Every corner of the box still lands inside the map. `texel_mm * (size - 2 * k_shadow_edge_texels)` is equal for two values of `max_size`, to within float rounding.
- `shadowFilterAxis`: derive the six texel weights from `position` and `weight` through linear filtering and check the contract: none negative beyond float rounding, sum 12, weighted mean of the texel centres equals `coord`, positions strictly rising. Inputs: a texel centre, a texel border, points just inside and outside a border, a value near 0, a value near 8192. Continuity: across a border the filtered value of a step pattern (texels below k dark, the rest lit) changes by no more than the coordinate step times a small constant. Near 8192 allow for a float spacing of about 0.001 texel.
- The filtered step pattern does not fall as `coord` rises, and is 0 and 1 at 4 texels on either side of the step.

`line_fade_test`:
- `contourSlopeFade`: 0 at and below the flat slope, at 0, for negative values and NaN; 1 at and above the full slope and at +infinity; non-decreasing between; strictly between 0 and 1 at the middle. Usable in a constant expression.

Smoke: the existing `ShadowFitSmoke` tower scenario, run for each `max_size`: the tower's foot shadow is not lit and the floor at twice the distance is lit. `//src/unbound/app:renderer_map_swap_test` and `:staged_load_test` keep covering the load path.

Do not test: the values of the sizes, the target, the bias or the slope constants; the texture format; shader text; the GPU fallback (no device in tests; the reviewer reads it).

## Playtest steps

Superseded: none. In P-REN-115 the orchestrator replaces "edge soft over about half a metre" by "edge soft over about a metre on the large TA maps, less on small ones".

- P-REN-154 Shadow edges in motion (3D, default graphics config, 1920x1080; `./play --host`, maps `katabatic_ta` then `ubd_cave`; once on the desktop card, once on the integrated GPU). On `katabatic_ta` walk, then ski along the building shadows of both bases and across a hill's shadow. On `ubd_cave` walk once round the pit's rim. Correct: shadow edges stay still and smooth while you move; the map loads without a visible stall; the frame rate on the integrated GPU stays where the game feels smooth; the cave plaza is one dark, slightly green grey up to the pit. Wrong: edges that crawl, flicker or step as you move; no shadows on the integrated GPU, or a `[render] sun shadow map ... failed` line in its console; stepped blocks round the pit. Over-corrected: shadows so soft that a pillar's shadow has no clear outline; height lines missing on slopes you can see are slopes.

## Sequencing

Each step builds and leaves the tree green. `bazel build --config=quiet` the touched targets per step, `bazel test --config=quiet //...` at the end.

1. `shadow_fit.{hpp,cpp}`: the new constants, `smallerShadowSize` (`#include <optional>`), the `max_size` parameter, `ShadowFilterAxis` and `shadowFilterAxis`. In the same commit: `k_shadow_bias_texels` and the new `sunShadow` in both shaders with their `.spv`, and in `shadow_fit_test.cc` the three-way size comparison replaced by a search over `k_shadow_sizes`.
2. `shadow_map.{hpp,cpp}`: `k_shadow_depth_format`, used for the support check and the texture; `pipe_shadow` in `terrain_renderer.cpp` and `structure_renderer.cpp`; the fallback loop in `renderer3d_impl.cpp`. These go together: a pipeline and a texture of different formats fail.
3. `line_fade.hpp` `contourSlopeFade`; its mirror and use in `terrain.frag`; the `.spv`.
4. `tools/scene_viewer/scenes/shadow_a_edges.sh`, shaped like `outline_a_maps.sh` (header with Correct and Wrong per shot from acceptance criterion 9, output under `/tmp/unbound_sv/shadow_a_edges`). Every shot: `--suit light --camera free --camera-frame world --at 300`.

   | Shot | Map | `--camera-at` | `--look-at` | `--size` |
   |---|---|---|---|---|
   | `a_base1` | `katabatic_ta` | -274000,-500000,62000 | -312292,-539387,28000 | 1920x1080 |
   | `b_base2` | `katabatic_ta` | 184220,165000,62000 | 184220,209876,30000 | 1920x1080 |
   | `c_slope` | `katabatic_ta` | -230000,-260000,75000 | -184220,-209876,30000 | 1280x720 |
   | `d_deck` | `arx_novena_ta` | 168970,-285000,52000 | 168957,-311091,46000 | 1920x1080 |
   | `e_plaza` | `ubd_cave` | 35000,-80000,24000 | 80000,-35000,10000 | 1280x720 |

5. Issues: delete the two closed files and their links ("Current state"). In `low-26-11-22-17-far-shadow-stair-steps.md` (file name and ID stay) set the title to "Lit and dark slopes look jagged from far cameras", Area "render, maps", Where to "the key light on `katabatic_t2`'s refined terrain relief", keep the camera, state that the picture is the same with `UNBOUND_NO_SUN_SHADOWS=1`, drop the sentence that blames shadow-map texels and the `arx_novena_ta` bullet (this plan fixes that view, shot `d_deck`), and set Done to "slopes of `katabatic_t2` in a 600 m free view read smooth at 720p".

No step can run in parallel with a plan that edits `terrain.frag`, `structure.frag` or `renderer3d_impl.cpp`. `feature/visual-fidelity-opus-5-6` edits `structure.frag` (its outline code), the pipeline set-up of both renderers and `renderer3d_impl.cpp`, so it meets this plan when it merges; it does not touch `sunShadow`. Its merge recompiles the `.spv` files instead of picking one side.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `probes/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
