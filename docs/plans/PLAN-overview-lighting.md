# PLAN-overview-lighting: far views keep their light

Status: ready
Pair: normal (recommended; look-judged but small. Shaders plus one pure leaf, no sim, wire or threading change.)
Backlog source: none. Developer report in the planning session: with the new lighting, the 3D overview seen during the death zoom-out and from the spectator overview camera is very dark, and it looks as if the light is dropped once the camera is far away. Decision: also light the map-select overview with the map's scene light.
Concept sources: none (render presentation only).
Owner of the plan: planner + developer.

## Goal

A far camera should show the map as lit as a near one. The death zoom-out, the spectator top view (`ui::topViewPose`) and the map-select overview (death and spectator spawn screen) should all read in the map's own light, with no dark cut when the view changes. Today two independent causes make far views dark. This plan fixes both.

## Scope

- In:
  1. Terrain grid lines, terrain height lines and structure grid lines fade out as their on-screen spacing shrinks. Far terrain then shows its fill colour, not a carpet of lines.
  2. The map-select overview (`map_select`) uses the map's scene light (ambient plus key, no sun shadow, no local lights), not shadeless full light. The overview grey-by-height blend is removed from `terrain.frag` and `structure.frag`.
- Out:
  - `bounds_grid.frag` (the play-area boundary grid) keeps its own rule.
  - The overview keeps grid and height lines off (`overview ? 0 : alpha`, unchanged).
  - No sun shadow in overview (stays `noShadow()`).
  - No camera, overview-framing or map-colour changes.
  - Skatepark moonlight contrast stays with ISSUE 26-11-18-14.

## Current state

The causes below were measured at BASE `fd89f90` (probes `generated/probe/overview-dark-1/` and `overview-dark-2/`).

- **Cause 1, the line carpet.** In `render/shaders/terrain.frag` and `structure.frag`, `lineMask(coord, spacing, width_px)` keeps a line `width_px` screen pixels wide at any distance:
  - `width = max(fwidth(coord) * width_px, k_min_line_width_mm)`.
  - The terrain grid is every 5 m (`k_grid_spacing_mm = 5000`, half-width 1.25 px). Terrain height lines are every 2 m (`k_contour_spacing_mm = 2000`, 1 px). The structure grid is every 1 m (`k_grid_spacing_mm = 1000`).
  - Seen from far away, the spacing in pixels drops to a few pixels and the dark lines cover most of the surface.
  - Probe overview-dark-2 used a free gameplay camera at (0, −H/2, H) looking at the origin. Central-crop mean red:
    - raindance_t1: 142 at H = 20 m, 114 at 50 m, 98 at 100 m, 81 at 200 m, 64 at 400 m, 45 at 800 m.
    - katabatic_t2: 85 at 20 m down to 40 at 800 m.
  - Sanity line passed: the third-person shot reproduced overview-dark-1's 128/131/126.
  - Sun shadows are not the cause: at 400 m, `UNBOUND_NO_SUN_SHADOWS=1` left the means unchanged to 0.1.
  - The 400 m image shows the terrain covered by grid and contour lines.
- **Cause 2, overview grading.** `renderer3d_impl.cpp` sets `map_select = !playing`. The death and spectator spawn screens are not `k_playing` (`shell/death.cpp` `openSpawnScreen`), so they render as map-select.
  - In that mode `render::sceneLight(map, /*overview=*/true)` returns `k_neutral_scene_light` (`scene_light.cpp`).
  - Both shaders then use `light = overview ? vec3(1.0) : …`.
  - They then blend toward a height grey ramp: terrain `k_overview_gray_strength = 0.9` (min 0.1, max 1.0), structures 0.2 (min 0.14).
  - Measured overview means: about 70/255, colourless, on raindance_t1, katabatic_t2 and skatepark; testbed (no sun) 76. The same raindance terrain in third person reads green at about 110–130.
- `render/scene_light.hpp`: `sceneLight(GameMap const&, bool overview)`. Its only production caller is `renderer3d_impl.cpp:1591`. Tests: `scene_light_test.cc`, `terrain_renderer_test.cc`.
- No C++ mirror of `lineMask` exists today.
- The shaders are GLSL with checked-in `.spv`. After editing a `.frag`, regenerate with `tools/shaders/recompile.sh`.

## Design

Module: `render` only. New leaf `:line_fade` (header only, no deps). `terrain_renderer`, `structure_renderer` and `backend_3d` are unchanged in their deps.

1. **Line fade.** Add a new leaf `src/unbound/render/line_fade.hpp`. It is the written definition the two shaders mirror ("source: render/line_fade.hpp. Keep in sync.", like the shadow constants).
   - Constants:
     - `k_line_fade_start_px = 16.0f`: from this on-screen spacing down, lines start to fade.
     - `k_line_fade_end_px = 6.0f`: at or below this spacing, lines are gone.
     - Engineering choice: at 16 px a 1.25 px half-width line covers about 2·1.25/16 ≈ 16% of a cell, which still reads as a grid. At 6 px it would cover about 40%, which is where the carpet starts.
   - In both shaders, `lineMask` multiplies its result by `lineFade(spacing / max(fwidth(coord), k_min_line_width_mm))`.
   - This applies to every `lineMask` call: the terrain grid x/y, terrain height lines and the structure grid x/y/z.
   - The structure crease outline (`outlineComponentMask`) is not a repeating grid and is unchanged.
2. **Overview light.**
   - `sceneLight` loses its `overview` parameter: `sceneLight(GameMap const& map)`.
   - The renderer passes the same light in every mode. The shadow binding stays `map_select ? noShadow() : …`, and `packLocalLights(..., map_select)` still packs none in overview.
   - In `terrain.frag` and `structure.frag`, the `light` term no longer branches on `overview`: it is always `k_ambient * ambient + k_diffuse * lambert * sunShadow(...) * key`. `sunShadow` already returns 1 when `shadow_params.w < 0.5`, which is the overview's `noShadow()`.
   - Delete the `if (overview) { … mix toward g … }` block and the `k_overview_gray_*` constants in both shaders. Update the shader comments that call overview "shadeless".
   - `overview` stays in use for grid and height-line alpha and the structure outline fallback, which are unchanged.
   - The entity shader receives the same scene light. Agents in the overview are then lit by the map's light like in play, which is intended.

### Public API sketch

```cpp
// src/unbound/render/line_fade.hpp
/// \brief The on-screen spacing (px) between neighbouring grid or height lines from which they
///   start to fade out.
inline constexpr float k_line_fade_start_px = 16.0f;
/// \brief The on-screen spacing (px) at or below which grid and height lines are not drawn.
inline constexpr float k_line_fade_end_px = 6.0f;

/// \brief How much of a repeating line's coverage survives when neighbouring lines lie
///   `spacing_px` screen pixels apart. The terrain and structure shaders' `lineFade`, whose
///   written definition this is.
/// \detail 0 for `spacing_px <= k_line_fade_end_px` (NaN included), 1 for
///   `spacing_px >= k_line_fade_start_px` (+infinity included), between them the smoothstep
///   `t * t * (3 - 2 t)` with `t = (spacing_px - end) / (start - end)`: continuous and
///   non-decreasing in `spacing_px`. Pure, constexpr.
[[nodiscard]] constexpr float lineFade(float spacing_px);
```

```cpp
// src/unbound/render/scene_light.hpp (changed)
/// \brief The scene light of `map` for a frame, for every camera (play, follow, death zoom,
///   spectator and the map-select overview alike).
/// \pre (unchanged)
/// \detail `k_neutral_scene_light` when `map.sky_color` is set and when `map.skybox.sun` is
///   empty. Otherwise (unchanged) `direction = sunDirection(*map.skybox.sun)`, `key = sun.color *
///   sun.intensity`, `ambient = (sun.ambient, …)`. Pure.
[[nodiscard]] SceneLight sceneLight(GameMap const& map);
```

The `worldLightAt` Doxygen drops "In overview the shaders use (1, 1, 1) instead". It becomes: "the shaders use this term in every mode; overview differs only in having no sun shadow and no local lights."

### Blast radius

- `//src/unbound/render:scene_light`: 38 rdeps (render subtree and its users). It is a signature change with one production caller.
- `:line_fade`: new, depended on only by its test. The shaders are embedded, so there is no C++ edge.
- About 7 files: `line_fade.hpp`, `render/BUILD.bazel`, `scene_light.hpp/.cpp`, `renderer3d_impl.cpp`, `terrain.frag(.spv)`, `structure.frag(.spv)`.
- One module. About 40–60 coder turns.

### Derived data

- `terrain.frag.spv` and `structure.frag.spv` are regenerated (`tools/shaders/recompile.sh`).
- Snapshot version, maps, kernel hash and layouts are unchanged.
- Tests that pass `sceneLight(map, false)` need the new signature (tester).

## Acceptance criteria

- `src/unbound/render/line_fade.hpp` exists with the sketch's declarations. `render/BUILD.bazel` has `:line_fade` and a test target for it.
- `terrain.frag` and `structure.frag` each carry `k_line_fade_start_px` and `k_line_fade_end_px` with the values of `line_fade.hpp` and a "Keep in sync" comment. They define a `lineFade` matching the header's smoothstep, and `lineMask` returns its old value times `lineFade(spacing / max(fwidth(coord), k_min_line_width_mm))`.
- `grep -n "k_overview_gray\|overview ? vec3(1.0)" src/unbound/render/shaders/*.frag` matches nothing.
- `sceneLight` takes only the map. `renderer3d_impl.cpp` calls `render::sceneLight(*m_map)`, and the shadow and local-light overview gates are unchanged.
- A scene-viewer render of raindance_t1 with a free camera at (0, −200000, 400000) looking at the origin has a central-50% mean red of at least 100/255. This is the probe's 20 m–50 m level; it was 64 at BASE. The art critic or reviewer can run it with the overview-dark-2 command line.
- The map-select render of raindance_t1 (`--menu map-select`) shows the terrain's own green, not grey. Its central mean is not below BASE's 70.

## Test contract

- `lineFade`:
  - Classes: below end, between, above start.
  - Boundaries: `end - 1e-3` → 0, `end` → 0, `end + 1e-3` → in (0, 0.001), `start - 1e-3` → in (0.999, 1), `start` → 1, `start + 1e-3` → 1.
  - Midpoint `(start + end) / 2` → 0.5 (smoothstep symmetry).
  - Monotone over a sweep, 0 for negative and NaN input, 1 for +inf.
  - Assert relations to the constants, never the 6/16 literals.
- `sceneLight(map)`:
  - With a sun it returns the same as today's `sceneLight(map, false)` (key = colour × intensity, ambient, direction = `sunDirection`).
  - It returns neutral with `sky_color` set or no sun.
  - No overview variant exists any more (compile-level; nothing to assert).
- Smoke: the existing terrain and structure renderer smoke tests keep passing. `shader_embed_test` still finds both shaders.
- Do not test: the fade constants' values, shader output pixels, the absolute brightness of a map.

## Playtest steps

P-REN-121, 1280×720 and 1920×1080, maps raindance_t1, katabatic_t2 and skatepark:
1. Die (`/kill` or fall) with the kill cam on, and watch the zoom-out to the overview.
   - Correct: the terrain keeps its colour and brightness while rising; the grid thins out and vanishes smoothly; there is no dark cut when the map-select overview appears.
   - Wrong: the terrain darkens as the camera rises, or the overview turns grey.
   - Over-corrected: the grid is gone already at normal jetting height (about 20–50 m above ground).
2. Spectate and press the top-view key.
   - Correct: the map reads in its sun or moon light, with shading on the hills.
   - Moonlit skatepark stays darker than the day maps by design.
3. In play, the grid at your feet and up to about 50 m away looks as before.

## Sequencing

1. Add `line_fade.hpp` and the `:line_fade` BUILD target. Builds alone.
2. Add `lineFade` and the constants to both shaders, apply them in `lineMask`, and regenerate the `.spv`. Builds alone.
3. Change the `sceneLight` signature, its caller and the Doxygen in one commit, and fix compile breaks in the existing tests by dropping the `false` argument. Builds alone.
4. Remove the overview light branch and the grey blend from both shaders, regenerate the `.spv`, and update the comments.

It can run in parallel with other plans that do not touch `render/shaders/terrain.frag`, `structure.frag` or `scene_light.*`.

## Open questions

None.

## Ready checklist (planner)

- [x] API Doxygen complete.
- [x] Numbers sourced (fade constants are an engineering choice, reasoned above).
- [x] Current state cited from code and probes overview-dark-1 and overview-dark-2, BASE `fd89f90`, sanity passed.
- [x] P-REN-121 is free; no issue IDs are named except 26-11-18-14 (exists).
- [x] No new dependency edge.
- [x] Blast radius filled; one module.
- [x] No sim impact.
- [x] Criteria and tests cover both In lines.
- [x] Open questions empty.
