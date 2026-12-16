# PLAN-cursor-confine: a visible cursor stays inside a fullscreen window

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-12-16.md ("On Spawn screen, the mouse escaped a full-screen window (leading to clicking on other desktop rather than to respawn)")
Concept sources: none (platform behaviour).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a multi-monitor desktop, a click meant for the spawn screen (or any menu) must land in the game. Decided with the developer: in `fullscreen` and `borderless` window modes the cursor is confined to the window while it has focus; `windowed` never confines; Alt-Tab and focus changes keep working.

## Scope

- In: `SDL_SetWindowMouseGrab` after every window-mode application, from one pure rule.
- Out: a config toggle (not wanted), cursor confinement in windowed mode, relative-mouse rules (`shell/mouse_mode.hpp` stays as is).

## Current state

- Outside `k_playing` (spawn screen, connecting) and with any modal open, `app::wantsRelativeMouse` (`shell/mouse_mode.hpp`) releases relative mode, so the cursor is a free system cursor that can leave the window onto another monitor. Nothing calls `SDL_SetWindowMouseGrab` (`grep -rn MouseGrab src` is empty).
- Every window-mode change goes through `app::applyWindowMode` (`app/window_mode_apply.{hpp,cpp}`): at startup (`app/main.cpp` about line 896) and on F11 / Alt+Enter / a menu edit (about lines 1478 and 1495, the fallback). It reports the applied mode through `applied`.
- SDL 3.4.14 (vendored `+http_archive+sdl3_src`, `src/video/SDL_video.c` `SDL_UpdateWindowGrab`): the grab is effective only while the window has `SDL_WINDOW_INPUT_FOCUS`; on focus loss it is released and on focus return re-applied. So Alt-Tab and clicking another monitor's window through the task switcher keep working.

## Design

Module `//src/unbound/app:window_mode_apply` only.

- New pure rule in `app/window_mode_apply.hpp`: `constexpr bool confinesCursor(WindowMode mode)`: true for `k_fullscreen` and `k_borderless`, false for `k_windowed`.
- `applyWindowMode` ends every path (success and the windowed fallback) with `SDL_SetWindowMouseGrab(window, confinesCursor(applied mode))`. A failure of that call prints `[window] cursor confinement failed: <SDL_GetError()>` once and is otherwise ignored.

### Public API sketch

```cpp
/// \brief Whether a window in `mode` keeps the cursor inside it while focused: true for
///   k_fullscreen and k_borderless, false for k_windowed. Pure, constexpr.
[[nodiscard]] constexpr bool confinesCursor(WindowMode mode);

/// applyWindowMode \detail addition: after the mode is applied (or the windowed fallback), the
///   window's mouse grab is set to confinesCursor(the mode reported through `applied`); SDL
///   holds the grab only while the window has input focus.
```

### Blast radius

`//src/unbound/app:window_mode_apply`: 10 dependents. Changed files: window_mode_apply.hpp, window_mode_apply.cpp. About 10 coder turns.

### Derived data

None.

## Acceptance criteria

- `confinesCursor` is true for fullscreen and borderless, false for windowed.
- `window_mode_apply.cpp` calls `SDL_SetWindowMouseGrab` on every return path of `applyWindowMode` with `confinesCursor` of the applied mode.

## Test contract

- `confinesCursor`: each of the three enumerators.
- Do not test: SDL's grab (no display in tests).

## Playtest steps

- P-WIN-19 Cursor stays on the game's monitor (two monitors, the game on one; `./play --host`, `window_mode = borderless`, then `fullscreen`, then `windowed`). Die and on the spawn screen move the cursor hard toward the other monitor and click. Correct (borderless, fullscreen): the cursor stops at the screen edge and the click lands on the map. Alt-Tab to another program: the cursor moves freely onto the other monitor; back in the game it is confined again. Correct (windowed): the cursor leaves the window. Wrong: the cursor reaches the other monitor in borderless or fullscreen, or stays trapped after Alt-Tab.

Supersedes: none.

## Sequencing

1. `window_mode_apply.hpp`: `confinesCursor` and the Doxygen; `window_mode_apply.cpp`: the grab call. Build `//src/unbound/app/...`.

Disjoint files from every other plan of this backlog; it can run in parallel with all of them.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete.
- [x] No numbers.
- [x] SDL behaviour cited from the vendored source.
- [x] No geometric premise.
- [x] Playtest only real multi-monitor hardware.
- [x] P-WIN-19 free.
- [x] No new edge.
- [x] Blast radius.
- [x] Simulation untouched.
- [x] Criteria cover the scope; open questions empty.
