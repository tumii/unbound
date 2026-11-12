# PLAN-map-load-box: a "loading <map> (<mode>)" box whenever the client loads a session map

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-11.md ("no message before map change / after successful vote … the client should show a "switching map to MAPNAME (MODENAME)""). Developer question in the planning session: "shouldn't we get it cheap by adding a general 'loading into map' screen?" Answer: yes, on the client alone; this plan.
Concept sources: none (no guidance row on map changes or loading).
Owner of the plan: planner + developer.

Part 3 of 3 (parts 1 and 2: `PLAN-map-switch-hold`, `PLAN-map-switch-panel`). Independent of both: it needs nothing from the host and also covers local play and the first join.

## Goal

Whenever the client swaps its map for the one the session announces, the player sees a centred box "loading <map> (<mode>)" from the frame before the blocking load until one second after it.
A map change, a vote, a `/force map` in local play and a join onto a server with another map all explain themselves, on any host version.

## Scope

- In:
  - A pure state machine that defers the existing synchronous map load by one presented frame and keeps the box up for a hold afterwards.
  - The box's text from the session's map name and the view's mode.
  - Drawing it (ImGui) and wiring it in `main.cpp`'s existing reload block.
- Out:
  - Asynchronous loading, a progress bar, a full-screen backdrop.
  - Any server, net or session change. Replays (the reload block already skips `replay_mode`).
  - The load-failure path (today it retries every frame and prints; unchanged, ISSUE 26-10-21-13 stays open).

## Current state

Read at `a52f466`.

- `app/main.cpp` 1209 to 1240: each frame, when `!replay_mode && !announced.map_name.empty() && announced.map_name != current_map_name` (`announced = view->session`), the frame loads the map synchronously (`loadMap`, renderer reset and rebuild, overview terrain), sets `current_map_name`, `map_changed = true`. A throw is caught and printed; the next frame tries again.
- `current_map_name` starts as the config's map (line 582), so a join onto another map takes the same path as a map change. The session's `map_name` has the form `maps/<stem>.fpsmap` (`server/game_host.cpp` 643 to 646).
- `app/main.cpp` 1445 to 1451: after `renderer->beginFrame()`, `drawConnectingBox(...)` is submitted while `app_mode == k_connecting` or a join was refused. `app/shell_panels.hpp:78` declares it ("the centred auto-sized connecting box"); its text comes from the pure leaf `shell/connect_progress.hpp`.
- `MatchViewState::mode` (`render/session_types.hpp`) is the mode the view knows; `modeName(ModeKind)` is in `unbound/game/game_mode.hpp:44`.
- `shell/funnel.cpp` `followSessionMap` opens the spawn screen on `map_changed`; unchanged.
- STATUS "Config, front end" and "HUD, menus, UI" describe the shell; `main.cpp` is "minimal orchestration by intent" (MAP), so the logic goes into a leaf.

## Design

- New leaf `src/unbound/shell/map_load_notice.hpp` (header-only, target `//src/unbound/shell:map_load_notice`, standard library only, no SDL, no ImGui: assertion 14 holds): the text helpers and the state machine.
- `app/shell_panels.{hpp,cpp}`: `drawMapLoadBox`, built like `drawConnectingBox` (centred, auto-sized, no input).
- `app/main.cpp`: the reload block asks the state machine; the load runs only when it says so; the box is submitted after `renderer->beginFrame()`; while the box is drawn the connecting box is not (a refusal box still is).
- New edge `app:shell_panels` and `app:main` -> `shell:map_load_notice` (app already depends on shell).
- Number: `k_map_load_box_hold_ns = 1'000'000'000` (engineering: long enough to read two words after a load that takes one frame), in the leaf.

Why one deferred frame is enough: the box is submitted in frame N, `drawFrame` presents it at the end of frame N, and the blocking load runs at the top of frame N + 1, so the presented picture during the load carries the box.

### Public API sketch

```cpp
// shell/map_load_notice.hpp
namespace unbound::shell {

/// \brief Wall time the box stays up after the load, ns (engineering).
inline constexpr std::int64_t k_map_load_box_hold_ns = 1'000'000'000;

/// \brief The map's short name from a session map name: the text after the last '/', without a
///   trailing ".fpsmap". "maps/drop.fpsmap" gives "drop"; "drop" gives "drop"; "" gives "".
[[nodiscard]] std::string mapStemOf(std::string_view map_name);

/// \brief The box's line: "loading <stem> (<mode>)" with stem = mapStemOf(map_name); with an
///   empty `mode_name` exactly "loading <stem>".
[[nodiscard]] std::string mapLoadText(std::string_view map_name, std::string_view mode_name);

/// \brief The box's state between frames. Default: nothing pending, nothing shown.
struct MapLoadState {
    std::string pending;                       ///< the announced name a load is owed for, or empty
    bool box_presented = false;                ///< the box was submitted in an earlier frame
    std::optional<std::int64_t> loaded_at_ns;  ///< when the last load finished
    std::string shown;                         ///< the map name the box names
};

/// \brief What one frame does.
struct MapLoadFrame {
    bool load_now = false;  ///< run the blocking load of `announced` in this frame
    bool draw_box = false;  ///< submit the box this frame, naming MapLoadState::shown
};

/// \brief One frame's decision, called once per frame before the load.
/// \detail `announced` is the session's map name, `current` the loaded one.
///   - `announced` empty or equal to `current`: pending and box_presented clear; nothing is
///     loaded; the box is drawn exactly while loaded_at_ns is set and now_ns - *loaded_at_ns <
///     k_map_load_box_hold_ns (at the hold it is gone and loaded_at_ns clears).
///   - `announced` differs from `current` and from `pending` (a new announcement, also one
///     replacing an earlier pending name): pending = shown = announced, box_presented = false,
///     loaded_at_ns clears; the box is drawn, nothing is loaded this frame.
///   - `announced` differs from `current` and equals `pending`: with box_presented false the
///     box is drawn and nothing is loaded; with box_presented true both load_now and draw_box
///     are set.
///   stepMapLoad never sets box_presented: the caller does, through markMapLoadBoxPresented, in
///   every frame that really submitted the box. So a load always follows at least one frame
///   that showed the box.
[[nodiscard]] MapLoadFrame stepMapLoad(MapLoadState& state, std::string_view announced,
                                       std::string_view current, std::int64_t now_ns);

/// \brief The box was submitted this frame: box_presented becomes true when a load is pending.
void markMapLoadBoxPresented(MapLoadState& state);

/// \brief The load of state.pending finished at `now_ns`: pending and box_presented clear,
///   loaded_at_ns = now_ns; `shown` stays, so the box keeps naming the map during the hold.
void noteMapLoaded(MapLoadState& state, std::int64_t now_ns);

}  // namespace unbound::shell
```

```cpp
// app/shell_panels.hpp

/// \brief Submits the centred auto-sized map load box with the single line `text`, placed and
///   styled as drawConnectingBox, taking no input.
/// \pre An ImGui frame is open; window_width > 0 && window_height > 0.
void drawMapLoadBox(std::string const& text, int window_width, int window_height);
```

`main.cpp`: one `shell::MapLoadState`; in the reload block `MapLoadFrame const f = stepMapLoad(state, replay_mode ? "" : announced.map_name, current_map_name, now_ns)`; the existing `try` body runs only when `f.load_now`, and calls `noteMapLoaded` after `map_changed = true`; a caught throw changes nothing in the state (the next frame loads again, as today). After `renderer->beginFrame()`: when `f.draw_box`, `drawMapLoadBox(mapLoadText(state.shown, modeName(view->match.mode)), ui_w, ui_h)` and `markMapLoadBoxPresented(state)`; the connecting box is submitted only when `!f.draw_box` or a refusal is set.

### Blast radius

- New leaf: no dependents yet. `//src/unbound/app:shell_panels`: 13 dependents. `main.cpp` is a binary source.
- 6 changed or added files (`shell/map_load_notice.hpp`, `shell/BUILD.bazel`, `app/shell_panels.{hpp,cpp}`, `app/main.cpp`, `app/BUILD.bazel`), 2 modules, about 50 coder turns.

### Derived data

None. `scripts/dependency_rules.txt` already allows app -> shell; no rule change.

## Acceptance criteria

1. `stepMapLoad` never returns `load_now` in a frame unless `markMapLoadBoxPresented` was called for the same pending name in an earlier frame.
2. With `announced == current` and no finished load, both flags are false in every frame.
3. After `noteMapLoaded(state, t)`, `draw_box` is true for `now_ns` in `[t, t + k_map_load_box_hold_ns)` and false from `t + k_map_load_box_hold_ns` on, with `load_now` false throughout.
4. A new announcement during the hold or while another name is pending restarts the sequence for the new name (box first, load after a presented frame).
5. `mapLoadText("maps/drop.fpsmap", "duel") == "loading drop (duel)"`; with an empty mode it is `"loading drop"`.
6. `main.cpp` loads a session map only inside `if (f.load_now)`; `grep -n "loadMap(new_path)" src/unbound/app/main.cpp` shows the one call inside that branch.
7. At 1280x720 and 1920x1080 the box is centred and fully on screen for the longest shipped map stem with the longest mode name (P-SHELL-06 shows it).

## Test contract

- `mapStemOf`: with and without directory, with and without `.fpsmap`, several slashes, empty, a name that is only `.fpsmap` (gives "").
- `mapLoadText`: with and without mode; the stem relation to `mapStemOf`.
- `stepMapLoad` / `markMapLoadBoxPresented` / `noteMapLoaded`: the sequences "no change", "change, presented, load, hold, gone", "change but never presented (no load ever)", "change replaced before the load", "change during a hold", "replay (announced empty)". Boundaries: `now_ns` one nanosecond before and exactly at the end of the hold.
- Smoke: a frame-by-frame script over the three functions reproducing criterion 1 for a join (current is the config map) and for a map change.

Do not test: the box's pixels, ImGui calls, the hold length as a literal, `main.cpp`.

## Playtest steps

- P-SHELL-06 (a) Local play on `drop`: `/force map skatepark`. Correct: "loading skatepark (<mode>)" appears centred, the picture freezes for the load with the box visible, the spawn screen of skatepark appears with the box still up for about a second, then the box goes. Wrong: no box, a box only after the freeze, a box that stays. (b) Join a host that runs another map than your config's: the same box naming the host's map instead of only "Connecting". (c) Hosted map vote with the hold of `PLAN-map-switch-hold` merged: countdown, then the box. Check 1280x720 and 1920x1080.

## Sequencing

1. `shell/map_load_notice.hpp` and its `cc_library` in `shell/BUILD.bazel` (no user yet; builds).
2. `app/shell_panels.{hpp,cpp}`: `drawMapLoadBox`; add the dep in `app/BUILD.bazel`.
3. `app/main.cpp` and its BUILD dep: the state, the gated load, the box, the connecting-box rule.

Each step builds. Parallel with every other open plan (no shared file with `PLAN-loadout-repick-held`, which edits `shell/death*` and `shell/funnel*` only).

## Out of scope / follow-ups

- A failed load shows nothing but the box of the announcement and retries every frame (ISSUE 26-10-21-13 and 26-09-30-42).
- Asynchronous map load, so the picture does not freeze.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] The one number has a source; the one-frame argument is stated and criterion 1 follows from the rule.
- [x] "Current state" cited from code read for this plan (SDL/ImGui behaviour relied on: none beyond "a submitted window is presented by this frame's drawFrame", as the connecting box already relies on).
- [x] No geometric premise; derived data listed (none).
- [x] P-SHELL-06 is free; issue IDs exist; no "with tests" in coder steps.
- [x] New edge app -> shell leaf is allowed; shell leaf has no SDL or ImGui.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
