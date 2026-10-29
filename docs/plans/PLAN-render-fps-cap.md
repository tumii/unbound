# PLAN-render-fps-cap: a vsync switch and a live frame cap up to 360 fps

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "max-fps setting is a dummy, not setting anything, max should be 360 not 240"
Concept sources: none in guidance/ (engineering); docs/GUIDELINES.md "Architecture" (Windows is the test platform with the highest user count). Decided with the developer: a new graphics key `vsync` (default on); off picks MAILBOX where the driver has it, else IMMEDIATE; `max_render_fps` 30..360 limits in both cases and applies live.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`max_render_fps` looked like a dummy in the playtest, for three reasons. The 3D swapchain is always VSYNC, so no cap above the monitor's refresh rate can take effect. The cap is read once at startup, so a menu edit does nothing until a relaunch. And the frame wait is `std::this_thread::sleep_for`, which overshoots badly on Windows' default timer. After this plan the player chooses vsync on or off. The cap (now up to 360) applies at once, in both backends, with a precise wait.

## Scope

- In:
  - Graphics key `vsync` (bool, default true), live.
  - `max_render_fps` range 30..360 (was 30..240), live.
  - 3D: present mode from `render::presentModeFor(vsync, mailbox_supported, immediate_supported)`, applied through `SDL_SetGPUSwapchainParameters` at startup, on change and after a backend swap.
  - 2D: `SDL_SetRenderVSync` from the same key.
  - Frame pacing: the wait per frame from `shell::frameWaitNs(max_render_fps, elapsed_ns)`, slept with `SDL_DelayPrecise`, recomputed every frame from `config`.
- Out (non-goals and follow-ups):
  - Changing the shipped default cap (`configs/default.graphics.cfg` keeps `max_render_fps = 100`; the code default stays 240).
  - A "match refresh rate" auto mode, adaptive sync, or frame-time smoothing.
  - The HUD fps colouring (`render/hud.cpp`, `hud_state.max_fps`): unchanged; it keeps reading the cap.
  - The ImGui SDLGPU3 `init_info.PresentMode` (it only matters for secondary ImGui viewports, which the game does not use): unchanged.
  - Session and sim thread pacing: unchanged (100 Hz sim, independent of render).

## Current state

- `src/unbound/config/game_config.hpp:30` `double max_render_fps = 240.0;`; `config/game_config_fields.cpp:334` `DoubleField{&GameConfig::max_render_fps, 30.0, 240.0}`, section `k_graphics`; `configs/default.graphics.cfg` `max_render_fps = 100` (the personal sets in `configs/` have their own lines).
- `src/unbound/app/config_menu.hpp` `fieldAppliesLive` (~line 38): graphics live keys are window_mode, suit_model, body_motion, death_debris, glow_percent, self_view; the Doxygen says "window size, render backend and max_render_fps need a relaunch". The implementation is in `config_menu.cpp` (look for the graphics list).
- `src/unbound/app/main.cpp:471` `std::chrono::duration<double> const min_frame_duration{1.0 / config.max_render_fps};` once; frame end (~line 1971): `if (frame_elapsed < min_frame_duration) std::this_thread::sleep_for(min_frame_duration - frame_elapsed);`. Backend hot swap at the frame top (~line 1120, `shell.cameras.pending_backend_swap`, `make_renderer(want_3d)`), before `beginFrame`.
- `src/unbound/render/gpu_context.cpp:29` `SDL_SetGPUSwapchainParameters(m_device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC);` in the constructor; `GpuContext` (`gpu_context.hpp`) is owned by `Renderer3d` (`renderer3d_impl.cpp` ~line 250, `m_gpu.emplace(window)`).
- `src/unbound/render/renderer2d_impl.cpp:55` `SDL_CreateRenderer(window, nullptr)`; no vsync call (SDL default: off).
- `src/unbound/render/renderer_api.hpp` `class Renderer` (pure virtual interface, ~line 561): `beginFrame`, `drawFrame`, ...; implemented by `Renderer2d` and `Renderer3d`; the scene viewer and the offscreen renderer have their own paths (check `rg 'public Renderer\b|: Renderer'` for every implementer).
- SDL 3.4.14 (STATUS "Build"): `SDL_WindowSupportsGPUPresentMode`, `SDL_SetRenderVSync`, `SDL_DelayPrecise` are available.
- STATUS "Menus" lists the live keys; the orchestrator updates it on landing.

## Design

- New leaf header `src/unbound/render/present_mode.hpp` (target `//src/unbound/render:present_mode`, header-only, no SDL include): `enum class PresentMode : std::uint8_t { k_vsync, k_mailbox, k_immediate };` and `presentModeFor`. `gpu_context.cpp` maps it to `SDL_GPUPresentMode` and asks SDL for support. The data/algorithm split keeps the choice testable without a GPU.
- `GpuContext::setVsync(bool vsync)`: `presentModeFor(vsync, SDL_WindowSupportsGPUPresentMode(device, window, MAILBOX), ...(IMMEDIATE))`, then `SDL_SetGPUSwapchainParameters` with SDR composition; on failure print `[render] present mode change failed: <SDL error>` and keep the previous mode. The constructor keeps starting in VSYNC (always supported); main applies the configured value right after creation.
- `Renderer::setVsync(bool vsync)` (new pure virtual): `Renderer3d` forwards to `GpuContext::setVsync`; `Renderer2d` calls `SDL_SetRenderVSync(m_renderer, vsync ? 1 : SDL_RENDERER_VSYNC_DISABLED)` (failure: print `[render] vsync change failed: <SDL error>`). Every other implementer of `Renderer` gets a no-op.
- `main.cpp`: `std::optional<bool> applied_vsync;` reset to empty whenever the renderer is (re)created (startup, hot swap, the revert path). At the frame top, after the backend swap block and before `beginFrame`: `if (applied_vsync != config.vsync) { renderer->setVsync(config.vsync); applied_vsync = config.vsync; }`. Swapchain parameters must not change between acquire and submit, so this placement is required. Frame end: `std::int64_t const wait = unbound::shell::frameWaitNs(config.max_render_fps, elapsed_ns); if (wait > 0) SDL_DelayPrecise(static_cast<Uint64>(wait));`. Delete `min_frame_duration` and the `sleep_for`, and `<thread>` if it becomes unused.
- New header `src/unbound/shell/frame_pacing.hpp` (target `//src/unbound/shell:frame_pacing`, header-only, constexpr, SDL-free, deps `//src/unbound/config`): `frameWaitNs`. `app:main` depends on it. Edges app -> shell, shell -> config and render-internal only: all allowed by `scripts/dependency_rules.txt`.
- Config: `GameConfig::vsync = true` (Video group, beside `max_render_fps`); descriptor `{"vsync", ConfigSection::k_graphics, BoolField{&GameConfig::vsync}}` placed after `max_render_fps`; `max_render_fps` range 30.0..360.0 (developer). `configs/default.graphics.cfg`: add `vsync = true` after `max_render_fps`. `fieldAppliesLive` adds `vsync` and `max_render_fps` to the graphics live set; its Doxygen sentence becomes "(window size and render backend need a relaunch)".
- Numbers: 360 = developer; 30 = existing lower bound; default `vsync = true` = developer (unchanged look for everyone who does not touch it, except that the 2D backend now also syncs).

### Public API sketch

```cpp
// src/unbound/render/present_mode.hpp
namespace unbound::render {
/// \brief How the swapchain presents frames: kept free of SDL so the choice is testable.
enum class PresentMode : std::uint8_t {
    k_vsync,     ///< waits for the display's vertical blank; always available
    k_mailbox,   ///< newest frame replaces the queued one at vertical blank: no tearing, no wait
    k_immediate  ///< presents at once: may tear, no wait
};

/// \brief The present mode for the player's `vsync` choice and what the driver supports.
/// \detail `vsync` true -> k_vsync whatever is supported. `vsync` false -> k_mailbox when
///   `mailbox_supported`, else k_immediate when `immediate_supported`, else k_vsync (the
///   always-available fallback). Pure, constexpr.
[[nodiscard]] constexpr PresentMode presentModeFor(bool vsync, bool mailbox_supported,
                                                   bool immediate_supported);
}  // namespace unbound::render

// src/unbound/shell/frame_pacing.hpp
namespace unbound::shell {
/// \brief How long to wait, ns, after a frame that took `elapsed_ns` so frames start no more
///   often than `max_render_fps` per second.
/// \detail Target frame time = llround(1e9 / max_render_fps) ns; returns target - elapsed_ns
///   when positive, else 0 (a slow frame never waits). `max_render_fps` outside 30..360 is
///   clamped into it first (the config parser already clamps; this keeps a hand-built config
///   safe). Pure, constexpr.
/// \pre elapsed_ns >= 0.
[[nodiscard]] constexpr std::int64_t frameWaitNs(double max_render_fps, std::int64_t elapsed_ns);

}  // namespace unbound::shell

// src/unbound/config/game_config.hpp (beside GameConfig::max_render_fps)
/// \brief The frame cap's bounds: the `max_render_fps` descriptor's range and frameWaitNs's
///   clamp.
inline constexpr double k_min_render_fps = 30.0;
inline constexpr double k_max_render_fps = 360.0;

// src/unbound/render/renderer_api.hpp (class Renderer)
/// \brief Switches vertical sync for this backend's presentation: 3D picks
///   render::presentModeFor(vsync, mailbox supported, immediate supported) for its swapchain; 2D
///   sets its SDL_Renderer's vsync (1 or disabled). A failure prints one line and keeps the
///   previous mode.
/// \pre Called outside a frame (before beginFrame or after drawFrame returned).
virtual void setVsync(bool vsync) = 0;

// src/unbound/render/gpu_context.hpp
/// \brief Sets the swapchain's present mode for `vsync` (see Renderer::setVsync); SDR
///   composition.
/// \pre No swapchain texture acquired and not yet submitted.
void setVsync(bool vsync);
```

The bounds live in `config/game_config.hpp` because `scripts/dependency_rules.txt` allows `shell -> config` (line ~452) and not the reverse. `game_config_fields.cpp` uses them for the descriptor range; `//src/unbound/shell:frame_pacing` depends on `//src/unbound/config` and clamps with them.

## Acceptance criteria

- `presentModeFor` returns the documented mode for all eight input combinations.
- `frameWaitNs` returns target - elapsed for elapsed below the target, 0 at and above it, for caps 30, 100, 360 and for a cap outside the range per its contract.
- In the 3D backend with `vsync = false` and `max_render_fps = 360` on a 60/144 Hz display whose driver offers MAILBOX or IMMEDIATE, the F3 Timing fps reaches above the refresh rate, up to about 360 (as far as the frame cost allows); with `vsync = true` it stays at or below the refresh rate.
- Editing `max_render_fps` or `vsync` in the in-game config menu changes the frame rate within one second, no relaunch; the menu shows both as live.
- The 2D backend follows the same two keys; a hot swap 2D <-> 3D keeps the configured vsync.
- `max_render_fps = 360` in a cfg file loads as 360; `max_render_fps = 500` goes through the existing `DoubleField` out-of-range rule (STATUS "Config": bad values warn-and-default) and is never used as 500.
- `configs/default.graphics.cfg` lists `vsync`; `config/default_config_files_test` green.
- Windows (clang-cl build): with `max_render_fps = 100`, `vsync = false`, the fps reads about 100, not 64 or lower (precise wait).
- `tools/run_tests.sh` and the four merge gates green.

## Test contract

- `presentModeFor` (`render/present_mode_test.cc`, new): the full 2 x 2 x 2 table; it is constexpr, so `static_assert`s are fine too.
- `frameWaitNs` (`shell/frame_pacing_test.cc`, new): classes: elapsed 0 (wait = the target), elapsed just below the target (positive, small), elapsed equal to the target (0), elapsed above (0); caps at both bounds and in between; a cap below 30 and above 360 behaves as the bound (if the clamp variant is taken). Assert relations (wait + elapsed == target; a higher cap gives a shorter target), not literal ns, except where the contract fixes it (target = llround(1e9 / cap)).
- Config (`config/game_config_test.cc`): `vsync` parses `true`/`false` and round-trips; `max_render_fps` accepts 360 and treats 500 like every other out-of-range `DoubleField` (mirror an existing range test).
- `fieldAppliesLive` (`app/config_menu_test.cc` if it exists, else where `fieldAppliesLive` is tested): true for `vsync` and `max_render_fps`, still false for `window_width`.
- Not unit tested: SDL calls, `GpuContext::setVsync`, `Renderer::setVsync`, the main loop wiring. The playtest covers them.
- Do not test: the default values 240/100, frame timing on the test machine.
- Smoke: `//:smoke` stays green (the headless smoke never creates a renderer).

## Playtest steps

- P-PERF: Linux, `./play` local on `testbed`, 1280x720 window, F3 Timing. Menu: `vsync` on, `max_render_fps` 360 -> fps at the monitor's refresh rate. `vsync` off -> fps rises above refresh (towards 360 if the machine can); no relaunch. `max_render_fps` 60 -> fps about 60 within a second. Wrong: the fps does not move until relaunch.
- P-PERF: same on Windows (the clang-cl build): repeat; additionally `vsync` off with cap 100 gives about 100 fps, steady (not jumping between 64 and 100).
- P-PERF: in the tutorial's 2D section (2D backend) toggle `vsync` and the cap: fps follows; switch to 3D (the tutorial's view key): the setting holds.
- Over-corrected: tearing with `vsync` on, or visible stutter at a cap below the refresh rate that was not there before.

## Sequencing

1. `render/present_mode.hpp` + test, `shell/frame_pacing.hpp` + test, BUILD targets (builds alone, nothing uses them yet).
2. Config: `GameConfig::vsync`, descriptor, `max_render_fps` range, default graphics file, `fieldAppliesLive` + tests (builds alone).
3. `Renderer::setVsync` in the interface and every implementer, `GpuContext::setVsync` (builds alone; nobody calls it yet).
4. `main.cpp`: apply vsync at the frame top, `frameWaitNs` + `SDL_DelayPrecise` at the frame end, drop `min_frame_duration` (builds alone).

Shares `config/game_config*.{hpp,cpp}` with PLAN-playtest-ui-quick and PLAN-boom-blaster-range-damage (different fields); otherwise disjoint.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
