# PLAN-host-map-load-box: the host sees the loading box while its own session loads the map

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-11.md ("no message before map change / after successful vote ... the client should show a "switching map to MAPNAME (MODENAME)"" and "above was officially implemented, but at least as host you do not see it"). Developer, 2026-11-14: as host the chat countdown and the MAP CHANGE panel show, the "loading <map> (<mode>)" box does not.
Concept sources: guidance/unbound - menus.csv and hud.csv have no row on map loading; none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When a listen host or local play changes map, the screen freezes while the map loads, and no box says why. The box exists (`shell/map_load_notice.hpp`). It names the map only after the session thread has finished its own blocking load, so it misses the freeze. After this plan the box is up for the whole freeze on the host and in local play, as it already is for a joiner.

## Scope

- In: the host thread (`runHostThread`) and the local-play thread (`runPhysicsThread`) publish "loading <map path> (<mode>)" before their blocking `loadMap` of a `ChangeMapCommand` and clear it after. The main loop shows the box from that publish on, without loading anything itself until the session announces the new map. From then on the existing flow runs unchanged (load, hold for 1 s).
- Out: the double load (the session thread and the main thread each read the map file; follow-up: hand the session's loaded map to the render side). Local play has no 3 s map-switch hold (`GameHost::queueCommand` only); follow-up if wanted. `/force restart` and `/force mode` (no map file is read, no box). Joiners (already correct, P-SHELL-06 b).

## Current state (code at `ca9018e`)

- `src/unbound/shell/map_load_notice.hpp` (target `//src/unbound/shell:map_load_notice`, header-only, no deps): `MapLoadState{pending, box_presented, loaded_at_ns, shown}`, `MapLoadFrame{load_now, draw_box}`, `stepMapLoad(state, announced, current, now_ns)`, `markMapLoadBoxPresented`, `noteMapLoaded`, `mapLoadText(map_name, mode_name)` = "loading <stem>[ (<mode>)]", `k_map_load_box_hold_ns` = 1 s.
- `src/unbound/app/main.cpp:1211-1245`: `stepMapLoad(map_load_state, replay_mode ? "" : view->session.map_name, current_map_name, now_ns)`; on `load_now` the main thread runs its own `loadMap`, then `noteMapLoaded`. Lines 1455-1462: the box text is `mapLoadText(map_load_state.shown, view->match.mode_announced ? modeName(view->match.mode) : "")`, drawn by `app::drawMapLoadBox` (`app/shell_panels.cpp:50`), then `markMapLoadBoxPresented`.
- Host: `src/unbound/session/host_session.cpp:340-357` runs `executeHostCommand` for each `host.takePendingCommands()` entry. `session/host_commands.cpp:58-83`: a `ChangeMapCommand` calls `loadMap(resolveRuntimePath(mapPathForStem(stem)))` on the host thread (the freeze), rebuilds, and only then does `host_session.cpp:350` call `session_view.setSession(SessionInfo{..., mapPathForStem(map_stem), ...})`. The view is published once per loop at `session_view.publish(session_view_buffer)`. The mode the switch names: `change.mode.value_or(current kind)` (`server/game_host.cpp:646`, `queueCommand`).
- Local play: `src/unbound/session/local_session.cpp:513-515` runs `execute_local_command` for each pending command; `session/local_commands.cpp:67-79` loads the map the same way; `refresh_after_rebuild` (`local_session.cpp:312-327`) then calls `setSession(... loaded_map_name)`.
- `SessionView` (`src/unbound/shell/session_datums.hpp:311`, target `//src/unbound/shell:session_datums`), filled by `SessionViewBuilder` (`src/unbound/session/session_view.hpp:34`, target `//src/unbound/session:session_view`).
- `ChangeMapCommand{stem, std::optional<ModeKind> mode}` (`server/server_command.hpp:16`); `modeName(ModeKind)` (`unbound/game/game_mode.hpp:44`).
- Issues: ISSUE 26-10-21-13 (renderer null after a throw in the main load) sits at the main-thread load and is not touched.

## Design

Data: new struct `shell::SessionMapLoad{std::string map_name; std::string mode_name;}` in `map_load_notice.hpp`; `SessionView` gains `std::optional<shell::SessionMapLoad> map_loading` (empty by default). New dependency `session_datums -> map_load_notice` (same package, leaf; no MAP change).

Producer (session threads), for each pending `ChangeMapCommand` only, right before the command runs:
`session_view.setMapLoading(SessionMapLoad{mapPathForStem(stem), std::string(modeName(change.mode.value_or(<current mode kind>)))})`, then `session_view.publish(session_view_buffer)`. After it runs, success or failure: `session_view.setMapLoading(std::nullopt)`; the loop's own publish carries it with the new session. Host: current kind `mode_rules.kind` before the command; local play: `mode_rules.kind` in `local_session.cpp`.

Consumer (main): `stepSessionMapLoad(map_load_state, loading, announced, current_map_name, now_ns)` replaces the `stepMapLoad` call. Here `loading = replay_mode || !view->map_loading ? "" : view->map_loading->map_name`. The box text uses `view->map_loading->mode_name` while `map_loading` is set, otherwise the current rule.

Timeline on the host: publish loading -> main draws the box on its next frame (no load) -> host thread loads (freeze, box visible) -> host announces the new map, loading cleared -> main loads in its first frame (`box_presented` already true) -> 1 s hold.

No wire, config, sim or map-format change. Threads: `map_loading` is written only by the session thread through the builder and read only by the main thread through the published view, like every other `SessionView` field.

### Public API sketch

```cpp
// src/unbound/shell/map_load_notice.hpp

/// \brief A map the session thread is loading right now, as its thread publishes it.
struct SessionMapLoad {
    std::string map_name;   ///< the session map name being loaded ("maps/<stem>.fpsmap")
    std::string mode_name;  ///< the mode the new map runs, modeName of its ModeKind
};

/// \brief One frame's decision when the session thread may itself be loading `loading`; called
///   once per frame before the load, in place of stepMapLoad.
/// \detail - `loading` non-empty and different from `current`: the box names `loading` and
///     nothing loads: when `loading` differs from `state.pending`, pending = shown = loading,
///     box_presented = false and loaded_at_ns clears; then draw_box = true, load_now = false
///     (whatever `announced` says).
///   - otherwise exactly `stepMapLoad(state, announced, current, now_ns)`.
///   So when the session finishes and announces the same name with `loading` empty, a box that
///   was presented loads in that very frame (pending == announced, box_presented true). A
///   failed session load (loading clears, `announced` stays `current`) drops pending, and the
///   box disappears without a hold. `loading == current` is treated as no load.
[[nodiscard]] MapLoadFrame stepSessionMapLoad(MapLoadState& state, std::string_view loading,
                                              std::string_view announced,
                                              std::string_view current, std::int64_t now_ns);
```

```cpp
// src/unbound/shell/session_datums.hpp, SessionView
    /// The map the publishing session thread is loading at this publish (host and local play,
    /// set right before their blocking load of a map change and cleared after it); empty
    /// otherwise and always on a joiner and in a replay.
    std::optional<shell::SessionMapLoad> map_loading;

// src/unbound/session/session_view.hpp, SessionViewBuilder
    /// \brief Replaces `SessionView::map_loading`.
    void setMapLoading(std::optional<shell::SessionMapLoad> loading);
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `shell/map_load_notice.hpp` | `//src/unbound/shell:map_load_notice` | 8 |
| `shell/session_datums.hpp` (one additive field) | `//src/unbound/shell:session_datums` | 92 |
| `session/session_view.hpp` (one setter) | `//src/unbound/session:session_view` | 39 |
| `host_session.cpp`, `local_session.cpp`, `app/main.cpp` | cpp only | — |

The `session_datums.hpp` edit is additive and gets its own first step. Size: 7 files (plus BUILD), 3 modules (shell, session, app), about 40 coder turns.

### Derived data

None: no snapshot, wire, replay, kernel or map change. P-SHELL-06 stays as written; the new step covers the host side.

## Acceptance criteria

- `stepSessionMapLoad` behaves as its `\detail` for every class below.
- `host_session.cpp` and `local_session.cpp` set `map_loading` and publish before running a `ChangeMapCommand`, and clear it after; no other command touches it (read in the diff).
- `main.cpp` calls `stepSessionMapLoad` (with empty `loading` in replay mode) and names the mode from `map_loading` while it is set.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`stepSessionMapLoad` (in `map_load_notice_test.cc`, pure; `markMapLoadBoxPresented` and `noteMapLoaded` as the caller uses them):
- loading empty -> identical results and state to `stepMapLoad` on the same inputs (one case per `stepMapLoad` branch);
- loading set, != current: draw_box true, load_now false, also over many frames and with `box_presented` true; `shown` equals `loading`; `announced` equal to `loading` while loading is still set does not load;
- the hand-over: frames with loading = X (box presented), then loading empty and announced = X -> load_now and draw_box in that first frame; after `noteMapLoaded` the hold draws until `k_map_load_box_hold_ns` and stops at it (boundary: `now - loaded_at == hold - 1` draws, `== hold` does not);
- failed load: loading = X presented, then loading empty and announced == current -> draw_box false, pending empty;
- loading == current -> as `stepMapLoad`;
- a new `loading` Y replacing X -> pending = shown = Y, box_presented false.
`SessionViewBuilder::setMapLoading`: the published view carries the value; default empty.
Smoke: none beyond the pure sequence above (the session threads are not unit-seamed for a map change). Must not test: the hold's length beyond the named constant, the box's pixels.

## Playtest steps

- P-SHELL-07 Host map-load box (1280x720 and 1920x1080). (a) `./play --host` on `drop`, `/force map rabbit_hole`. Correct: the 3 s countdown, then "loading rabbit_hole (<mode>)" centred during the whole freeze, then the spawn screen with the box for about a second more. Wrong: a freeze with no box, the box only after the freeze. (b) Same with a passed `/vote skatepark ctf` and one joiner: both screens show the box during their freeze, the host's naming "(ctf)". (c) Local play (`./play`, PLAY LOCAL), `/force map skatepark`: the box during the freeze (no countdown in local play). Over-corrected: a box on `/force restart` or `/force mode`; a box that stays up.

## Sequencing

1. `map_load_notice.hpp`: `SessionMapLoad`, `stepSessionMapLoad`. Builds alone.
2. `session_datums.hpp`: `map_loading` field and the BUILD dep on `:map_load_notice`; `session_view.hpp/.cpp`: `setMapLoading`. Additive; builds alone.
3. `host_session.cpp` and `local_session.cpp`: set, publish, clear around a `ChangeMapCommand`.
4. `main.cpp`: `stepSessionMapLoad` and the box text's mode.

Files disjoint from `PLAN-melee-crosshair`, `PLAN-boom-blaster-push`, `PLAN-buckler-capsule-shell`, `PLAN-melee-line-of-sight`; step 2 rebuilds 92 targets, so the orchestrator avoids running it beside another plan's long build.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; no real precondition.
- [x] No numbers beyond the existing hold.
- [x] Every "Current state" claim cited from code at `ca9018e`.
- [x] No geometric premise; derived data none.
- [x] P-SHELL-07 free (last P-SHELL-06); ISSUE 26-10-21-13 exists and is untouched.
- [x] New edge `session_datums -> map_load_notice` inside `//src/unbound/shell`; no cycle (`map_load_notice` has no deps).
- [x] Blast radius filled; the shared header edit is step 2 of its own.
- [x] No sim change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.

Not established: that the host's main thread really keeps presenting frames during the host thread's load (it runs on its own thread and reads the latest published view; no measurement made). P-SHELL-07 (a) confirms it.
