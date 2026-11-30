# PLAN-map-load-progress: a map change shows a checklist with a progress bar and the time of each step

Status: ready (after PLAN-renderer-map-swap has landed)
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "next" list: "investigate: loading bar during loading: how much effort would it be to add one"
Concept sources: none (presentation; no guidance row covers loading)
Series: 2 of 3. Needs `PLAN-renderer-map-swap` (the `Renderer` stage API) on `main`. Next: `PLAN-startup-load-progress` reuses `app/staged_load` from this plan.
Owner of the plan: planner + developer.

## Goal

On a map change the player sees what is happening and how far it is: a centred box with the map and mode, a progress bar, and one line per step ("server loads map", "read map", "overview", then the renderer's stages), each with its time.
Each step's time also goes to stdout, so a slow step can be named without a profiler.
Today the box holds one line and the picture freezes for the whole load.

## Scope

- In:
  - A pure leaf `shell/load_progress.hpp`: the step list, the finished durations, the bar fraction, the box lines and the stdout lines.
  - `app/staged_load.{hpp,cpp}`: `runStagedLoad` runs a list of steps and presents one loading frame (black, the box on it) before each.
  - `app::drawMapLoadBox` draws title, bar and lines.
  - `app/main.cpp`:
    - creates the progress when the box first appears;
    - times the session thread's load as the step "server loads map" (host and local play);
    - runs read map, overview and the renderer stages through `runStagedLoad`;
    - keeps the box with every step done and a total line for the existing hold.
- Out:
  - A joiner seeing the remote server's load. That needs a wire signal; follow-up 4 below.
  - Start-up (`PLAN-startup-load-progress`).
  - The double map read (ISSUE 26-11-14-14 (c)).
  - Progress inside a step.
  - Any change to `shell/map_load_notice.hpp` (107 dependents) or `render/renderer_api.hpp`.
  - The every-frame retry after a failed `loadMap` stays as today.

## Current state

Read at `c572026`; the renderer API is as `PLAN-renderer-map-swap` defines it.

- `shell/map_load_notice.hpp` (target `//src/unbound/shell:map_load_notice`, header-only, no deps):
  - `mapStemOf`, `mapLoadText(map_name, mode_name)` ("loading <stem> (<mode>)");
  - `MapLoadState {pending, box_presented, loaded_at_ns, shown}`;
  - `stepMapLoad`, `stepSessionMapLoad(state, loading, announced, current, now_ns)`, `markMapLoadBoxPresented`, `noteMapLoaded`, `k_map_load_box_hold_ns = 1 s`.

  The box is drawn in every frame with `draw_box`. A load follows at least one presented box frame. When the session thread is loading (`loading` non-empty) nothing loads on main. In the frame where the session has finished, `load_now` is set.
- `app/main.cpp:1361-1400`: per frame, `stepSessionMapLoad` with `loading = view->map_loading->map_name` (empty in replay mode or when absent), then the blocking load when `load_now` (after `PLAN-renderer-map-swap`: `loadMap`, temporaries, `releaseMap`, commit, stages, fallback). `noteMapLoaded(map_load_state, now_ns)` uses the frame's `now_ns`.
- `app/main.cpp:1612-1623`: after `renderer->beginFrame()`, `if (map_load_frame.draw_box)` calls `app::drawMapLoadBox(mapLoadText(map_load_state.shown, <mode>), ui_w, ui_h)` and `markMapLoadBoxPresented`. `<mode>` is `view->map_loading->mode_name` when set, else `modeName(view->match.mode)` when `view->match.mode_announced`, else empty. `ui_w`/`ui_h` come from `render::uiViewport(window_width, window_height, ui_scale_percent)` (`:1505-1508`).
- `app/shell_panels.cpp:50-60` `drawMapLoadBox(text, window_width, window_height)`: a centred auto-resizing ImGui window, flags NoTitleBar, NoResize, NoMove, NoInputs, one `TextUnformatted`. Its only caller is `main.cpp:1615`. `map_load_notice.hpp:8` names it in a comment, and that comment stays true.
- Session side: `session/host_session.cpp:350-361` and `session/local_session.cpp:530-539` publish `SessionView::map_loading` (map and mode name) before `executeHostCommand`/`execute_local_command` and clear it after. A joiner never sets it; its client thread loads the announced map itself (`session/client_session.cpp:224-233`) while main loads its own copy.
- Event pumping: `app/frame_pump.cpp:113` drains `SDL_PollEvent` once per frame. Nothing else polls.
- ImGui 1.92.8: `ImGui::ProgressBar(float fraction, const ImVec2& size_arg = ImVec2(-FLT_MIN, 0), const char* overlay = NULL)` (`external/+http_archive+imgui/imgui.h:643`). A default-width bar in an auto-resizing window has no width to fill, so the bar gets an explicit width.
- `std::format` is already used in `render/profile_rows.cpp`.
- STATUS: `docs/status/presentation.md:28`. Playtests P-SHELL-06 and P-SHELL-07 describe the box as "the picture freezes for the load with the box visible". This plan replaces that freeze with black loading frames. The orchestrator rewrites both steps when it lands.

## Design

Modules: `shell` (new leaf), `app`. New edges: `app:staged_load` → `shell:load_progress`, `render:api`, `app:shell_panels`, `third_party/sdl3`; `app:main` → `app:staged_load`, `shell:load_progress`. `app:shell_panels` gets no new edge (its new signature takes plain strings). All are `app` → lower edges, which `scripts/dependency_rules.txt` already allows (app depends on everything).

### Steps of a map change

| Step | Name | When it is listed | What runs |
|---|---|---|---|
| 1 | `"server loads map"` | the session thread was loading when the box first appeared (host, local play) | nothing on main: it runs from the frame the progress is created until the frame `load_now` is set |
| 2 | `"read map"` | always | `loaded = loadMap(resolveRuntimePath(announced.map_name))` |
| 3 | `"overview"` | always | `next_shared`, `next_terrain`, `next_structures`, `next_stands`, `next_max` from `loaded`, then the commit: `renderer->releaseMap()`, the moves into `map`, `shared_map` and the overview locals, `current_map_name`, `map_changed = true` |
| 4.. | `renderer->mapStageNames()` | always | `renderer->mapStages(map)`, one per step |

The commit moves to the end of step 3, so it's no longer between steps.

Exceptions keep `PLAN-renderer-map-swap`'s rule: before the commit, log `failed to load server map` and leave everything as it was (the progress is dropped and recreated next frame). In a renderer stage, use the renderer fallback. Use a `bool committed` local to tell the two apart.

### Progress lifetime in main

- **Declare** `std::optional<shell::LoadProgress> load_progress;` next to `map_load_state`.
- **Create:** right after `stepSessionMapLoad`, if `map_load_frame.draw_box && !map_load_state.pending.empty()` and (`!load_progress` or `load_progress->map_name != map_load_state.pending`):

  ```text
  load_progress = startLoadProgress(map_load_state.pending, names, now_ns)
  ```

  `names` is `"server loads map"` if `loading` is non-empty, then `"read map"`, `"overview"`, then `renderer->mapStageNames()` as strings.
- **Drop:** if `!map_load_frame.draw_box`, `load_progress.reset()`.
- **Load:** when `map_load_frame.load_now`:
  1. If the first name is `"server loads map"` and no step is finished yet, `finishLoadStep(*load_progress, now_ns)`.
  2. Build the remaining steps as lambdas: step 2, step 3, then one lambda per `RendererMapStage::run`, from `renderer->mapStages(map)` called before running. The stages read `map` only when they run, which is after the commit in step 3.
  3. Call `runStagedLoad(*renderer, *load_progress, title, steps, ui_w, ui_h, steady_now)`, where `steady_now` returns `steady_clock::now() - start_time` in ns, the clock `now_ns` uses, and `ui_w`/`ui_h` are computed there with the same `uiViewport` expression as `:1505`.
  4. On `k_quit`: `running = false; continue;`.
  5. On `k_done`: `noteMapLoaded(map_load_state, steady_now())`, so the 1 s hold starts after the load and not at the frame start; `applied_relative_mouse.reset()`; today's `switched to server map` log line.
- **Title:** recomputed every frame with today's expression (`mapLoadText(map_load_state.shown, <mode>)`), so a mode announced mid-load shows. It's computed once before the `load_now` block and passed to `runStagedLoad`.
- **Draw** (`:1614`): `drawMapLoadBox(title, load_progress ? loadProgressLines(*load_progress, now_ns) : {}, load_progress ? loadFraction(*load_progress) : 0.0f, ui_w, ui_h)`. During the hold every step is finished, so the box shows all `[x]` lines, the total line and a full bar.

### runStagedLoad

For each remaining step i:

1. Drain `SDL_PollEvent`. On `SDL_EVENT_QUIT`, return `k_quit` at once (step i not run, `progress` unchanged). Every other event is dropped.
2. `renderer.beginFrame()`; `drawMapLoadBox(title, loadProgressLines(progress, now_ns()), loadFraction(progress), ui_w, ui_h)`; `renderer.drawLoadingFrame()`.
3. `steps[i]()`. An exception propagates and `progress` stays at step i.
4. `finishLoadStep(progress, now_ns())`; `std::printf("%s\n", loadLogLine(progress, finished - 1).c_str())`.

On entry, it first prints `loadLogLine` for every step already finished (the session step). After the last step it prints `loadTotalLogLine(progress)` and returns `k_done`.

Each loading frame waits for vsync when it is on: at most one refresh per step, about 17 ms at 60 Hz. That's 7 frames on the 3D path with a session step (about 0.12 s added), accepted.

### Box layout

`drawMapLoadBox` keeps its window flags and centring. Inside:

- the title with `TextUnformatted`;
- `ImGui::ProgressBar(fraction, ImVec2(k_map_load_bar_width, 0.0f), "")` with `k_map_load_bar_width = 320.0f` logical px (engineering choice: the widest line, "[x] sky, zones and signs  0.00 s", is about 260 px in the UI font);
- each line with `TextUnformatted`.

On the 720-unit logical viewport the box is the title, a bar and at most 8 lines (about 190 px). It's centred and fits at 1280x720 and 1920x1080, the same logical layout at both.

### Public API sketch

```cpp
// src/unbound/shell/load_progress.hpp -- target //src/unbound/shell:load_progress
// (header-only, deps: :map_load_notice). Pure: no SDL, no ImGui, no clock.
namespace unbound::shell {

/// \brief The step a host or local session spends loading the new map on its own thread.
inline constexpr std::string_view k_session_load_step = "server loads map";
/// \brief The client reading the new map file.
inline constexpr std::string_view k_read_map_step = "read map";
/// \brief The client's overview grid, structure footprints, flag stands and map copies.
inline constexpr std::string_view k_overview_step = "overview";

/// \brief A load in progress: its steps, the durations of those finished, when the running one
///   began. Steps finish strictly in order.
struct LoadProgress {
    std::string map_name;                    ///< the session map name the load is for
    std::vector<std::string> step_names;     ///< every step, in run order
    std::vector<std::int64_t> durations_ns;  ///< one per finished step; size() = finished count
    std::int64_t step_started_ns = 0;        ///< when the running (first unfinished) step began
};

/// \brief A load of `map_name` over `step_names`, none finished, the first running from `now_ns`.
[[nodiscard]] LoadProgress startLoadProgress(std::string map_name,
                                             std::vector<std::string> step_names,
                                             std::int64_t now_ns);

/// \brief True iff every step has finished (durations_ns.size() == step_names.size()); true for
///   an empty step list.
[[nodiscard]] bool loadFinished(LoadProgress const& progress);

/// \brief Finishes the running step at `now_ns`: appends max(0, now_ns - step_started_ns) to
///   durations_ns and sets step_started_ns = now_ns (the next step starts at once).
/// \pre !loadFinished(progress).
void finishLoadStep(LoadProgress& progress, std::int64_t now_ns);

/// \brief The bar's fill: finished steps / all steps, in [0, 1]; a running step adds nothing;
///   1 for an empty step list.
[[nodiscard]] float loadFraction(LoadProgress const& progress);

/// \brief A duration as seconds with two decimals and " s": std::format("{:.2f} s", ns / 1e9).
///   0 gives "0.00 s", 1'234'000'000 gives "1.23 s". Negative input is formatted as given.
[[nodiscard]] std::string loadSecondsText(std::int64_t ns);

/// \brief The box's lines at `now_ns`, one per step in order, then a total line once finished.
/// \detail Step i < finished: "[x] <name>  <loadSecondsText(durations_ns[i])>".
///   Step i == finished (the running one): "[>] <name>  <loadSecondsText(max(0, now_ns -
///   step_started_ns))>". Step i > finished: "[ ] <name>". Two spaces separate name and time.
///   When loadFinished: one more line, "total  <loadSecondsText(sum of durations_ns)>".
///   An empty step list gives one line, "total  0.00 s".
[[nodiscard]] std::vector<std::string> loadProgressLines(LoadProgress const& progress,
                                                         std::int64_t now_ns);

/// \brief The stdout line of finished step `index`: "[load] <stem>: <name> <ms> ms", stem =
///   mapStemOf(map_name), ms = (durations_ns[index] + 500'000) / 1'000'000 (rounded to nearest).
/// \pre index < progress.durations_ns.size().
[[nodiscard]] std::string loadLogLine(LoadProgress const& progress, std::size_t index);

/// \brief "[load] <stem>: total <ms> ms" over the sum of durations_ns, rounded as loadLogLine.
[[nodiscard]] std::string loadTotalLogLine(LoadProgress const& progress);

}  // namespace unbound::shell
```

Header-only `inline` functions, as `map_load_notice.hpp` is, so the target has no `srcs`.

```cpp
// src/unbound/app/staged_load.hpp -- target //src/unbound/app:staged_load
namespace unbound::app {

/// \brief How runStagedLoad ended.
enum class StagedLoadEnd { k_done, k_quit };

/// \brief Runs `steps` as the unfinished steps of `progress`, presenting one loading frame
///   (black, the map-load box with `title`, the bar and the lines) before each step.
/// \detail On entry prints loadLogLine for every step already finished. Then for each step:
///   drains SDL's event queue (an SDL_EVENT_QUIT returns k_quit before the step runs, `progress`
///   untouched by that step; every other event is dropped); renderer.beginFrame(),
///   drawMapLoadBox, renderer.drawLoadingFrame(); runs the step; finishLoadStep(progress,
///   now_ns()); prints loadLogLine of it. After the last step prints loadTotalLogLine and returns
///   k_done. An exception from a step propagates; `progress` then still has that step running
///   and the later steps are not run. An empty `steps` presents nothing and returns k_done after
///   printing the lines.
/// \pre steps.size() == progress.step_names.size() - progress.durations_ns.size(); called
///   outside a frame; `now_ns` is non-decreasing; ui_w > 0 && ui_h > 0.
[[nodiscard]] StagedLoadEnd runStagedLoad(Renderer& renderer, shell::LoadProgress& progress,
                                          std::string const& title,
                                          std::vector<std::function<void()>> const& steps,
                                          int ui_w, int ui_h,
                                          std::function<std::int64_t()> const& now_ns);

}  // namespace unbound::app

// src/unbound/app/shell_panels.hpp (changed)
/// \brief The map-load box: a centred, input-transparent window with `title`, a progress bar
///   k_map_load_bar_width logical px wide filled to `fraction` (clamped to [0, 1] by ImGui), then
///   each of `lines`. Takes the logical UI size.
void drawMapLoadBox(std::string const& title, std::vector<std::string> const& lines,
                    float fraction, int window_width, int window_height);
```

BUILD: `cc_library(name = "load_progress", hdrs = ["load_progress.hpp"], deps = [":map_load_notice"], visibility = public)` in `src/unbound/shell/BUILD.bazel`. `cc_library(name = "staged_load", srcs = ["staged_load.cpp"], hdrs = ["staged_load.hpp"], deps = [":shell_panels", "//src/unbound/render:api", "//src/unbound/shell:load_progress", "//third_party/sdl3"], visibility = public)` in `src/unbound/app/BUILD.bazel` (`staged_load.cpp` includes no ImGui header: the box is drawn through `drawMapLoadBox`); `:main` gains `:staged_load` and `//src/unbound/shell:load_progress`.

### Blast radius

| File | Target | rdeps |
|---|---|---|
| `shell/load_progress.hpp` (new) | `//src/unbound/shell:load_progress` | 0 (new) |
| `app/staged_load.{hpp,cpp}` (new) | `//src/unbound/app:staged_load` | 0 (new) |
| `app/shell_panels.{hpp,cpp}` | `//src/unbound/app:shell_panels` | 13 |
| `app/main.cpp` | `//src/unbound/app:main` | binary |

Two BUILD files. Eight files, modules `shell` and `app`, about 60–80 coder turns. No widely included header.

### Derived data

None: no wire, snapshot, kernel hash or map format change. STATUS `presentation.md:28` and P-SHELL-06/07 wording change (the orchestrator does this).

## Acceptance criteria

- `src/unbound/shell/load_progress.hpp` exists with the declarations and Doxygen above. Its target depends only on `:map_load_notice`.
- `app::runStagedLoad` matches its Doxygen: one `beginFrame` + `drawMapLoadBox` + `drawLoadingFrame` before each step, a quit check before each step, the log lines.
- `app/main.cpp` creates `load_progress` with `"server loads map"` first exactly when `loading` was non-empty at creation, then `"read map"`, `"overview"` and `renderer->mapStageNames()`.
- `renderer->releaseMap()` in `main.cpp` runs inside the `"overview"` step, after every temporary is built.
- `noteMapLoaded` after a staged load gets the time after the load, not the frame's `now_ns`.
- A map change on the 3D backend in host or local play prints, in order, one `[load] <stem>: <name> <ms> ms` line per step (7 lines) and one `[load] <stem>: total <ms> ms`. A joiner prints 6 lines (no server step) and the total. On the 2D backend there are 3 fewer (one renderer stage instead of four).
- `drawMapLoadBox`'s only caller passes the progress lines and fraction. The bar is 320 logical px wide.
- The gates in CLAUDE.md pass (`tools/run_tests.sh`, the dependency, unused-dep and docs-refs checks).

## Test contract

- **`startLoadProgress`:**
  - with n names (classes: n = 0, n = 1, n = several): nothing finished, `step_started_ns == now_ns`, `map_name` and names kept in order;
  - `loadFinished` true iff n = 0.
- **`finishLoadStep`:**
  - classes: a later time; the same time (duration 0); an earlier time (duration clamps to 0);
  - after k calls on n > k steps, `durations_ns.size() == k`, `step_started_ns` is the last `now_ns`, each duration is the gap between successive calls (or from the start for the first);
  - calling it on a finished progress violates the `\pre` (undefined, not tested).
- **`loadFraction`:** 0 with nothing finished (n ≥ 1); k/n after k; exactly 1 when finished; 1 for n = 0; it never decreases over successive finishes.
- **`loadSecondsText`:**
  - 0 → "0.00 s";
  - 1'234'000'000 → "1.23 s";
  - rounding at the boundary per `std::format`: 4'999'999 → "0.00 s", 5'000'001 → "0.01 s".
- **`loadProgressLines`:**
  - line count is n while running and n + 1 when finished;
  - prefixes: "[x] " for finished, "[>] " for exactly the first unfinished, "[ ] " after it;
  - the running line's time follows `now_ns - step_started_ns`, and a `now_ns` before the start shows "0.00 s";
  - the total line equals "total  " + `loadSecondsText(sum)`;
  - n = 0 gives exactly {"total  0.00 s"}.
  - Test with names you make up; don't use the real step names.
- **`loadLogLine` / `loadTotalLogLine`:**
  - the stem comes from `mapStemOf` ("maps/ubd_drop.ubdmap" → "ubd_drop");
  - ms rounds to nearest: 499'999 ns → "0 ms", 500'000 ns → "1 ms", 1'499'999 → "1 ms";
  - the total sums every finished duration;
  - `index` out of range violates the `\pre`.
- **`runStagedLoad`** (GPU; through `app::OffscreenRenderer` on any test map, `GTEST_SKIP()` when `create` returns null; file `src/unbound/app/staged_load_test.cc`):
  - three steps that append their index to a vector run in order, return `k_done` and leave `loadFinished(progress)`;
  - with a progress whose first step is already finished and two steps passed, both run;
  - a step that throws propagates the exception, the later step doesn't run, and `durations_ns.size()` equals the steps finished before it;
  - after `SDL_PushEvent` of an `SDL_EVENT_QUIT`, it returns `k_quit` and no step runs;
  - an empty `steps` returns `k_done`.
  - The `now_ns` passed in can be a counter, so the durations are exact.
- **Smoke:** the `runStagedLoad` ordering case. The full map change is P-SHELL-09.
- **Don't test:** the step name constants' texts, the bar width, frame timing, stdout capture.

## Playtest steps

- **P-SHELL-09** Map-change progress box, at 1280x720 and 1920x1080, 3D.
  - (a) `./play --host` on `drop`, `/force map dangerous_crossing_t2`.
    - Correct: after the countdown the box shows "loading dangerous_crossing_t2 (<mode>)", a bar and 7 lines, the first "[>] server loads map" with a growing time over the still-drawn world. Then the screen turns black around the box while the lines tick to "[x]" one by one and the bar fills. Then the spawn screen with all lines "[x]" and a "total" line for about a second.
    - stdout has 7 `[load]` lines and a total.
  - (b) Local play (`./play`, PLAY LOCAL), `/force map ubd_skatepark`: as (a).
  - (c) A joiner on (a)'s host: 6 lines, no server step.
  - (d) Repeat (a) with `render_mode = 2d`: 4 lines.
  - (e) Close the window during the black phase: the game exits without a crash.
  - Wrong: lines out of order, a bar that goes backwards, a step stuck at "[>]", a box cut at the screen edge, no hold.
  - Over-corrected: a box on `/force restart` or `/force mode`.

## Sequencing

1. `shell/load_progress.hpp` and its BUILD target. Green on its own.
2. `app/shell_panels.{hpp,cpp}`: the new `drawMapLoadBox` signature, with `main.cpp:1615` updated to pass `{}` and `0.0f` (same look plus an empty bar). Green.
3. `app/staged_load.{hpp,cpp}` and its BUILD target. Green.
4. `app/main.cpp`: progress lifetime, the step lambdas, `runStagedLoad`, the drawing call with lines and fraction; `:main` deps. Green.

Sequential. Disjoint from `PLAN-renderer-map-swap`'s files except `main.cpp:1360-1400`, which that plan must have landed first. `PLAN-startup-load-progress` waits for this plan.

## Out of scope / follow-ups

- **Follow-up 4, "server is loading" for joiners:** the host sends a reliable "map switch started (map, mode)" when `pendingMapSwitch` fires. The client publishes it as `SessionView::map_loading`, so a joiner's box gets the "server loads map" step too. That's a wire change and needs its own small plan.
- The double map read (ISSUE 26-11-14-14 (c)): handing the session's loaded map to main would drop "read map" from host and local play.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Numbers: bar width 320 logical px (stated choice), line counts recomputed from the step table: 3D host/local 1 + 2 + 4 = 7, joiner 6, 2D host 1 + 2 + 1 = 4, joiner 3.
- [x] Current state cited from code read at `c572026`, ImGui from 1.92.8's header.
- [x] No geometric premise; derived data: none.
- [x] P-SHELL-09 is free (last P-SHELL-08); no issue IDs closed.
- [x] Edges are app → lower only; no cycle.
- [x] Blast radius filled in; no shared header touched.
- [x] Simulation untouched.
- [x] Acceptance and tests cover every "In" line.
- [x] Open questions empty.
