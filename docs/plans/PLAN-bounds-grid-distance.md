# PLAN-bounds-grid-distance: graphics key for the out-of-bounds grid draw distance

Status: ready
Pair: low
Backlog source: none; developer request in the planning session: "plan a new graphics config key: out-of-bounds-grid drawing distance; value between 0 (never drawn) and 200 m; also increase the default from current to 50m."
Concept sources: none (`guidance/` has no row on the boundary grid).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The player sets how far from them the play-area boundary grid shows: a new `graphics` key `bounds_grid_distance_m`, an integer 0 to 200, default 50, applied live. 0 never draws the in-game grid. Today the distance is a fixed 20 m, which warns too late at skiing speed.

## Scope

- In:
  - The key `bounds_grid_distance_m` (graphics section, IntField 0..200, default 50, not advanced, applies live), written in `configs/default.graphics.cfg`.
  - `FrameScene::bounds_grid_distance_m`, filled from the config each frame by `shell/frame_assembly`.
  - Draw distance D = key × 1000 mm. The grid is fully drawn within D/2 of the focus, fades out (smoothstep) between D/2 and D, and is absent at D and beyond. This replaces the fixed 10 m / 20 m pair. D/2 keeps today's ratio (10/20).
  - Both in-game views follow the rule: the 3D boundary faces (`bounds_grid.frag` through `BoundsGridRenderer`) and the 2D side-view line (`drawPlayBounds2D`).
  - D = 0: the 3D tall faces are not drawn at all, and the 2D side-view line is not drawn.
- Out:
  - The map-select overview ring (3D) and the 2D bird's-eye play-bounds outline (`renderer.cpp` overview, "unfaded") stay as they are at every value, 0 included. This is the developer's decision.
  - The near-camera clear fade (`k_bounds_camera_clear_mm`) and the focus choice (ego, followed agent, camera) are unchanged.
  - First-start display presets (`serve/first_start.cpp`): they leave this key at its default.
  - A scene-viewer flag for the key. The viewer uses the `FrameScene` default.
  - A `help` tooltip string (`k_field_help`).
  - The items of `docs/issues/low-26-09-07-04-bounds-grid-overlay-fixes.md`. This plan neither closes nor touches that issue.
  - `configs/tumi.graphics.cfg` (a personal file; a missing key takes its default).

## Current state

- `src/unbound/render/bounds_grid_tuning.hpp` (target `//src/unbound/render:bounds_grid_tuning`, header-only leaf) defines:
  - `k_bounds_fade_start_mm = 20000.0` (grid absent at or beyond this distance) and `k_bounds_fade_full_mm = 10000.0` (fully drawn within it);
  - `constexpr float boundsGridFade(double distance_mm)`, which is 1 at or inside full, 0 at or beyond start, and smoothstep between. A negative distance counts as 0.
  - The developer's "30 m" guess is wrong: today the grid is gone at 20 m.
- `src/unbound/render/bounds_grid_renderer.hpp/.cpp` (`:bounds_grid_renderer`):
  - `makeBoundsGridFragUniforms(...)` packs `params = {grid_spacing_mm, k_bounds_fade_start_mm, k_bounds_fade_full_mm, 0}`.
  - `BoundsGridRenderer::render(cmd, pass, mvp, focus_xyz, overview, camera_xyz)` draws `m_tall` (in game) or `m_overview` (map select). It returns early only when the pipeline or the range is empty.
- `src/unbound/render/shaders/bounds_grid.frag`:
  - It computes `near = 1 - smoothstep(params.z /*full*/, params.y /*start*/, |frag - focus|)`.
  - In the overview branch it returns before reading `params`.
  - GLSL `smoothstep` is undefined for `edge0 >= edge1`, so the in-game path must never run with D = 0. The shader itself needs no change.
- `src/unbound/render/renderer.cpp:922` `drawPlayBounds2D(renderer, camera, map, slice, w, h, ego_has_body, ego_x_mm, ego_y_mm)`:
  - It fades each crossing by `boundsGridFade(|s_c - s_focus|)` and skips the crossing when alpha ≤ 0.01.
  - It is declared in `src/unbound/render/renderer.hpp:113` (`:backend_2d`) and called from `renderer2d_impl.cpp:253`.
- `renderer3d_impl.cpp:2143` calls `m_bounds_grid->render(cmd, pass, mvp_f, bounds_focus_x/y/z, map_select, cam_x, cam_y, cam_z)`.
- Graphics keys with the same pattern are `glow_percent` and `local_lights`:
  - `GameConfig` member with a literal default (`src/unbound/config/game_config.hpp:97-106`);
  - descriptor row `{"local_lights", ConfigSection::k_graphics, IntField{&GameConfig::local_lights, 0, 128}}` (`game_config_fields.cpp:458`);
  - a line in `configs/default.graphics.cfg`, where `config/default_config_files_test.cc` requires every descriptor key exactly once;
  - `SceneOverlays::local_lights` (`shell/frame_assembly.hpp:150`), set in `assembleFrame` (`frame_assembly.cpp:430`) and copied in `buildAssembledScene` (`:526`);
  - `FrameScene::local_lights = 32` with the doc line "The default equals `render::k_local_lights_default`" (`render/renderer_api.hpp:353-356`);
  - live-apply list: `fieldAppliesLive` (`app/config_menu.cpp:61-65`) and its doc (`app/config_menu.hpp:40-52`).
- `config` does not depend on `render`, so the default is a literal in each module, tied together by a relation test (`frame_assembly_test.cc:1288` does this for `local_lights`).

## Design

- Modules touched: `render` (tuning leaf, bounds renderer, both backends, `FrameScene`), `config` (member and descriptor), `shell` (frame assembly), `app` (live list), `configs/` (default file). No new dependency edge: `backend_2d` and `backend_3d` already depend on `:bounds_grid_tuning` (`render/BUILD.bazel` lines 2596 and 2799).
- Threads: render thread only. The value is read per frame from `FrameScene`. No sim, wire, snapshot or map-format change.
- Numbers:
  - default 50 m and range [0, 200] m: developer;
  - fully drawn within D/2: developer, keeping today's 10/20 ratio.
- `k_bounds_fade_start_mm` and `k_bounds_fade_full_mm` are removed. Every user goes through the new helpers.
- Key placement:
  - descriptor row directly after `local_lights`, which puts its serialized line after `local_lights = 32` in `configs/default.graphics.cfg`: `bounds_grid_distance_m = 50`;
  - not in `k_advanced_keys`;
  - added to `fieldAppliesLive`'s graphics list.
- `GameConfig` comment (copy):
  ```cpp
  // How far from the player the out-of-bounds grid shows, in metres, 0 to 200; graphics
  // section; applies live. Out-of-range or non-integer values keep the default and warn. The
  // grid is fully drawn within half this distance and fades out toward it; 0 never draws it
  // in game (the map-select border still shows).
  int bounds_grid_distance_m = 50;
  ```
- 3D (`renderer3d_impl.cpp`) passes `static_cast<float>(render::boundsGridDrawDistanceMm(s.bounds_grid_distance_m))` as the new last argument of `m_bounds_grid->render`.
- 2D (`renderer2d_impl.cpp`) passes `render::boundsGridDrawDistanceMm(s.bounds_grid_distance_m)` as the new last argument of `drawPlayBounds2D`. At D = 0, `boundsGridFade` returns 0, so the existing alpha ≤ 0.01 skip removes the line. No extra branch is needed.

### Public API sketch

`src/unbound/render/bounds_grid_tuning.hpp`. These replace `k_bounds_fade_start_mm`, `k_bounds_fade_full_mm` and the one-argument `boundsGridFade`:

```cpp
/// \brief Default of the graphics key `bounds_grid_distance_m` and of
///   `FrameScene::bounds_grid_distance_m`, in metres.
inline constexpr int k_bounds_grid_distance_default_m = 50;

/// \brief Largest value of the graphics key `bounds_grid_distance_m`, in metres.
inline constexpr int k_bounds_grid_distance_max_m = 200;

/// \brief The boundary grid's draw distance in world millimetres for a `bounds_grid_distance_m`
///   setting: `clamp(distance_m, 0, k_bounds_grid_distance_max_m) * 1000`.
/// \detail Total: a negative setting gives 0, one above the maximum gives the maximum's
///   millimetres. Pure, constexpr.
[[nodiscard]] constexpr double boundsGridDrawDistanceMm(int distance_m);

/// \brief The distance within which the boundary grid is fully drawn, for draw distance
///   `draw_distance_mm`: `max(0, draw_distance_mm) / 2`.
/// \detail Pure, constexpr.
[[nodiscard]] constexpr double boundsGridFadeFullMm(double draw_distance_mm);

/// \brief Distance fade of the boundary grid for draw distance D = `draw_distance_mm`.
/// \detail D <= 0: 0 for every distance (the grid is never drawn). D > 0: 1 at or inside
///   `boundsGridFadeFullMm(D)`, 0 at or beyond D, `1 - smoothstep` between (the exact curve
///   bounds_grid.frag applies, so the 2D side view and the 3D faces agree; 0.5 at the midpoint
///   3D/4). A negative `distance_mm` is treated as 0. Non-increasing in `distance_mm`,
///   non-decreasing in D. Pure, constexpr.
[[nodiscard]] constexpr float boundsGridFade(double distance_mm, double draw_distance_mm);
```

`src/unbound/render/bounds_grid_renderer.hpp`:

```cpp
/// \brief Packs the block: focus = {x, y, z, overview ? 1 : 0}, colour copied r, g, b, a,
///   params = {style.grid_spacing_mm, draw_distance_mm, boundsGridFadeFullMm(draw_distance_mm), 0},
///   camera_pos_mm = {camera_x_mm, camera_y_mm, camera_z_mm, 0}, and shape from `bounds` (as today).
/// \detail Pure; packs `draw_distance_mm` as given (render() never draws the in-game faces
///   when it is <= 0).
[[nodiscard]] BoundsGridFragUniforms makeBoundsGridFragUniforms(
    float focus_x_mm, float focus_y_mm, float focus_z_mm, bool overview, BoundsStyle const& style,
    float camera_x_mm, float camera_y_mm, float camera_z_mm, PlayBoundsMm const& bounds,
    double draw_distance_mm);

/// \brief Records the boundary wall draw into `pass`: the tall in-game geometry, or the flat
///   overview ring when `overview` is set.
/// \pre `pass` is already begun with a depth target; call after every opaque pass.
/// \detail ...as today, plus: `draw_distance_mm` is the in-game draw distance
///   (render::boundsGridDrawDistanceMm). When `overview` is false and `draw_distance_mm <= 0`,
///   nothing is recorded (no uniform push, no draw). With `overview` set it is ignored.
void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
            float focus_x_mm, float focus_y_mm, float focus_z_mm, bool overview,
            float camera_x_mm, float camera_y_mm, float camera_z_mm, float draw_distance_mm);
```

The file header comment and the `BoundsGridFragUniforms` brief say "fade_start_mm, fade_full_mm". They stay correct; only the mentions of `k_bounds_fade_*` are reworded to "the draw distance and its fully-drawn half".

`src/unbound/render/renderer.hpp`: `drawPlayBounds2D(..., double ego_y_mm, double draw_distance_mm)`. Its brief changes to "faded by `boundsGridFade(distance, draw_distance_mm)` from the ego (or the camera's own centre when it has no body), the same way the 3D faces fade; `draw_distance_mm <= 0` draws nothing".

`src/unbound/render/renderer_api.hpp`, in `FrameScene` after `local_lights`:

```cpp
/// How far from the focus the in-game boundary grid shows, in metres (`graphics` config
/// `bounds_grid_distance_m`, applied live); the renderers clamp it to [0, 200] through
/// render::boundsGridDrawDistanceMm. 0 draws neither the 3D faces nor the 2D side-view line;
/// the map-select ring and the 2D bird's-eye outline draw at every value. The default equals
/// `render::k_bounds_grid_distance_default_m`.
int bounds_grid_distance_m = 50;
```

`src/unbound/shell/frame_assembly.hpp`, in `SceneOverlays` after `local_lights`:

```cpp
/// assembleFrame sets it to the config's `bounds_grid_distance_m`; buildAssembledScene copies
/// it into FrameScene::bounds_grid_distance_m.
int bounds_grid_distance_m = 0;
```

`src/unbound/app/config_menu.hpp` `fieldAppliesLive` doc: add `bounds_grid_distance_m` after `local_lights` in the graphics list.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `render/renderer_api.hpp` | `//src/unbound/render:api` | 200 |
| `config/game_config.hpp` | `//src/unbound/config:config` | 97 |
| `render/bounds_grid_tuning.hpp` | `:bounds_grid_tuning` | 21 |
| `render/renderer.hpp` | `:backend_2d` | 14 |
| `render/bounds_grid_renderer.hpp` | `:bounds_grid_renderer` | 14 |
| `shell/frame_assembly.hpp` | `//src/unbound/shell:frame_assembly` | 11 |

- The two wide headers (`api`, `config`) get one additive field each, isolated in step 1 and API-stable.
- Size: about 16 files, 2 of them existing tests that follow the API: `game_config.hpp`, `game_config_fields.cpp`, `configs/default.graphics.cfg`, `renderer_api.hpp`, `bounds_grid_tuning.hpp`, `bounds_grid_renderer.hpp/.cpp`, `renderer.hpp/.cpp`, `renderer2d_impl.cpp`, `renderer3d_impl.cpp`, `frame_assembly.hpp/.cpp`, `config_menu.hpp/.cpp`, `bounds_grid_tuning_test.cc`, `bounds_grid_renderer_test.cc`.
- That spans five modules (render, config, shell, app, configs), which is over the size limit by file and module count. It stays one plan because every edit is a few lines of an existing pattern (`local_lights`). Expect about 30 to 40 coder turns. Splitting it would ship either a key that does nothing or a renderer field nobody sets.

### Derived data

- The 3D scene-viewer screenshots near a boundary change, because the default fade moves from 10/20 m to 25/50 m. Nothing is baked from them, and no stored reference image pins them. Out of scope.
- Snapshot version, wire format, maps, kernel hash, hold tables: none.
- `docs/status/presentation.md` / `config.md`: the orchestrator records the new key when the plan lands.

## Acceptance criteria

1. `parseGameConfig("bounds_grid_distance_m = N\n")` keeps N for N in {0, 200}. N in {-1, 201, `abc`, `12.5`} keeps the default and adds a warning.
2. `GameConfig{}.bounds_grid_distance_m == FrameScene{}.bounds_grid_distance_m == render::k_bounds_grid_distance_default_m == 50`.
3. The key sits in `ConfigSection::k_graphics`, is not advanced, and `fieldAppliesLive` returns true for it.
4. `configs/default.graphics.cfg` contains `bounds_grid_distance_m = 50` directly after `local_lights = 32`, and `default_config_files_test` passes.
5. `k_bounds_fade_start_mm` and `k_bounds_fade_full_mm` no longer exist: `grep -rn k_bounds_fade_ src tools` is empty.
6. `boundsGridFade(d, D)` matches its Doxygen in every class of the test contract.
7. `makeBoundsGridFragUniforms(..., D).params[1] == D` and `.params[2] == boundsGridFadeFullMm(D)`.
8. `BoundsGridRenderer::render` returns before any `SDL_Push*`/draw call when `!overview && draw_distance_mm <= 0` (reviewer reads `bounds_grid_renderer.cpp`).
9. `renderer3d_impl.cpp` and `renderer2d_impl.cpp` pass `render::boundsGridDrawDistanceMm(s.bounds_grid_distance_m)` (the 3D call cast to float). The map-select (`map_select`) and bird's-eye overview calls draw as before.
10. A config value reaches `FrameScene::bounds_grid_distance_m` through `assembleFrame` then `buildAssembledScene` unchanged.
11. `bounds_grid.frag` is unchanged.

## Test contract

- `boundsGridDrawDistanceMm(int)`:
  - In range: for m in {0, 1, 199, 200} it returns m × 1000.
  - Below the range: -1 and `INT_MIN` return 0.
  - Above the range: 201 and `INT_MAX` return `k_bounds_grid_distance_max_m * 1000`.
  - Non-decreasing over the whole int range.
- `boundsGridFadeFullMm(double)`:
  - For D in {0, 1, 50000, 200000} it returns D/2.
  - A negative D returns 0.
- `boundsGridFade(distance, D)`:
  - D ≤ 0, tested at D in {0, -1}: 0 at distance 0, at 1 and at 1e6.
  - D > 0, tested at the default (`boundsGridDrawDistanceMm(k_bounds_grid_distance_default_m)`), at 1 m and at the maximum:
    - exactly 1 at distance 0, at full − 1 and at full = `boundsGridFadeFullMm(D)`;
    - exactly 0 at D and at D + 1;
    - 0.5 at (full + D)/2;
    - strictly between 0 and 1 at full + 1 and at D − 1.
  - A negative distance equals distance 0.
  - Monotonic: non-increasing over a 40-step sweep of distance in [0, 1.5 D], and non-decreasing in D at a fixed distance (sweep D over 0..200 m).
- `makeBoundsGridFragUniforms(..., D)`:
  - `params[1] == float(D)` and `params[2] == float(boundsGridFadeFullMm(D))` for D in {0, default, max}.
  - The existing focus, colour, camera and shape tests keep their intent, with the new argument added.
- Config:
  - Criterion 1's parse classes.
  - A serialize then parse round trip at 0, 50 and 200.
  - `parseGameConfigDomain(ConfigSection::k_graphics, "bounds_grid_distance_m = 0\n")` gives 0.
  - The schema JSON object for the key has kind int, min 0, max 200, default 50, no `"advanced"`.
  - Criterion 3.
- Defaults relation (shell test, which sees both modules): criterion 2.
- Smoke: set the config's `bounds_grid_distance_m` to a non-default value (`GameConfig{}.bounds_grid_distance_m == 7 ? 8 : 7`). Run `assembleFrame` and then `buildAssembledScene` through the existing `frame_assembly_test` fixture. `FrameScene::bounds_grid_distance_m` equals it, and the same holds for 0.
- Do not test:
  - the shader;
  - GPU draw recording;
  - the 0.01 alpha skip threshold;
  - screenshots;
  - any tuning constant other than the documented default 50 and maximum 200.

## Playtest steps

`P-CFG-44` Out-of-bounds grid distance:
1. Run `./play`, start a match on a map with a reachable edge (`raindance_t1`), and open Esc → graphics settings without "advanced options". `bounds_grid_distance_m` is listed after `local_lights` and shows 50.
2. Walk toward the edge in third person:
   - Correct: the yellow grid starts to appear about 50 m out and is at full strength by about 25 m.
   - Wrong: it is still at 20 m.
3. Set the key to 0 without leaving the match:
   - Correct: the grid is gone even when touching the edge. The map-select border (spawn screen) still shows.
   - Over-corrected: the map-select border is gone too.
4. Set it to 200: the grid is faint from across a mid-size map and solid within about 100 m.
5. Repeat step 3 in the 2D view (`render_mode = 2d`, restart): with 0 the side-view boundary line is gone, and with 50 it shows within 50 m.

## Sequencing

1. **Shared fields (wide rebuild, additive only).**
   - Add the `GameConfig::bounds_grid_distance_m` member with the comment from Design.
   - Add the descriptor row after `local_lights` in `game_config_fields.cpp`: `{"bounds_grid_distance_m", ConfigSection::k_graphics, IntField{&GameConfig::bounds_grid_distance_m, 0, 200}}`.
   - Add the line `bounds_grid_distance_m = 50` after `local_lights = 32` in `configs/default.graphics.cfg`.
   - Add `FrameScene::bounds_grid_distance_m = 50` with its Doxygen.
   - `bazel build //...` and `bazel test //src/unbound/config/...` are green. Nothing reads the field yet.
2. **Render.**
   - In `bounds_grid_tuning.hpp`, add the two constants and the three functions, and remove `k_bounds_fade_start_mm`/`k_bounds_fade_full_mm`.
   - Change `makeBoundsGridFragUniforms` and `BoundsGridRenderer::render` (new last parameter, early return at criterion 8).
   - Change `drawPlayBounds2D` (new last parameter, `boundsGridFade(..., draw_distance_mm)`).
   - Pass `render::boundsGridDrawDistanceMm(s.bounds_grid_distance_m)` at `renderer3d_impl.cpp:2143` (as float) and `renderer2d_impl.cpp:253`.
   - Update the call sites in `bounds_grid_tuning_test.cc` and `bounds_grid_renderer_test.cc` to the new signatures, passing `boundsGridDrawDistanceMm(k_bounds_grid_distance_default_m)`. Rewrite the fade tests' references to the removed constants against `boundsGridFadeFullMm(D)` and D, keeping their intent, and list them under "Tests I rewrote or deleted".
   - `bazel test //src/unbound/render/...` is green.
3. **Plumbing.**
   - Add `SceneOverlays::bounds_grid_distance_m`, set it in `assembleFrame` next to `local_lights`, and copy it in `buildAssembledScene` next to `local_lights`.
   - Add the key to `fieldAppliesLive` in `config_menu.cpp` and to its doc in `config_menu.hpp`.
   - `tools/run_tests.sh` is green.

Steps 2 and 3 have disjoint files and each builds on step 1 alone. This plan conflicts with any concurrent plan that edits `renderer3d_impl.cpp` near the bounds pass or `frame_assembly.cpp`'s overlay block. The edits there are only a few lines.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric premise; no probe needed. Derived data listed.
- [x] P-CFG-44 is free (last is P-CFG-43); issue 26-09-07-04 exists; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the shared-header edits are step 1 of their own; the size overrun is stated with its reason.
- [x] Simulation invariants untouched (render and config only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
