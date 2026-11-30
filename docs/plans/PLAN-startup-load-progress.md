# PLAN-startup-load-progress: game start opens the window first and loads the map behind the progress box

Status: ready (after PLAN-map-load-progress has landed)
Pair: low
Backlog source: docs/backlog/ZZZ-housekeeping.md, "next" list: "investigate: loading bar during loading: how much effort would it be to add one"
Concept sources: none (presentation)
Series: 3 of 3. Needs `PLAN-renderer-map-swap` (factories without a map, `mapStageNames`, `mapStages`, `drawLoadingFrame`) and `PLAN-map-load-progress` (`shell/load_progress.hpp`, `app::runStagedLoad`) on `main`.
Owner of the plan: planner + developer.

## Goal

Today `./play` reads the map and builds the whole renderer before the window has drawn anything, so a start-up shows nothing (or an empty window) for as long as that takes.
After this plan the client opens its window and a renderer without a map first. It then reads the map, builds the overviews and runs the renderer's stages behind the same progress box a map change shows, with per-step times on stdout.
The dedicated server (`--serve`) is unchanged.

## Scope

- In, `app/main.cpp` only:
  - every role but `--serve` moves `loadMap` and the per-map builds after window, ImGui and a mapless renderer exist, and runs them through `runStagedLoad`;
  - the two map checks of a hosted session (slice_wars layout, flag-mode refusal) move into one helper that both `--serve` (before it starts) and `--host` (after the staged load) call;
  - error paths after the window exists clean up as the existing renderer-init failure does.
- Out:
  - The session threads' start, and anything after the renderer exists. A slow session start is not a step here; if P-SHELL-10 shows a gap after the box, that's a follow-up.
  - The connect box for joiners.
  - `--serve` start-up.
  - Any change to `render/`, `shell/` or `session/`.

## Current state

Read at `c572026`, line numbers before plans 1 and 2 of this series (both leave this region alone).

- `app/main.cpp:668-679`: `map_path` and `current_map_name` from tutorial / replay / `config.map_path`; `MapLoadState map_load_state; GameMap map;`.
- `:680-695`: `map = loadMap(map_path)` in a `try`. On failure in replay mode it prints `replay: map '%s' not found` (with `replay_map_stem`) and returns 1. Otherwise it prints `Failed to load map '%s': %s` and the `Run \`bazel build //...\` ...` hint, and returns 1. Both happen before any window exists.
- `:696-710`: `shared_map = make_shared<GameMap const>(map)`, `overview_terrain = buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells)`, `overview_structures = buildOverviewStructures(map)`, `flag_stands = flagStandObjectives(map)`, `map_max_terrain_mm = maxTerrainHeightMm(map)`, each a local initialised in place.
- `:712-743`: `server_constraint`, `host_swaps_to_3d`, the 2D-host clamp, `mode_rules`, `effective_bots`. None of them read `map`.
- `:744-761`: the two map checks, both for `k_host` and `k_serve`.
  - slice_wars: `if mode_rules.kind == k_slice_wars && (err = sliceWarsLayoutError(map))`, print `slice_wars needs a slice-wars map: %s`, return 1.
  - flag modes: `if (refusal = flagModeRefusal(mode_rules, config.game_mode, map.flag_modes, stemOfMapPath(config.map_path)))`, print `%s\n`, return 1.
- `:762-782`: the tutorial log line and the replay settings (no map).
- `:785-798`: `--serve` branch, `runDedicatedServer(&map, ...)`, never returns.
- `:800-866`: `SDL_Init`, `SDL_CreateWindow` (`:815-818`, hidden in capture mode), window mode, `ImGui::CreateContext` (`:853`), font, style.
- `:868-877`: backend clamps by build. `:878-892`: `make_renderer(bool want_3d)` lambda over `create3dRenderer(window, map, ...)` / `create2dRenderer(window, map, ...)`, which resets `applied_vsync`.
- `:893-903`: `renderer = make_renderer(render3d)` in a `try`. On failure it prints `Renderer init failed: %s`, then `ImGui::DestroyContext(); SDL_DestroyWindow(window); SDL_Quit(); return 1;`.
- `:903`: `if (capture_mode) renderer->setVsync(false);`.
- `:905-911` onward: `initial_state = makeSpawnState(map, ...)`, then the tutorial course check (`:1008-1020`, returns 1 without cleanup) and the session threads, which get `&map`.
- After plan 1: `create3dRenderer(window, width, height, ui_scale_percent, mesh_quality)` and `create2dRenderer(window, width, height, ui_scale_percent)` give a mapless renderer; `renderer->mapStageNames()` / `mapStages(map)` build it onto `map`.
- After plan 2:
  - `shell::startLoadProgress(map_name, names, now_ns)`, `k_read_map_step`, `k_overview_step` and `mapLoadText` (`shell/map_load_notice.hpp`) exist;
  - `app::runStagedLoad(renderer, progress, title, steps, ui_w, ui_h, now_ns)` returns `k_done` or `k_quit` and lets a step's exception propagate.
- `start_time` (the steady clock origin of the loop's `now_ns`) is declared at `:1095`, after the new load point. The start-up `now_ns` lambda therefore uses its own `auto const load_origin = steady_clock::now();` taken just before `startLoadProgress`. Only differences are shown, so the origin doesn't matter.

## Design

All in `app/main.cpp`. No new file, target or edge (`:main` already depends on `:staged_load` and `shell:load_progress` after plan 2).

### New order

1. **`:668-679` stays.** Then, instead of the load at `:680-710`, declare `std::shared_ptr<GameMap const> shared_map; OverviewTerrain overview_terrain; OverviewStructures overview_structures; std::vector<MapObjective> flag_stands; double map_max_terrain_mm = 0.0;`, keeping their comments.
2. **`:712-743` stays.**
3. **The map checks** become a function in `main.cpp`'s anonymous namespace:

   ```cpp
   /// \brief The refusal a hosted session (--host, --serve) prints and exits 1 on, or nullopt.
   /// \detail slice_wars without a slice-wars layout: "slice_wars needs a slice-wars map: <err>";
   ///   otherwise flagModeRefusal(rules, game_mode, map.flag_modes, stemOfMapPath(map_path)).
   std::optional<std::string> hostedMapRefusal(ModeRules const& rules, std::string const& game_mode,
                                               std::string const& map_path, GameMap const& map);
   ```

   Callers pass `config.map_path` as `map_path` (the unresolved session name, as today's `stemOfMapPath(config.map_path)`), `config.game_mode` and `mode_rules`. The texts are exactly today's. The block at `:744-761` is removed from its place.
4. **`--serve` branch:** before `runDedicatedServer`, `map = loadMap(map_path)` with today's two failure messages (non-replay text; `--serve` can't be a replay) and `return 1`. Then `hostedMapRefusal` printing `%s\n` and returning 1. `--serve` needs no `shared_map` or overviews; it never used them.
5. **`:819-892` stays.** Add a second lambda next to `make_renderer`: `make_mapless_renderer(bool want_3d)` over the factories without a map, with the same `#if` legs and the same `applied_vsync.reset()`.
6. **Start-up renderer:** `renderer = make_mapless_renderer(render3d)` in the existing `try`, with the same failure output and cleanup. Then `if (capture_mode) renderer->setVsync(false);`.
7. **Staged load:**
   - Title: `mapLoadText(current_map_name, mode)`, where `mode = modeName(mode_rules.kind)` for local play, `--host` and the tutorial, and empty for `--connect` and `--replay` (their mode is not known yet).
   - Names: `"read map"`, `"overview"`, then `renderer->mapStageNames()`.
   - `progress = startLoadProgress(current_map_name, names, now())`.
   - Steps:
     - read map: `map = loadMap(map_path); map_read = true;`
     - overview: `shared_map`, `overview_terrain`, `overview_structures`, `flag_stands`, `map_max_terrain_mm` as at `:696-710`;
     - one per `RendererMapStage` of `renderer->mapStages(map)`, called before the run (the stages read `map` only when they run).
   - `ui_w`/`ui_h` from `render::uiViewport(window_width, window_height, ui_scale_percent)`.
   - `runStagedLoad` inside a `try`:
     - exception with `!map_read`: today's map-failure messages (replay or not, the same two branches as `:680-695`), cleanup, return 1;
     - exception with `map_read`: `Renderer init failed: %s`, cleanup, return 1;
     - `k_quit`: cleanup, return 0.

     Cleanup is `renderer.reset(); ImGui::DestroyContext(); SDL_DestroyWindow(window); SDL_Quit();`.
8. **Hosted check:** `if (net.mode == NetMode::k_host)`, `hostedMapRefusal(...)`, on refusal print, cleanup, return 1.
9. **`:905` onward** unchanged.

The first world frame shows no box: the box exists only during `runStagedLoad`. `map_load_state` is untouched, so no hold follows start-up. There's no wait between steps beyond the loading frame itself, which in capture mode has vsync off.

### Public API sketch

No public declaration changes. `hostedMapRefusal` is file-local in `main.cpp` (Doxygen above) and not unit-tested; its texts are today's.

### Blast radius

`//src/unbound/app:main` only (a binary, no dependents). One file, about 30–50 coder turns. That's why the pair is `low`: one file, no sim, wire or threading change, and every move is listed in order above.

### Derived data

None. STATUS `presentation.md` gets a start-up clause (the orchestrator does this).

## Acceptance criteria

- In `main.cpp`, no `loadMap` call precedes `SDL_CreateWindow` except the one inside the `--serve` branch.
- The `--serve` branch loads the map, applies `hostedMapRefusal`, then calls `runDedicatedServer`, and opens no window.
- The start-up renderer comes from the factories without a map, and the map is built onto it only through `runStagedLoad`.
- The failure texts for a missing map (replay and non-replay), a renderer stage failure, a slice_wars layout error and a flag-mode refusal are byte-identical to today's.
- Every return after `SDL_CreateWindow` added by this plan destroys the renderer, the ImGui context and the window and calls `SDL_Quit` first.
- A start-up on the 3D backend prints 6 `[load] <stem>: ...` step lines and a total (read map, overview, four renderer stages); on the 2D backend 3 and a total.
- The gates in CLAUDE.md pass.

## Test contract

- No new unit tests: the change is ordering in `main.cpp`. `runStagedLoad` and the stages are tested by plans 1 and 2.
- The existing `//:smoke` stage and `tools/run_tests.sh` must stay green.
- **Smoke** (manual, part of P-SHELL-10): `./play` with a wrong `map_path` prints today's two lines and exits 1 after the window flashed; `./play --serve` with a slice_wars mode on a non-slice-wars map prints today's refusal and exits 1 without a window.

## Playtest steps

- **P-SHELL-10** Start-up progress box, 3D, at 1280x720 and 1920x1080 (`window_mode` windowed at both sizes).
  - (a) `./play` (local play) with `map_path = maps/dangerous_crossing_t2.ubdmap`.
    - Correct: the window appears at once, black, with the box "loading dangerous_crossing_t2 (<mode>)", a bar and 6 lines ticking from "[ ]" to "[x]". Then the game.
    - stdout has 6 `[load]` lines and a total.
  - (b) `./play --connect <host>`: the same box without a mode, then the connect box.
  - (c) `render_mode = 2d`: 3 lines.
  - (d) A wrong `map_path`: today's error text on stdout, exit code 1.
  - (e) `./play --host` with a flag mode on a map that refuses it: today's refusal text, exit 1.
  - (f) Close the window during the box: exit 0, no crash.
  - Wrong: the box after a long blank window, a missing line, a crash on any error path, a box left on the first game frame.

## Sequencing

1. `hostedMapRefusal` added and used at today's spot (`:744-761`). Green, same behaviour.
2. The `--serve` branch loads its own map and calls `hostedMapRefusal`. The general load at `:680-710` still runs for every role. Green.
3. `make_mapless_renderer`; the start-up renderer, the staged load, the host check after it; remove the old load at `:680-710` and the old checks. Green.

Sequential, one file. It conflicts with any plan editing `main.cpp:660-910`.

## Out of scope / follow-ups

- A "starting session" step that lasts until the first `SessionView` of the new session, if P-SHELL-10 shows a gap after the box.
- The joiner's "server loads map" (follow-up 4 of `PLAN-map-load-progress`).

## Open questions

None.

## Ready checklist (planner)

- [x] No public API change; the file-local helper has `\brief`/`\detail`.
- [x] Line counts recomputed: 3D 2 + 4 = 6, 2D 2 + 1 = 3.
- [x] Current state cited from `main.cpp` at `c572026`, with the plan 1 and 2 APIs named as they define them.
- [x] No geometric premise; derived data: none.
- [x] P-SHELL-10 is free (P-SHELL-09 is taken by plan 2).
- [x] No new edge.
- [x] One file, a binary target.
- [x] Simulation untouched.
- [x] Acceptance covers every "In" line.
- [x] Open questions empty.
