# PLAN-add-fov: Field of view for the 3D view — configurable range, zoom keys, wheel zoom in first person, smooth transition

Status: in-progress (coder live since 2026-09-04 from main `dd84e11`, alongside PLAN-classic-maps second half in maps/ + world/)
Backlog source: docs/backlog/add-fov.md
Concept sources: `csvs/unbound - gunplay.csv` row "zoom — available with all weapons at all times, different zoomlevels or seamless (option if fov-scaled sensitivity or not)"; `docs/TARGET.md` "Parameterizable HUD + web GUI to configure it" (every player-facing knob is a config field the browser panel and the in-game menu render from one schema)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The 3D view gets a player-set field of view: a rest value plus a zoomed-in minimum and a wide maximum, all live in the config menu and browser panel, driven by keys (hold-to-zoom, step, set-to-min/max, reset) and by the mouse wheel in first person, with a timed glide between values. Weapon next/prev leave the mouse wheel, which hands the wheel back to the renderer: 2D zoom and 3D dolly work again. This is the "zoom available at all times, seamless" row of the gunplay concept, built on the schema-driven config so it costs no UI code.

## Scope

- In:
  - Five `graphics` config fields: `fov_min_deg`, `fov_deg`, `fov_max_deg` (each 20–120, defaults 45 / 90 / 110), `fov_step_deg` (1–100, default 5), `fov_transition_ms` (0–5000, default 100). All apply live.
  - The FOV number is the **horizontal** field of view in degrees at the window's real aspect; vertical is derived (`2·atan(tan(h/2)/aspect)`). Vertical and horizontal are coupled by that one number.
  - Seven `input` bindings: `bind_fov_hold_in` (default Mouse Middle), `bind_fov_hold_out` (default Left Alt), `bind_fov_step_in`, `bind_fov_step_out`, `bind_fov_min`, `bind_fov_max`, `bind_fov_reset` (unbound). Hold keys are levels; the other five are key-down edges.
  - An unbound mouse-wheel notch in **first person** steps the FOV (`fov_step_deg`; wheel up = zoom in). In every other view the unbound notch keeps its existing meaning (2D pixel zoom, 3D chase/third dolly).
  - `bind_weapon_next` / `bind_weapon_prev` default to unbound (were Mouse Wheel Down / Up).
  - The shell computes a target FOV per frame from the keys and hands it to the renderer through `FrameScene` (target + transition time); the 3D backend glides the current FOV to the target and applies it to every perspective camera (chase, third, first, spawn preview, fly). The map-select camera is orthographic and untouched.
  - New pure leaves: `render/fov.hpp` (range normalisation, key commands → target, transition, horizontal→vertical), `app/fov_input.hpp` (action levels → FOV commands).
- Out (non-goals and follow-ups):
  - FOV-scaled mouse sensitivity (the concept row's "option if fov-scaled sensitivity or not") — follow-up, needs a `bool` field and a factor in the mouselook site.
  - A single three-handle slider widget for min/rest/max (the draft's "slider with three bars"): the schema has no such field kind; three plain int fields deliver the three queryable values today. Follow-up if wanted: new `FieldSpec` kind + browser + ImGui rows.
  - Wheel-FOV in third person or the side view (wheel stays dolly / 2D zoom there).
  - A toggle-zoom key, per-weapon zoom levels, a zoom overlay/reticle, sound.
  - Persisting the stepped FOV across launches (the base restarts at `fov_deg`).
  - Removing `k_map_cam_vertical_fov` (unused already; leave it).

## Current state

- Cameras: `render/camera3d.hpp` `Camera3D{position, yaw, pitch, vertical_fov (rad, perspective only), near_mm, far_mm, orthographic, ortho_half_height_mm}`; `projectionMatrix(camera, aspect)`, `worldToScreen`, `screenRay` all read `vertical_fov`. `render/view_cameras.hpp` `updateChaseCamera` / `updateThirdPersonCamera` / `updateFirstPersonCamera` position the cameras and each writes `camera->vertical_fov = k_chase_vertical_fov` (`render/view_tuning.hpp`, 1.0 rad ≈ 57.3° vertical ≈ 88° horizontal at 16:9). `render/renderer3d_impl.cpp` owns `m_chase`, `m_third`, `m_first`, `m_fly`, `m_spawn_preview`, `m_map_camera`, the dolly distances, and `onMouseWheel(wheel_y, view_mode)` (dolly; a no-op in `k_first`). `integrateFly` integrates the debug camera from `s.now_ns`.
- Scene contract: `render/renderer_api.hpp` `FrameScene` (SDL-free; `now_ns`, `view_mode`, `look_*`, follow/spawn-preview fields), built by `app/frame_scene.hpp` `buildFrameScene(FrameSceneInput)` (shared with `tools/scene_viewer`). `Renderer::onMouseWheel` doc: "2D zoom, or dolly the active 3D gameplay camera".
- Wheel routing (`app/main.cpp` ~1518): a notch sets `WheelNotches` for `sampleActions` and reaches `renderer->onMouseWheel` only when `wheelDirectionBound(bindings, bit)` is false. Today both directions are bound (weapon next/prev), so the renderer never sees the wheel — this is why 2D zoom is dead.
- Input: `input/keymap.hpp` `InputAction` enum (`k_move_left` … `k_weapon_last`, `k_count`), `ActionLevels = std::array<bool, k_count>`; `KeyMapper::map` reads named indices only. `input/input_sampler.hpp` `InputBindings` (one `Action{keys[2], mouse_mask, wheel_mask}` per `InputAction`), `sampleActions`, `wheelDirectionBound`. `app/binding_resolve.hpp` `resolveAction` (keys, mouse buttons incl. "Mouse Middle", wheel names). `main.cpp` `apply_bindings` lambda resolves every `bind_*`; `levels` are sampled once per frame when `simInputLive`.
- Config: `config/game_config.hpp` `GameConfig` (graphics: `window_*`, `max_render_fps`, `master_volume_percent`, `render_mode`, `view_mode`; input: `Binding bind_*`), `config/game_config_fields.cpp` descriptor table (`IntField{member, min, max}` etc.; an out-of-range value in a file is a warning and the default stays). `configs/default.graphics.cfg` / `default.input.cfg` are pinned by `config/default_config_files_test` (every key present once, zero warnings, serialise fixed point). `game_config_test.cc` ~229–256 pins the weapon next/prev wheel defaults. `app/config_menu.hpp` `fieldAppliesLive` (+ `config_menu_test.cc` "OtherGraphicsFieldsAreNotLive"). Live-apply pattern in `main.cpp` ~2309: diff `config.<field>` against a local copy each frame.
- Docs: `docs/KEYS.md` rebindable table + hard-coded table; STATUS.md bullets "In-game config menu" (live-apply list) and "Spectator camera"; no ISSUES entry covers FOV or the dead 2D zoom.

## Design

### Numbers (all engineering choices unless noted)

| Name | Value | Where | Source |
|---|---|---|---|
| `k_fov_hard_min_deg` / `k_fov_hard_max_deg` | 20 / 120 | `render/fov.hpp`; mirrored as the `IntField` min/max of the three `fov_*_deg` fields (pinned equal by `app/fov_input_test.cc`) | draft "hard limits 20-120" |
| `fov_deg` default | 90 | `GameConfig`, `configs/default.graphics.cfg` | draft "default to 90 degree"; horizontal at real aspect (developer decision 2026-09-04): on 16:9 this is within 2° of today's view |
| `fov_min_deg` / `fov_max_deg` defaults | 45 / 110 | same | zoom-in ≈ 2.4× magnification (tan ratio), wide end short of the hard limit; playtest-tunable |
| `fov_step_deg` default, range | 5, [1, 100] | same | one wheel notch = 5°, nine notches span 45→90 |
| `fov_transition_ms` default, range | 100, [0, 5000] | same | draft "min 0 = instant, default 100 ms" |
| Interpolation | linear in degrees over `fov_transition_ms`, restarted from the current value on every target change | `render/fov.hpp` | simplest; the draft asks for a time-to-reach, not a curve |
| Vertical from horizontal | `2·atan(tan(h_rad/2)/aspect)`, `aspect = width/height` | `render/fov.hpp` | developer decision 2026-09-04 |

### Modules and dependency direction

- **New `render/fov.hpp` + `fov.cpp`** (`cc_library` `//src/unbound/render:fov`, no deps; test `fov_test.cc`). Pure data + algorithm: hard limits, `FovRange`, `normalizeFovRange`, `FovCommands`, `FovControlState`, `applyFovCommands`, `FovTransition`, `advanceFovTransition`, `verticalFovRad`. Add `render:backend_3d -> render:fov` to `scripts/dependency_rules.txt` (`app -> *` already covers the shell). Not added to the `:common` umbrella (the 2D backend has no use for it).
- **New `app/fov_input.hpp`** (header-only `cc_library` `//src/unbound/app:fov_input`, deps `//src/unbound/input:keymap`, `//src/unbound/render:fov`; test `fov_input_test.cc`): `fovCommandsFromLevels(levels, prev_levels)` — the edge detection for the five edge actions, the levels for the two hold actions. Same shape as `app/mouselook_pitch.hpp`.
- **`input/keymap.hpp`**: seven new `InputAction` enumerators before `k_count`: `k_fov_hold_in`, `k_fov_hold_out`, `k_fov_step_in`, `k_fov_step_out`, `k_fov_set_min`, `k_fov_set_max`, `k_fov_reset`. `KeyMapper::map` never reads them (they are view, not sim, commands); say so in the enum's Doxygen. `HudKeyLevels` unchanged.
- **`config/game_config.hpp` / `game_config_fields.cpp`**: five `int` graphics fields after `view_mode`; seven `Binding` fields after `bind_weapon_last`; weapon next/prev defaults become `{"", ""}`. `configs/default.graphics.cfg` and `default.input.cfg` gain the keys (values = the defaults; `default_config_files_test` enforces presence and fixed point).
- **`app/config_menu.cpp` `fieldAppliesLive`**: true for every key starting with `fov_` (they are read off `config` each frame like `mouse_dpi`). `config_menu_test.cc` "OtherGraphicsFieldsAreNotLive" excludes `fov_*`; add a test that all five are live.
- **`render/renderer_api.hpp` `FrameScene`**: `double fov_target_deg = 90.0;` and `double fov_transition_ms = 0.0;` (0 so a caller that never sets it — `tools/scene_viewer` — renders the target exactly, deterministic screenshots). `app/frame_scene.hpp` `FrameSceneInput` gets the same two fields with the same defaults and `buildFrameScene` copies them. `Renderer::onMouseWheel` `\brief` gains: "the shell does not call this in first person — the unbound notch steps the FOV there (main.cpp)".
- **`render/view_cameras.cpp`**: the three `update*Camera` functions stop writing `vertical_fov` (projection is the renderer's, placement is theirs; `\detail` says "leaves `vertical_fov` untouched"). Delete `k_chase_vertical_fov` from `view_tuning.hpp` (its only users were these three lines). `view_cameras_test.cc`: add one assertion per function that `vertical_fov` is preserved.
- **`render/renderer3d_impl.cpp`**: member `render::FovTransition m_fov;`. In `drawFrame`, after the camera updates and `integrateFly`: `fov_deg = advanceFovTransition(&m_fov, s.fov_target_deg, s.fov_transition_ms, s.now_ns)`, `vfov = verticalFovRad(fov_deg, double(m_width)/double(m_height))`, assign `vertical_fov = vfov` on `m_chase`, `m_third`, `m_first`, `m_fly`, `m_spawn_preview`. `onMouseWheel` unchanged (still ignores `k_first`; the shell no longer calls it there). The constructor's seeded cameras keep `Camera3D`'s default `vertical_fov` until the first `drawFrame` (one-frame lag, already the documented contract of `aimWorldPosition`).
- **`app/main.cpp`** (minimal orchestration):
  1. `apply_bindings`: `resolveAction` for the seven `bind_fov_*` into their `InputAction` slots.
  2. Shell state next to `look_view_pitch`: `render::FovControlState fov_state{config.fov_deg}`, `int fov_rest_seen = config.fov_deg`, `unbound::ActionLevels prev_levels{}`, `bool wheel_fov_step_in/out` (per frame, reset with `wheel_notches`).
  3. Wheel handler (~1537): replace `if (wheel_bit == 0 || !wheelDirectionBound(...)) renderer->onMouseWheel(...)` by: same condition, then `if (active_view_mode() == ViewMode::k_first && renderer->supportsMouselook()) { wheel_y > 0 ? wheel_fov_step_in = true : wheel_fov_step_out = true; } else { renderer->onMouseWheel(wheel_y, active_view_mode()); }`. `wheel_y == 0` never reaches either (existing `wheel_bit == 0` short-circuit keeps calling `onMouseWheel(0, …)` — keep that as is).
  4. After `levels` is sampled (~1662): `commands = fovCommandsFromLevels(levels, prev_levels); prev_levels = levels; commands.step_in |= wheel_fov_step_in; commands.step_out |= wheel_fov_step_out;` `range = normalizeFovRange(config.fov_min_deg, config.fov_deg, config.fov_max_deg)`; `if (config.fov_deg != fov_rest_seen) { fov_rest_seen = config.fov_deg; fov_state.base_deg = range.rest_deg; }` (a config edit/load of the rest value moves the view; a min/max edit only re-clamps); `fov_target = applyFovCommands(&fov_state, range, config.fov_step_deg, commands)`.
  5. Scene: `scene_input.fov_target_deg = fov_target; scene_input.fov_transition_ms = config.fov_transition_ms;`.
  When `input_live` is false (menu, chat, loadout screen, funnel, countdown) `levels` is all-false, so a hold releases to the base and no edge fires — same rule as every other gameplay key.
- **Docs the orchestrator updates on landing**: `KEYS.md` rebindable rows (seven `bind_fov_*`; weapon next/prev "unbound"), a hard-coded row "Mouse wheel (direction unbound): zoom — 2D pixel zoom / 3D dolly in side+third / FOV step in first person"; STATUS "In-game config menu" live list (+ `fov_*`), a 3D-view bullet; PLAYTEST §below.

### Threads and ownership

Render thread only. The FOV never enters `PlayerInputState`, `WorldState` or the wire. `FovControlState` (base value) lives in the shell; `FovTransition` (current value) lives in the 3D backend; both are plain render-side doubles. No sim invariant is touched.

### Semantics (the contract the tests pin)

- `normalizeFovRange(min, rest, max)`: each clamped to [20, 120]; `lo = min(min, rest, max)`, `hi = max(min, rest, max)`, `rest = rest` (clamped). So `lo ≤ rest ≤ hi` for any input, and three coincident values give a zero-width range.
- `applyFovCommands`: `base` re-clamped to `[lo, hi]` first; then exactly one set (precedence `reset` > `set_min` > `set_max`); then steps (`step_in` subtracts `step_deg`, `step_out` adds; both = net zero), clamped; then the returned target is `lo` if `hold_in && !hold_out`, `hi` if `hold_out && !hold_in`, else `base`. Releasing a hold returns to the stepped base, not to `fov_deg`.
- `advanceFovTransition`: first call ever (`start_ns < 0`) snaps `current = start = target`; a changed `target` restarts from the current value at `now_ns`; `transition_ms ≤ 0` snaps; otherwise `current = start + (target − start)·clamp((now − start_ns)/(transition_ms·1e6), 0, 1)`. Time never advancing (or going backwards) keeps `current` at `start`.

### Public API sketch

```cpp
// src/unbound/render/fov.hpp — pure, dependency-free. Degrees are horizontal FOV at the real aspect.
namespace unbound::render {

/// \brief Hard bounds of every FOV value the game accepts, in horizontal degrees; the config
///   schema's fov_*_deg fields carry the same two numbers (app/fov_input_test.cc pins them equal).
inline constexpr int k_fov_hard_min_deg = 20;
inline constexpr int k_fov_hard_max_deg = 120;

/// \brief An ordered FOV range: `lo_deg <= rest_deg <= hi_deg`, all within the hard bounds.
struct FovRange {
    double lo_deg = 20.0;
    double rest_deg = 90.0;
    double hi_deg = 120.0;
};

/// \brief Orders the three config values (fov_min_deg, fov_deg, fov_max_deg) into a FovRange.
/// \detail Each input is first clamped to [k_fov_hard_min_deg, k_fov_hard_max_deg]; then
///   `lo = min of the three`, `hi = max of the three`, `rest = rest_deg`. A reversed pair
///   (min > max) or coincident values therefore never produce an inverted or invalid range.
///   Pure.
[[nodiscard]] FovRange normalizeFovRange(int min_deg, int rest_deg, int max_deg);

/// \brief This frame's FOV key commands: `hold_*` are levels (held right now), the rest are
///   rising edges (one true per key press / wheel notch).
struct FovCommands {
    bool hold_in = false;
    bool hold_out = false;
    bool step_in = false;
    bool step_out = false;
    bool set_min = false;
    bool set_max = false;
    bool reset = false;
};

/// \brief The stepped FOV the player has dialled in, in horizontal degrees; survives across
///   frames, holds and view switches. The shell seeds it with fov_deg.
struct FovControlState {
    double base_deg = 90.0;
};

/// \brief Applies one frame's commands to `state` and returns the FOV target for this frame.
/// \detail Order: (1) `state->base_deg` is clamped into `[range.lo_deg, range.hi_deg]`; (2) at
///   most one set applies, precedence `reset` (-> rest) over `set_min` (-> lo) over `set_max`
///   (-> hi); (3) `step_in` subtracts `step_deg`, `step_out` adds it (both together cancel),
///   clamped to the range; the result is stored back in `state`. The RETURN value is `lo_deg`
///   while `hold_in && !hold_out`, `hi_deg` while `hold_out && !hold_in`, and `base_deg`
///   otherwise -- a hold never modifies `state`, so releasing it returns to the stepped base.
///   `step_deg <= 0` makes both steps no-ops. Pure apart from `state`.
/// \pre `range` is ordered (as normalizeFovRange returns it). An unordered range is a caller bug:
///   the clamp then yields whatever std::clamp gives for lo > hi (undefined by the standard).
[[nodiscard]] double applyFovCommands(FovControlState* state, FovRange const& range,
                                      double step_deg, FovCommands const& commands);

/// \brief The renderer-side glide from the last target to the current one.
struct FovTransition {
    double current_deg = 90.0;
    double start_deg = 90.0;
    double target_deg = 90.0;
    std::int64_t start_ns = -1;  ///< -1 until the first advance
};

/// \brief Advances `state` toward `target_deg` and returns the FOV to render this frame.
/// \detail The first call ever (`state->start_ns < 0`) snaps `current`, `start` and `target`
///   to `target_deg` and returns it -- no glide from the struct's placeholder. When
///   `target_deg != state->target_deg` the glide restarts: `start_deg = current_deg`,
///   `start_ns = now_ns`. Then, with `t = (now_ns - start_ns) / (transition_ms * 1e6)` clamped
///   to [0, 1] (`transition_ms <= 0` means `t = 1`), `current = start + (target - start) * t`.
///   Linear in degrees. A `now_ns` before `start_ns` gives `t = 0`. Pure apart from `state`.
[[nodiscard]] double advanceFovTransition(FovTransition* state, double target_deg,
                                          double transition_ms, std::int64_t now_ns);

/// \brief Vertical FOV in radians for a horizontal FOV of `horizontal_deg` on a viewport of
///   `aspect` = width / height: `2 * atan(tan(h / 2) / aspect)`.
/// \pre `0 < horizontal_deg < 180` and `aspect > 0` (the callers pass config-bounded degrees and
///   a window that is at least 320 x 240); violated -> asserted in debug builds, meaningless
///   value in release.
/// \detail `aspect == 1` returns exactly the horizontal angle in radians; a wider viewport
///   returns a smaller vertical angle (the horizontal span is what the number fixes).
[[nodiscard]] double verticalFovRad(double horizontal_deg, double aspect);

}  // namespace unbound::render
```

```cpp
// src/unbound/app/fov_input.hpp — header-only; deps input:keymap, render:fov.
namespace unbound::app {

/// \brief Turns this frame's and last frame's action levels into FOV commands: `hold_in` /
///   `hold_out` are the current levels of `k_fov_hold_in` / `k_fov_hold_out`; `step_in`,
///   `step_out`, `set_min`, `set_max`, `reset` are true exactly when the matching action is true
///   in `levels` and false in `prev_levels` (rising edge).
/// \detail Pure. A level that stays true across frames (a key held, or a wheel-bound action
///   notched on consecutive frames) fires once -- the same edge rule KeyMapper applies to weapon
///   selection. The caller ORs the unbound-wheel first-person steps in afterwards (main.cpp).
[[nodiscard]] inline render::FovCommands fovCommandsFromLevels(ActionLevels const& levels,
                                                               ActionLevels const& prev_levels);

}  // namespace unbound::app
```

```cpp
// src/unbound/input/keymap.hpp — additions to InputAction (before k_count), with this note on the enum:
/// \detail The `k_fov_*` actions are VIEW commands: bindable and sampled like every other action,
///   but KeyMapper::map never reads them and they never reach PlayerInputState (app/fov_input.hpp
///   consumes them).
    k_fov_hold_in,
    k_fov_hold_out,
    k_fov_step_in,
    k_fov_step_out,
    k_fov_set_min,
    k_fov_set_max,
    k_fov_reset,
```

```cpp
// src/unbound/config/game_config.hpp — additions (comments in the existing house style)
    // -- Field of view (3D view only; horizontal degrees at the window's real aspect) --
    // fov_deg is the rest value; hold-zoom keys pull the view to fov_min_deg / fov_max_deg,
    // step keys and the first-person mouse wheel move it by fov_step_deg, and every change
    // glides over fov_transition_ms (0 = instant). Read off `config` each frame: all five
    // apply live. Ordering is enforced where they are read (render/fov.hpp normalizeFovRange):
    // the smallest of the three is the zoomed-in end, the largest the wide end.
    int fov_min_deg = 45;
    int fov_deg = 90;
    int fov_max_deg = 110;
    int fov_step_deg = 5;
    int fov_transition_ms = 100;
    ...
    Binding bind_weapon_next{"", ""};
    Binding bind_weapon_prev{"", ""};
    ...
    // FOV keys (app/fov_input.hpp): hold_in/out are levels (release returns to the stepped
    // value); step/min/max/reset are presses. The unbound mouse wheel steps the FOV in first
    // person without any binding.
    Binding bind_fov_hold_in{"Mouse Middle", ""};
    Binding bind_fov_hold_out{"Left Alt", ""};
    Binding bind_fov_step_in{"", ""};
    Binding bind_fov_step_out{"", ""};
    Binding bind_fov_min{"", ""};
    Binding bind_fov_max{"", ""};
    Binding bind_fov_reset{"", ""};
```

```cpp
// src/unbound/config/game_config_fields.cpp — descriptor rows (graphics, after view_mode; input, after bind_weapon_last)
        {"fov_min_deg", ConfigSection::k_graphics, IntField{&GameConfig::fov_min_deg, 20, 120}},
        {"fov_deg", ConfigSection::k_graphics, IntField{&GameConfig::fov_deg, 20, 120}},
        {"fov_max_deg", ConfigSection::k_graphics, IntField{&GameConfig::fov_max_deg, 20, 120}},
        {"fov_step_deg", ConfigSection::k_graphics, IntField{&GameConfig::fov_step_deg, 1, 100}},
        {"fov_transition_ms", ConfigSection::k_graphics,
         IntField{&GameConfig::fov_transition_ms, 0, 5000}},
        {"bind_fov_hold_in", ConfigSection::k_input, BindingField{&GameConfig::bind_fov_hold_in}},
        ... (one row per bind_fov_* in the order declared)
```

```cpp
// src/unbound/render/renderer_api.hpp — FrameScene additions
    /// \brief Horizontal FOV target in degrees (render/fov.hpp) for every perspective camera this
    ///   frame; the 3D backend glides its current FOV toward it, the 2D backend ignores it.
    double fov_target_deg = 90.0;
    /// \brief Glide time to reach `fov_target_deg` in milliseconds; 0 (the default, what
    ///   tools/scene_viewer relies on) snaps.
    double fov_transition_ms = 0.0;
```

`app/frame_scene.hpp` `FrameSceneInput` gets the identical two members and `buildFrameScene` copies them verbatim. `app/config_menu.hpp` `fieldAppliesLive` doc: add "`fov_*` (read each frame at the view site)" to the graphics exceptions.

## Acceptance criteria

- `bazel test //...` green; `scripts/dependency-graph.sh --check` passes with the one new rule `render:backend_3d -> render:fov`.
- `render/fov.hpp` + `fov.cpp` exist as `//src/unbound/render:fov` with no deps and the API above; `app/fov_input.hpp` as `//src/unbound/app:fov_input`.
- `GameConfig` has the five `fov_*` ints and seven `bind_fov_*` bindings with the defaults above; `bind_weapon_next`/`bind_weapon_prev` default to empty; the descriptor table has one row per new field with the ranges above; `configs/default.graphics.cfg` and `default.input.cfg` list every new key once with the default value; `default_config_files_test` passes unchanged.
- `fieldAppliesLive` is true for all five `fov_*` keys and unchanged for every other key; the in-game menu shows "(live)" next to them.
- `InputAction` has the seven `k_fov_*` enumerators; `KeyMapper::map` output is identical for any combination of their levels.
- `FrameScene` and `FrameSceneInput` carry `fov_target_deg` (default 90) and `fov_transition_ms` (default 0); `buildFrameScene` copies both.
- `updateChaseCamera`, `updateThirdPersonCamera`, `updateFirstPersonCamera` leave `vertical_fov` untouched; `k_chase_vertical_fov` no longer exists.
- The 3D backend's `drawFrame` sets `vertical_fov` of chase, third, first, fly and spawn-preview cameras to `verticalFovRad(advanceFovTransition(...), width/height)` every frame; the map-select camera stays orthographic.
- `main.cpp`: the seven bindings resolve in `apply_bindings`; the per-frame target follows the semantics section (edges from `prev_levels`, holds from levels, wheel steps ORed in, base reseeded when `config.fov_deg` changes); an unbound wheel notch in first person on the 3D backend steps the FOV and does not reach `onMouseWheel`; in every other view it reaches `onMouseWheel` exactly as before.
- No sim, net, or map-format file changes; `PlayerInputState` untouched.
- `docs/KEYS.md`, STATUS and PLAYTEST updates handed to the orchestrator (listed under Design).

## Test contract

Do not test: the default numbers (45/90/110/5/100) beyond "the config defaults equal the header defaults", the linearity curve's intermediate values other than the ones listed, ImGui/GPU output, `main.cpp` wiring (playtest), `k_map_cam_vertical_fov`.

- `render/fov_test.cc` (`//src/unbound/render:fov_test`, deps `:fov`, gtest):
  - `normalizeFovRange`: ordered input (45, 90, 110) → lo 45 / rest 90 / hi 110; reversed (110, 90, 45) → same; rest outside (90, 30, 60) → lo 30, rest 30, hi 90; all equal (90, 90, 90) → zero-width; below/above hard bounds (5, 90, 500) → 20 / 90 / 120; rest below hard min (30, 5, 40) → lo 20, rest 20, hi 40.
  - `applyFovCommands` with range 45/90/110, step 5, base 90: no commands → 90, state unchanged; `step_in` → 85; `step_out` from 85 → 90; `step_in` + `step_out` → unchanged; ten `step_in` from 50 → clamps at 45; `set_min` → 45; `set_max` → 110; `reset` from 60 → 90; `reset` + `set_min` + `set_max` same frame → 90; `set_min` + `set_max` → 45; set then step in the same frame (`set_max` + `step_in`) → 105; `hold_in` → returns 45, state stays 90; `hold_out` → 110, state stays; both holds → 90; `hold_in` + `step_in` → returns 45 and state becomes 85; base outside the range (state 30, range 45–110, no commands) → 45 and state 45; `step_deg` 0 → steps are no-ops; `step_deg` negative → no-ops.
  - `advanceFovTransition`: fresh state, target 60, 100 ms, now 5 s → returns 60, state current/start/target 60, start_ns 5e9; same target later → still 60; new target 90 at now 6e9 → returns 60 (t = 0); at 6e9 + 50e6 → 75; at 6e9 + 100e6 → 90; at 6e9 + 1e9 → 90 (clamped); `transition_ms` 0 → snaps to the new target at once; retarget mid-glide (from 60 toward 90, at 50 % switch to 30) → the new glide starts from 75 and ends at 30 after 100 ms; `now_ns` earlier than `start_ns` → stays at `start_deg`; negative `transition_ms` behaves as 0.
  - `verticalFovRad`: (90, 1) → π/2 within 1e-12; (90, 16/9) → 1.0246 ± 1e-3 (58.7°); (60, 4/3) → 2·atan(tan(30°)·0.75); monotonic in `horizontal_deg` at fixed aspect; strictly decreasing in `aspect` at fixed degrees; (20, 2.0) and (120, 0.5) finite and in (0, π). Preconditions (`aspect ≤ 0`, degrees ∉ (0, 180)) are asserted, not tested.
- `app/fov_input_test.cc` (`//src/unbound/app:fov_input_test`, deps `:fov_input`, `//src/unbound/render:fov`, `//src/unbound/render:camera3d`, `//src/unbound/config` (exports `fieldDescriptors`), gtest; `cc_test` targets are outside the dependency check's query, so the test's `camera3d` edge needs no rule line):
  - `fovCommandsFromLevels`: all false → all false; `k_fov_hold_in` true both frames → `hold_in` true (level, not edge); `k_fov_step_in` true now, false before → `step_in`; true both frames → false; false now, true before → false; each of the five edge actions independently maps to its own flag and nothing else; every non-FOV action set true → all flags false.
  - Schema pin: the descriptors `fov_min_deg`, `fov_deg`, `fov_max_deg` are `IntField`s with `min == render::k_fov_hard_min_deg` and `max == render::k_fov_hard_max_deg`; `fov_step_deg` is [1, 100]; `fov_transition_ms` is [0, 5000]; all five are `ConfigSection::k_graphics`; the seven `bind_fov_*` are `BindingField`s in `k_input`.
  - **Smoke** (the feature end to end through pure entry points): levels with `k_fov_hold_in` held → `fovCommandsFromLevels` → `applyFovCommands` with `normalizeFovRange(45, 90, 110)` → target 45 → `advanceFovTransition` with 0 ms → 45 → `verticalFovRad(45, 16/9)` → a `Camera3D` at the origin, yaw 0, pitch 0 with that `vertical_fov` → `projectionMatrix(camera, 16/9) * viewMatrix(camera)` maps the world point at distance 10 000 mm along forward rotated by +22.5° toward the camera's right to NDC x = +1 (± 1e-9) and the mirrored point to −1: the number is the horizontal span. Then release (levels false) → target 90 → after 100 ms of glide the value is 90; at 50 ms it is 67.5.
- `config/game_config_test.cc`: defaults of the five ints and seven bindings equal the header; `parseGameConfig("fov_deg = 20")` → 20, `"fov_deg = 120"` → 120, `"fov_deg = 19"` and `"fov_deg = 121"` → warning + default 90; `"fov_transition_ms = 0"` → 0; `"fov_step_deg = 0"` → warning + 5; `bind_weapon_next`/`prev` default empty (replace the wheel pins at ~229–256, keep the "parse from file" case that binds them to the wheel to show the names still resolve); round-trip through `serializeGameConfig` preserves all twelve.
- `app/config_menu_test.cc`: the five `fov_*` fields are live; `OtherGraphicsFieldsAreNotLive` skips `master_volume_percent` and `fov_*` and still fails for any other graphics key.
- `input/keymap_test.cc`: `KeyMapper::map` with all `k_fov_*` levels true equals the output with them false, for a grounded ego with a body (one case).
- `app/binding_resolve_test.cc`: `resolveAction({"Mouse Middle", "Left Alt"})` yields `mouse_mask == SDL_BUTTON_MMASK` and `keys[1] == SDL_SCANCODE_LALT` (the two shipped defaults resolve).
- `app/frame_scene_test.cc`: `FrameSceneInput{fov_target_deg = 45, fov_transition_ms = 250}` → the built scene carries both; defaults are 90 / 0.
- `render/view_cameras_test.cc`: for each of the three update functions, a camera with `vertical_fov = 0.123` keeps 0.123 after the call.
- `config/default_config_files_test` needs no edit; it must pass with the new keys in both default files.

## Playtest steps

Setup: `render_mode = 3d`, `view_mode = first`, 1920×1080 window, a fresh `configs/default.*.cfg` (or a personal file without `bind_weapon_next`/`prev` and without any `fov_*` keys, so the defaults apply). Local play, spawn on rolling_hills.

- **F1. Default view unchanged.** At rest the first-person view looks as before this plan (90° horizontal at 16:9 ≈ the old 88°). Wrong: a visibly narrower or fisheye view at rest. Over-corrected: nameplates or the attach indicator drift off bodies (the projection and the overlays disagree).
- **F2. Hold zoom.** Hold Mouse Middle: the view narrows to 45° in about 0.1 s and stays; release: back in about 0.1 s to where it was. Hold Left Alt: widens to 110°. Holding both: rest. Wrong: a snap instead of a glide (transition ignored), or release landing on 90 after F3 stepped the base elsewhere.
- **F3. Wheel = FOV step in first person only.** Wheel up 3 notches: 90 → 75 in three visible steps of 5°; wheel down 3: back to 90; nine notches up stop at 45. Press Z (third person): the wheel dollies again and the FOV stays where F3 left it; X (side view, 3D): wheel dollies the chase camera; X again (2D backend, both-backend build): the wheel zooms the slice view again. Wrong: the wheel changes weapons anywhere (a personal cfg still binds it — expected, not a bug), or the wheel does nothing in first person.
- **F4. Live config.** Escape → graphics: `fov_deg`, `fov_min_deg`, `fov_max_deg`, `fov_step_deg`, `fov_transition_ms` are marked "(live)". Drag `fov_deg` to 60 and close the menu: the view is at 60 (a rest edit moves the view). Set `fov_transition_ms` to 1000: a Mouse Middle hold now takes a full second each way; 0: instant. Set `fov_min_deg` to 100 with `fov_deg` 60: Mouse Middle now zooms to 60 (the smallest of the three is the zoomed end), Left Alt to 110.
- **F5. Set/reset keys.** Bind `bind_fov_min` = V, `bind_fov_max` = B, `bind_fov_reset` = G in the menu (input domain applies live): V → 45, B → 110, G → `fov_deg`; each glides.
- **F6. Spectate + follow.** Die, F8, F7 onto a bot, Z into first-person follow: the wheel steps the FOV, Mouse Middle zooms; Z back to third-person follow: the wheel dollies.
- **F7. Fly camera.** F5 in play: the fly camera shows the same FOV as the gameplay cameras; Mouse Middle still zooms it (Left Shift is fly boost and also keeps working).
- **F8. scene_viewer.** `bazel run //tools/scene_viewer -- --out $TMPDIR/fov.png --camera front` (flags per `tools/scene_viewer/scene_script.hpp`): the screenshot is framed at 90° horizontal (wider than the old 57°-vertical framing); no glide artefact on the first frame (the transition snaps on its first advance).

## Sequencing

1. `render/fov.hpp` + `fov.cpp` + `fov_test.cc`, BUILD target `:fov`, rule line `render:backend_3d -> render:fov`. Builds and tests on its own.
2. `input/keymap.hpp`: seven enumerators + enum Doxygen; `keymap_test.cc` case. (`InputBindings` sizes itself from `k_count`; nothing else changes.)
3. `config`: `GameConfig` fields + bindings + weapon defaults; descriptor rows; both default cfg files; `game_config_test.cc` updates. `app/config_menu.cpp` `fieldAppliesLive` + `config_menu_test.cc`. Tree green after this step (`default_config_files_test` passes only once both cfg files carry the keys — do them in the same commit).
4. `app/fov_input.hpp` + `fov_input_test.cc` (incl. schema pin and smoke), BUILD target `:fov_input` (deps `//src/unbound/input:keymap`, `//src/unbound/render:fov`); `binding_resolve_test.cc` case.
5. `render/renderer_api.hpp` `FrameScene` fields; `app/frame_scene.hpp/.cpp` input fields + copy; `frame_scene_test.cc`.
6. `render/view_cameras.cpp` stop writing `vertical_fov`; delete `k_chase_vertical_fov`; `view_cameras_test.cc` assertions; `renderer3d_impl.cpp` `m_fov` + per-frame application; `onMouseWheel` Doxygen in `renderer_api.hpp`. (`tools/scene_viewer` compiles unchanged: it never sets the new fields.)
7. `app/main.cpp`: bindings, shell state, wheel routing, per-frame target, scene fields. `app/BUILD.bazel` `main` deps `+ :fov_input`, `//src/unbound/render:fov`.
8. Hand-over notes for the orchestrator: KEYS.md rows, STATUS bullets, PLAYTEST §F, the ISSUES follow-ups (fov-scaled sensitivity; three-handle slider widget).

Steps 1–4 touch no file PLAN-classic-maps touches and can run in parallel with it; steps 5–7 touch `renderer_api.hpp`, `renderer3d_impl.cpp`, `main.cpp`, which that plan also edits (skybox renderer, frame fields) — rebase onto its merge or merge after it, never side by side.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`render:fov` has no deps; `app:fov_input` depends downward on `input:keymap` and `render:fov`; the rule file gains one line).
- [x] Simulation invariants in GUIDELINES.md hold (nothing enters `stepWorld`, `PlayerInputState` or the wire; render code stays untyped doubles).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Verified 2026-09-04: `scripts/depgraph.py` queries `cc_library|cc_binary` only, so `fov_input_test`'s `camera3d` dep needs no rule; SDL3's scancode table spells the default `"Left Alt"` (same table as the existing `"Left Ctrl"`).
- Not checked by me: nothing was built or run; the tree state is main `d10c258` as read.
