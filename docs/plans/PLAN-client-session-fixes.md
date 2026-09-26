# PLAN-client-session-fixes: joiners keep their arm item, the mouse follows the screen, Esc closes the loadout screen

Status: ready
High pair: no
Backlog source: docs/backlog/NEXT--0--misc-findings-housekeeping.md
Concept sources: csvs/unbound - loadout.csv row "arm-slot,all armors; usually grenades (# carried varies on armor), or deployables but also unique choices for replacing the arm are available"; csvs/unbound - gameplay.csv row "spawn-where-you-want,after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog lines, quoted:

> * loadout menu (N) shall be closable/exitable with Esc, too.
> * BUGs from real 2 player network over internet:
>   * joiner cannot change arm-slot weapons, always has default bouncy explosives
>   * mouse lost after map change on map selection (did also happen locally at some point)

## Precondition: runs after PLAN-client-actions

Client-actions rewrites `app/session.cpp` and parts of `app/main.cpp` input handling, and moves `PlayerState::weapons` into `loadout.weapons`. **Step 0:** on that `main`, re-read `app/session.hpp` (`RespawnRequest`), the client thread's spawn-request block in `app/session.cpp` (today ~2338–2357), `app/main.cpp` `confirm_respawn` (~1210), `apply_mouse_mode` and its call sites, and the Escape/N handling in the SDL event loop (~1640–1692). Map names and record any mapping in the first commit message.

## Goal

Three client-side bugs from the first internet playtest:
- **Arm item:** a joiner always spawned with the default bouncy explosive arm, because its spawn request rebuilt the loadout from a spawned state whose arm slot had already been cleared.
- **Mouse:** after a server map change the cursor stayed captured on the map screen, because that transition never re-evaluated the mouse mode. The fix makes the mouse mode a function of the screen state, re-evaluated every frame, so no transition can forget it.
- **Esc:** the loadout screen closes with Esc like every other modal.

## Scope

- In:
  1. `RespawnRequest` carries the picked `Loadout`, and the client's `SpawnRequestData` is built from it by a pure `spawnRequestFor`.
  2. Relative mouse mode is decided by a pure `wantsRelativeMouse` over the screen state and applied once per frame, only on change. Every `apply_mouse_mode()` call is removed.
  3. Escape closes the loadout screen (unless a combo popup is open, which Escape closes first), and never opens the settings menu in the same press. Window title "Loadouts (N or Esc to close)".
- Out: server-side loadout validation (unchanged), the listen host's own spawn path (already correct), any other key binding, KEYS.md (the orchestrator updates it: Escape now also closes the loadout screen).

## Current state

- `app/main.cpp` ~1222: `respawn.initial_state = makeSpawnState(map, x, y, pending_loadout, hold)`. `makeSpawnStateOnSurface` (`app/session.cpp` ~388) sets `arm_weapon = armWeapon(loadout)` and then **clears `weapons[k_arm]` to `k_none`** unless the arm fires a weapon (`ArmItem::k_weapon`).
- `app/session.cpp` ~2342: the client builds `request.loadout = Loadout{respawn.initial_state.suit_type, respawn.initial_state.weapons}`. For a grenade, grapple or protector arm the arm slot is therefore `k_none`. The host's `validateLoadout` accepts it and its spawn factory's `armWeapon(loadout)` falls back to `weapon::k_default_arm_throw` (bouncy explosive). **Root cause of "joiner always has default bouncy explosives".** The local and listen-host paths use `initial_state` directly and are correct.
- `app/main.cpp` ~1034 `apply_mouse_mode`: `want_relative = !config_menu.open && !loadout_screen.open && !chat_input_open && !keyPickerOpen && !tutorial_shell.dialogOpen() && app_mode == k_playing && (fly_active || view_mode != k_side || spectate.following)`. It is called at about 30 transition sites. The server-map-change branch (~1478–1484: `app_mode = k_birds_eye_select_spawn` on `map_changed`) and the connect branch (~1474) do not call it. **Root cause of "mouse lost after map change".**
- `app/main.cpp` ~1655–1692: Escape closes the map screen in two cases, then `bind_open_menu` (default Escape) toggles the settings menu unless the loadout screen is open. N (`bind_loadout_screen`) toggles the loadout screen, and closing calls `apply_mouse_mode()`. While the loadout screen is open, Escape currently does nothing.

## Design

### 1. Arm item on the wire

`RespawnRequest` gains `Loadout loadout`. `confirm_respawn` sets it to `pending_loadout`. New pure `spawnRequestFor(RespawnRequest const&, bool clamped) -> SpawnRequestData` in `app/session.hpp` builds exactly what the client thread builds today, but with `loadout = respawn.loadout`. The client thread calls it. No wire change: `SpawnRequestData` already carries all slots, including the arm.

### 2. Mouse mode as state

New header `app/mouse_mode.hpp` (in the `app` library that holds `session_view`/`hud_state`, or a new `cc_library` `mouse_mode` in `//src/unbound/app`), pure:

```
struct MouseOwners { bool config_menu_open, loadout_screen_open, chat_open, key_picker_open,
                     tutorial_dialog_open, fly_active, spectate_following; AppMode app_mode;
                     ViewMode view_mode; };
```

`main.cpp` keeps `std::optional<bool> applied_relative_mouse`. Once per frame, after the SDL event loop and before the first `SDL_GetRelativeMouseState(&dx, &dy)` read (today ~2069), it computes `wantsRelativeMouse(owners)`. When the value differs from `applied_relative_mouse`, it calls `SDL_SetWindowRelativeMouseMode(window, want)` and then `SDL_GetRelativeMouseState(nullptr, nullptr)` (the drain), and stores the value. The `apply_mouse_mode` lambda and every call to it are deleted. The render-backend hot swap (a new window or renderer) resets `applied_relative_mouse` to `nullopt`, so the next frame re-applies.

### 3. Escape on the loadout screen

In the SDL event loop, before the map-screen Escape branch: if the key picker is not open, the loadout screen is open, the event is an Escape key-down, and no ImGui popup was open in the previous frame (`ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)`, evaluated there), close the loadout screen exactly as N closes it (`loadout_screen.open = false`, working copy kept as N keeps it) and `continue` (the settings toggle never sees this press). With a popup open, the press is left to ImGui (it closes the popup) and also `continue`s.

### Public API sketch

```cpp
// app/session.hpp
struct RespawnRequest {
    std::uint64_t request_id = 0;
    PlayerState initial_state;
    /// The loadout the player picked for this spawn, unmodified: the arm slot holds the arm's
    /// weapon whatever the arm item (unlike `initial_state`, whose arm slot is cleared unless the
    /// arm fires a weapon). What a joiner sends the server.
    Loadout loadout;
    Slice slice;
    Vec3d direction{1.0, 0.0, 0.0};
    bool reserve_only = false;
};

/// \brief The k_spawn_request a joining client sends for `respawn`: `loadout = respawn.loadout`,
///   `x_mm` = the initial state's x (rounded to mm), `y_mm` = 0 when `clamped` else the initial
///   state's y, `dir_x_milli`/`dir_y_milli` = `round(direction * 1000)`, `reserve_only` copied.
/// \detail The arm slot of the result is the picked arm weapon for every arm item (grenade,
///   grapple, protector, weapon), so the server's `armWeapon(loadout)` is the player's choice.
///   Pure.
[[nodiscard]] SpawnRequestData spawnRequestFor(RespawnRequest const& respawn, bool clamped);

// app/mouse_mode.hpp
/// \brief Who may own the mouse this frame (see wantsRelativeMouse).
struct MouseOwners {
    bool config_menu_open = false;
    bool loadout_screen_open = false;
    bool chat_open = false;
    bool key_picker_open = false;
    bool tutorial_dialog_open = false;
    bool fly_active = false;
    bool spectate_following = false;
    AppMode app_mode = AppMode::k_playing;
    ViewMode view_mode = ViewMode::k_side;
};
/// \brief Whether SDL relative mouse mode should be on: every modal (settings, loadout, chat,
///   key picker, tutorial dialog) releases the mouse; outside `k_playing` (map/spawn screen,
///   connecting, ...) it is released; while playing it is captured by the fly camera, a
///   mouselook view (`view_mode != k_side`) or a spectator's follow camera, and released
///   otherwise. Pure.
[[nodiscard]] bool wantsRelativeMouse(MouseOwners const& owners);
```

## Acceptance criteria

1. A joiner who picks any legal arm weapon (each arm throwable, the grapple, the protector where the suit allows it, the railgun, a sidearm) spawns on the host with that arm weapon (the host's agent `arm_weapon`, post-client-actions name).
2. `spawnRequestFor` and `wantsRelativeMouse` behave per their Doxygen.
3. `apply_mouse_mode` no longer exists; `SDL_SetWindowRelativeMouseMode` is called from exactly one place in `main.cpp` (grep).
4. After a server map change, a joiner's cursor is visible and usable on the spawn screen; after spawning into a mouselook view it is captured again.
5. Escape closes the open loadout screen without opening the settings menu; Escape with a combo list open closes only the list; Escape with the loadout screen closed behaves as before.
6. `bazel test //...` green after each step.

## Test contract

Names the tester may use: `spawnRequestFor`, `RespawnRequest`, `wantsRelativeMouse`, `MouseOwners`, `makeSpawnState`, `armWeapon`, `validateLoadout`, the arm predicates in `unbound/common/weapon/weapons.hpp`, `fitsArmSlot`.

- `spawnRequestFor`: for every weapon `w` with `fitsArmSlot(w)` and a suit where a loadout with `w` in the arm slot passes `validateLoadout` (build the loadout from the default loadout with the arm slot replaced), with `initial_state = makeSpawnState(...)` of that loadout: `result.loadout == respawn.loadout` and `armWeapon(result.loadout) == w`. `clamped` true → `y_mm == 0`; false → the state's y. Direction `(0.6, 0.8)` → `(600, 800)`, `(−1, 0)` → `(−1000, 0)`. `reserve_only` copied both ways.
- `wantsRelativeMouse`: from the all-false playing state in `k_side` (false); each modal flag alone set with an otherwise capturing state (`view_mode = k_third`) → false; each non-playing `AppMode` with a capturing state → false; playing with `k_third`, with `k_first`, with `fly_active` in `k_side`, with `spectate_following` in `k_side` → true.
- Smoke: a `GameHost` with one joiner (the net test utilities) whose spawn request is `spawnRequestFor` of a respawn with a grapple arm: after the host processes it, the joiner's agent on the host has the grapple as arm weapon and `ArmItem::k_grapple`. Repeat for a non-default arm throwable.
- Do not test: SDL calls, ImGui popup state, the event loop.

## Playtest steps

1. Two machines (or `--host` plus `--connect 127.0.0.1`). The joiner picks a loadout with a sticky shock grenade, then one with the grapple, then the protector (medium or heavy). Correct: each spawn has that arm (arm row, throw). Wrong: bouncy explosive every time.
2. Host changes the map from chat (`/map <name>`). The joiner lands on the spawn screen with a visible cursor that can pick a spawn; after spawning in third person the mouse looks around again. Repeat locally.
3. Press N, open a weapon combo, press Esc (the list closes), press Esc again (the screen closes; no settings menu). Press Esc once more: the settings menu opens.

## Sequencing

1. `RespawnRequest::loadout`, `spawnRequestFor`, the client thread using it, and tests.
2. `mouse_mode.hpp` with `wantsRelativeMouse` and tests (no caller).
3. `main.cpp`: per-frame reconciliation; delete `apply_mouse_mode` and its calls.
4. Escape on the loadout screen and the window title.

Each step builds alone. Parallel-safe with every sim, HUD and tracer plan. Not parallel with PLAN-loadout-weapon-cards step 4 (both touch the loadout screen title and window, `loadout_screen.cpp`) or PLAN-server-view-policy (both touch `main.cpp` view handling).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
