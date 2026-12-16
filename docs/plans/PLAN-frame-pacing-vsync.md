# PLAN-frame-pacing-vsync: vsync paces alone, the cap holds its rate exactly

Status: ready
Pair: normal (nine files over three modules)
Backlog source: docs/backlog/playtest-findings-12-16.md ("double check vsync vs max fps setting => user with 360Hz monitor had 100 fps cap if he did not unlock it manually. (On a side note, he had roughly 340 unlocked but the F3 screen told us the graphics card is sleeping for most of the time => is this an imprecise sleep that does not take the target wakeup time but an estimate duration instead? Feels strange to not get the max fps if the pc is capable)")
Concept sources: none (engineering).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A fast monitor runs at its refresh rate out of the box, and an explicit frame cap is met, not undershot. Decided with the developer: with vsync on the display paces the frames and `max_render_fps` does nothing; with vsync off the cap applies, and its sleep aims at an absolute deadline so sleep overshoot no longer accumulates.

## Scope

- In: `frameRateCap` takes `vsync`; deadline pacing (`FramePacer`) replaces `frameWaitNs`; the cap's ceiling 360 -> 1000; `configs/default.graphics.cfg` `max_render_fps` 100 -> 240; the HUD fps colour compares against the display refresh while vsync is on; the config menu greys out `max_render_fps` while vsync is on.
- Out: adaptive sync, a `display` token for the cap, frame-time smoothing, the browser config page (it edits text; the field's comment carries the rule).

## Current state

- `configs/default.graphics.cfg`: `max_render_fps = 100`, `vsync = true`. `GameConfig::max_render_fps = 240.0`, `vsync = true` (`config/game_config.hpp`); `k_min_render_fps = 30.0`, `k_max_render_fps = 360.0` (same file), the descriptor's range (`config/game_config_fields.cpp`).
- `app/main.cpp` frame end (about line 2445): `frameWaitNs(frameRateCap(config.max_render_fps, window_shows_nothing), now - frame_start)`, then `SDL_DelayPrecise(wait)`. The wait is a duration from this frame's own start, so every sleep overshoot and the time between the computation and the next `frame_start` add to the period: frames come slower than the cap. The cap applies whatever `vsync` says.
- `shell/frame_pacing.hpp`: `frameWaitNs(cap, elapsed)` (target = round(1e9/cap), clamped cap, NaN -> max) and `frameRateCap(max, window_shows_nothing)`.
- Present: `render/present_mode.hpp` `presentModeFor(vsync, ...)`: vsync -> `k_vsync` (FIFO); off -> mailbox, immediate, else FIFO. `render/gpu_context.cpp` acquires with `SDL_WaitAndAcquireGPUSwapchainTexture`, which blocks under FIFO, so vsync alone paces the loop.
- HUD: `shell/frame_assembly.cpp` `hud.max_fps = config.max_render_fps`; `render/hud.cpp` `drawFpsElement` colours the readout against it (amber below 95 %, red below 50 %, white when `max_fps <= 0`).
- Config menu: `app/config_menu.cpp` `drawFieldRow` draws `max_render_fps` with `DragFloat` (live field list at about line 69).

## Design

Modules: `//src/unbound/shell:frame_pacing` (header-only), `//src/unbound/shell:frame_inputs`, `//src/unbound/shell:frame_assembly`, `//src/unbound/app:main`, `//src/unbound/app:config_menu`, `//src/unbound/config:config` (two constants and a comment), `configs/default.graphics.cfg`. `frame_assembly` gains a dep on `:frame_pacing` (same package; allowed).

- `k_max_render_fps` 360 -> 1000 (engineering choice: above every shipping monitor, 500 Hz included; the descriptor range follows the constant). `default.graphics.cfg` `max_render_fps = 240` (equals the struct default). `vsync` comment: "On: the display's refresh paces the frames and max_render_fps is not used. Off: max_render_fps caps the frame rate (presents without waiting for the display)."
- `frameRateCap(double max_render_fps, bool vsync, bool window_shows_nothing) -> std::optional<double>`: nothing shown -> `k_min_render_fps`; else vsync -> `nullopt` (no limiter); else `max_render_fps`.
- Deadline pacing, replacing `frameWaitNs`:

```cpp
struct FramePacer {
    std::int64_t planned_start_ns = -1;  ///< the planned start of the frame being run; -1 = none
};
```

  `frameDeadlineNs(pacer, cap, frame_start_ns)`: `period = round(1e9 / clamp(cap))` (clamp and NaN rule as `frameWaitNs` today, with the new ceiling). If `planned_start_ns < 0` or `frame_start_ns - planned_start_ns > period`, the anchor is `frame_start_ns`; else the anchor is `planned_start_ns`. Returns `anchor + period` and stores it as the next `planned_start_ns`. A frame that started up to one period late keeps the schedule (the next wait is shorter); later than that re-anchors (no burst of catch-up frames).
- `main.cpp`: keep one `FramePacer` across frames. Per frame: `cap = frameRateCap(config.max_render_fps, config.vsync, window_shows_nothing)`; with a cap, `deadline = frameDeadlineNs(&pacer, *cap, frame_start_ns)` and `SDL_DelayPrecise(deadline - now)` when positive; without one, `pacer = FramePacer{}` and no sleep. `frame_start_ns` is the loop's existing `frame_start` on the steady clock.
- HUD reference: `double fpsReference(bool vsync, double max_render_fps, double display_refresh_hz)` = vsync ? display_refresh_hz : max_render_fps. `FrameInputs` gains `double display_refresh_hz = 0.0;` which `main.cpp` fills each frame from `SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window))->refresh_rate` (0 when SDL returns null or 0). `frame_assembly.cpp`: `hud.max_fps = fpsReference(config.vsync, config.max_render_fps, in.display_refresh_hz)`. With an unknown refresh the readout stays white (the existing `max_fps <= 0` rule).
- `config_menu.cpp` `drawFieldRow`: `ImGui::BeginDisabled(field.key == "max_render_fps" && config->vsync)` around the widget, `EndDisabled` after it.

### Public API sketch

```cpp
// shell/frame_pacing.hpp

/// \brief The frame-rate cap to pace this frame with, or nullopt for none.
/// \detail k_min_render_fps while the window shows nothing (minimized or occluded), whatever
///   vsync says (a hidden window may not block on present); else nullopt when `vsync` (the
///   display's refresh paces the frames through the blocking swapchain acquire); else
///   `max_render_fps`. Pure, constexpr.
[[nodiscard]] constexpr std::optional<double> frameRateCap(double max_render_fps, bool vsync,
                                                           bool window_shows_nothing);

/// \brief The frame schedule carried across frames.
struct FramePacer {
    std::int64_t planned_start_ns = -1;  ///< planned start of the current frame; -1 = none yet
};

/// \brief The absolute time (same clock as `frame_start_ns`) the next frame may start at, so
///   frames start `period` apart on a fixed schedule.
/// \detail period = 1e9 / cap rounded half up to whole ns, cap = `max_render_fps` clamped to
///   [k_min_render_fps, k_max_render_fps] (non-finite counts as k_max_render_fps). The anchor is
///   `frame_start_ns` when `pacer->planned_start_ns` is -1 or `frame_start_ns -
///   pacer->planned_start_ns > period` (more than one period late: re-anchor), else
///   `pacer->planned_start_ns` (on time or up to one period late: keep the schedule, so a late
///   wake-up shortens the next wait instead of stretching every period). Returns anchor + period
///   and stores it in `pacer->planned_start_ns`. The caller sleeps until the returned time when
///   it lies ahead. Over many frames the mean start-to-start time equals the period whenever the
///   work plus the sleep overshoot of one frame stays below the period.
/// \pre pacer != nullptr.
[[nodiscard]] std::int64_t frameDeadlineNs(FramePacer* pacer, double max_render_fps,
                                           std::int64_t frame_start_ns);

/// \brief The rate the HUD fps readout is coloured against: `display_refresh_hz` when `vsync`,
///   else `max_render_fps`. 0 (an unknown refresh) leaves the readout white. Pure, constexpr.
[[nodiscard]] constexpr double fpsReference(bool vsync, double max_render_fps,
                                            double display_refresh_hz);

// shell/frame_inputs.hpp, FrameInputs:
double display_refresh_hz = 0.0;  ///< the window's display refresh rate, Hz; 0 when unknown
```

`frameWaitNs` is removed; `shell/frame_pacing_test.cc` follows the API change (coder rewrites the cases for the removed function onto `frameDeadlineNs`; tester audits).

### Blast radius

- `//src/unbound/config:config` (`game_config.hpp`): 140 dependents; edit = `k_max_render_fps` value and the `vsync` comment, one step of its own.
- `//src/unbound/shell:frame_inputs`: 35 dependents (one field), its own step.
- `//src/unbound/shell:frame_pacing`: 11; `:frame_assembly`: 16; `//src/unbound/app:config_menu`: 15.
- Changed files: game_config.hpp, default.graphics.cfg, frame_pacing.hpp, frame_pacing_test.cc (API follow), frame_inputs.hpp, frame_assembly.cpp, shell/BUILD.bazel, main.cpp, config_menu.cpp. Modules: config, shell, app. About 40 coder turns.

### Derived data

`configs/default.graphics.cfg` (pinned by `config/default_config_files_test`: key list only). Personal configs keep their value (with vsync on it no longer matters). No wire, kernel or map data.

## Acceptance criteria

- With `vsync = true` the main loop never sleeps for the cap (no `main.sleep` wait beyond 0 while the window is visible); with the window minimized it paces at `k_min_render_fps`.
- With `vsync = false`, `frameDeadlineNs` over 1000 simulated frames of 1 ms work and 0.2 ms sleep overshoot at a cap of 360 gives a mean start-to-start time within 0.5 % of 1e9/360 ns (today's duration rule gives 1e9/360 + 0.2 ms, about 7 % slower).
- `max_render_fps = 1000` is accepted by the parser; 1001 is rejected to the default like any out-of-range value.
- `configs/default.graphics.cfg` holds `max_render_fps = 240`.
- The config menu shows `max_render_fps` disabled while `vsync` is ticked, and editable while it is not.
- The HUD fps readout with vsync on is white at the display refresh and amber below 95 % of it.

## Test contract

- `frameRateCap`: (shows nothing, any vsync) -> k_min; (visible, vsync) -> nullopt; (visible, no vsync) -> the cap passed through.
- `frameDeadlineNs`: first call anchors at `frame_start_ns`; a frame started exactly on its planned start keeps the schedule; started period - 1 ns late keeps it; period + 1 ns late re-anchors; cap below k_min / above k_max / NaN / +inf clamp as documented; the mean-period property above with overshoot below the period.
- `fpsReference`: both branches; refresh 0 with vsync -> 0.
- Smoke: a loop of 1000 frames calling `frameDeadlineNs` with work 1 ms and wake = deadline + 0.2 ms at caps 60, 240, 360, 1000 (1000 Hz: period 1 ms equals the work, so the schedule re-anchors and the mean period is the work + overshoot; state the relation, not the number).
- Do not test: `k_max_render_fps`'s value beyond "the descriptor range equals the constants", SDL behaviour.

## Playtest steps

- P-PERF-18 Frame cap on a fast monitor (a monitor of refresh R, at least 144 Hz; `./play --host`, `bots 2`, F3 HUD fps readout, a fresh config dir: `./play --config-dir $(mktemp -d)`). (1) Defaults (vsync on): the readout sits at R minus at most 2 % and is white. Wrong: about 100, or about 240 on a faster monitor. (2) Escape > graphics: `max_render_fps` is greyed out while `vsync` is ticked. Untick `vsync`, set `max_render_fps` to R: the readout sits within 2 % of R. Set it to 1000 on a machine that renders the scene faster: the readout exceeds R and F3's main.sleep share falls toward 0. Wrong: the readout settles 5 % or more under the cap while main.sleep shows idle time.

Supersedes: none.

## Sequencing

1. `config/game_config.hpp` (`k_max_render_fps`, `vsync` comment) and `configs/default.graphics.cfg`. Build `//...`.
2. `shell/frame_inputs.hpp` field. Build `//src/unbound/...`.
3. `shell/frame_pacing.hpp` new API, `frameWaitNs` removed, `frame_pacing_test.cc` follows; `frame_assembly.cpp` + BUILD dep. Build `//src/unbound/shell/...` (main.cpp still calls the old functions: do steps 3 and 4 in one commit, or keep `frameWaitNs` until step 4 and delete it there).
4. `app/main.cpp` pacing and refresh rate; `app/config_menu.cpp` disabled row. Build `//...`.

Not in parallel with `PLAN-launch-view-on-join` (both edit `app/main.cpp`) or `PLAN-fov-range-order` (both edit `config_menu.cpp` `drawFieldRow`).

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete.
- [x] Numbers sourced (1000: engineering ceiling; 240: struct default; 360 Hz case from the playtest).
- [x] Current state cited from code (main.cpp pacing, gpu_context acquire, present_mode).
- [x] No geometric premise; the pacing property is a unit-test relation.
- [x] Playtest only real-hardware rate, absolute.
- [x] P-PERF-18 free.
- [x] No new edge outside the shell package.
- [x] Blast radius; the 140-dependent edit is step 1 alone.
- [x] Simulation untouched.
- [x] Criteria cover the scope; open questions empty.

Not established: the exact cause of the 340-of-360 fps (the overshoot model fits the numbers: 2.78 ms target, 2.94 ms observed = 0.16 ms per frame); P-PERF-18 (2) confirms on the hardware.
