# PLAN-spectator-speed-hud-keys: Q/E/X/Z replay speed and R to hide the HUD while spectating

Status: ready
Pair: low
Backlog source: docs/backlog/improve-recordings.md bullet 4, sub-items "replay speed: q: slower, e: faster, x: pause, z: 100%" and "r: remove hud, reenable hud (for cinematic shots/moments)". Its other sub-items are `PLAN-spectator-free-fly-keys.md`, or were dropped by the developer.
Depends on:
- `PLAN-clean-capture-frames.md` merged first: its rule that an empty HUD layout gives a clean picture is what R uses.
- `PLAN-spectator-pov-hud.md` merged first: same functions in `shell/frame_assembly.*`.
Concept sources: guidance/unbound - spectating.csv row `watched how?,"external demo player ... convenient (including fast forward, rewind etc.)"`. No deviation or under-playtest file touches it.

Developer decisions (this session):
- While spectating, the spectator keys may share keys with melee, reload and the voice grid ("you will not melee or vgs as spectator, so it is fine to double bind here").
- Q and E step by the same 5 % as Keypad -/+.
- Dropped from the draft: "mouse left click: next target, shift left click: last target" and "mouse right click: switch perspective". RMB stays the hold-to-look button.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Replay viewers and watchers drive the playback speed with keys under the left hand: Q slower, E faster, X pause, Z back to 100 %. R hides and shows the whole HUD for a clean, cinematic view. Spectating becomes usable from WASD position, which TARGET's spectator and e-sport goal and the advent video work need.

## Scope

- In:
  - Six new rebindable input bindings: `bind_spec_slower` (Q), `bind_spec_faster` (E), `bind_spec_pause` (X), `bind_spec_speed_reset` (Z), `bind_spec_hud` (R) and `bind_spec_fly_boost` (Left Alt). The last is declared here so the config files change once; only `PLAN-spectator-free-fly-keys.md` reads it.
  - Q, E, X and Z act wherever the keypad speed keys act as playback keys: routing's `k_playback` stage, in a replay or during a live rewind.
  - R toggles a hidden HUD while spectating (not in debug spectate).
    - A hidden HUD draws an empty layout, so `PLAN-clean-capture-frames`' clean-picture rule drops the match HUD and the world-anchored marks.
    - It also hides the follow announcement and the build stamp.
    - It resets when the spectator HUD ends.
- Out:
  - Free-fly keys, the move key that leaves the follow, and C back to the target: `PLAN-spectator-free-fly-keys.md`.
  - The kill-cam's key sets are unchanged: the kill-cam stage classifies Q, E, X, Z and R as it does today.
  - No change to the keypad speed keys.
  - A ladder of speeds: the developer chose 5 % steps.

## Current state

- **Bindings.** `src/unbound/config/game_config.hpp:585-590` declares `Binding bind_spec_top_view{"Keypad 0", ""}` … `bind_spec_next{"F7", ""}` (`//src/unbound/config:config`, 116 dependents).
  - `game_config_fields.cpp:748-753` holds their descriptor rows (`{"bind_spec_next", ConfigSection::k_input, BindingField{&GameConfig::bind_spec_next}}`).
  - `configs/default.input.cfg:91-100` lists them. `config/default_config_files_test` pins that every descriptor key is in `default.input.cfg`.
  - There is no binding-conflict check (grep of `config/` and `app/binding*`).
  - Shipped defaults that the new keys share: `bind_melee = E, Mouse X2`, `bind_reload = R`, `bind_voice_bot_1 = Z`, `bind_voice_bot_2 = X`, `bind_trajectory_preview = Left Alt` (`configs/default.input.cfg`), and Q as voice-grid `top_1`.
- **Shell side of bindings.**
  - `src/unbound/shell/keys.hpp` `ShellBindings` (`//src/unbound/shell:keys`, 33 dependents): one `ResolvedKey` per shell binding, `spec_next` last of the spectator ones.
  - `src/unbound/app/binding_resolve.cpp:55-62`: `out.spec_next = resolveShellKey(config.bind_spec_next);` and its siblings.
- **Routing** (`shell/routing.cpp`; stage order in `routing.hpp:327-368`: … `k_killcam` … `k_replay_keys`, `k_time_scale`, `k_playback`, … `k_fly`, `k_spectator_keys`, `k_view_keys` …):
  - `k_playback` (`routing.cpp:444-466`) fires when `(session.replay_mode || context.live_playback) && !panels.settings_open && !in.imgui.want_text_input && fresh_down`. It maps `time_faster/slower/reset/pause` to `PlaybackKey{PlaybackKeyKind::k_faster/k_slower/k_reset/k_toggle_pause, shift}`.
  - `context.live_playback = !replay_mode && view.replay_playback.active && view.replay_playback.live` (`shell.cpp:307-308`).
  - `k_spectator_keys` (`routing.cpp:523-548`) fires when `no_panel && !state.chat_input_open && (context.spectating || context.debug_spectate) && in.supports_mouselook && playing && fresh_down`, adding `SpectatorKey{SpectatorCommand{kind, shift}}`.
  - `ShellCommand` is the variant in `routing.hpp:232`.
  - The kill-cam stage comes before both and classifies every key through `app::classifyKillCamInput`.
- **Speed and the camera track.** A playback request of kind `k_faster/k_slower/k_reset/k_set_speed` releases a `--camera-track` (`shell.cpp:807-813`). A `PlaybackKey` reaches `ShellRequests::playback` as `PlaybackCommandKind` through the existing path.
- **Frame assembly** (`shell/frame_assembly.hpp/.cpp`, 12 dependents), as `PLAN-spectator-pov-hud` leaves it:
  - `AssemblyState{spectator_hud_active, follow_hud_active, …}`;
  - `activeHudLayout` gives the spectator layout iff `spectator_hud_active && !follow_hud_active`;
  - `assembleFrame` sets `hud.layout`, `hud.spectator_layout`, `hud.spectator_rows` and `hud.follow_announcement`.
- **Clean picture** (after `PLAN-clean-capture-frames`): a non-null `HudState::layout` with no enabled element makes both renderers skip the match HUD (`drawMatchHud`) and the world-anchored marks.
  - The chat overlay is drawn by `main.cpp:1922-1950` only when the layout has a chat element (`chat_element != nullptr`).
  - `drawHudLayout` still draws the follow announcement and the build stamp (`render/hud.cpp:2898-2903`).
  - `main.cpp:2228-2238` drops the build stamp and the follow announcement when `capture_mode`.
- **Issues.** ISSUE 26-09-30-30 (Left/Right double use) is closed by `PLAN-spectator-free-fly-keys`, not here.

## Design

### Bindings

`GameConfig` gains, right after `bind_spec_next`:

```cpp
Binding bind_spec_slower{"Q", ""};
Binding bind_spec_faster{"E", ""};
Binding bind_spec_pause{"X", ""};
Binding bind_spec_speed_reset{"Z", ""};
Binding bind_spec_hud{"R", ""};
Binding bind_spec_fly_boost{"Left Alt", ""};
```

- Each gets a descriptor row after `bind_spec_next` in `game_config_fields.cpp` (`ConfigSection::k_input`, `BindingField`) and a line after `bind_spec_next` in `configs/default.input.cfg` (`bind_spec_slower = Q`, …, `bind_spec_fly_boost = Left Alt`).
- `configs/tumi.input.cfg` and `tester.input.cfg` are not edited: a key they lack takes the schema default.
- `ShellBindings` gains `spec_slower`, `spec_faster`, `spec_pause`, `spec_speed_reset`, `spec_hud` and `spec_fly_boost`, resolved in `binding_resolve.cpp` like `spec_next`.

### Routing

- **`k_playback`:** also adds `bindings.spec_slower` → `PlaybackKeyKind::k_slower`, `spec_faster` → `k_faster`, `spec_pause` → `k_toggle_pause` and `spec_speed_reset` → `k_reset`, under the stage's existing condition. A key bound to both a time binding and a spec binding yields one command per match, as today for two bindings.
- **`k_spectator_keys`:** when `context.spectating && !context.debug_spectate` and the key matches `bindings.spec_hud`, the stage adds `ToggleSpectatorHud{}`, a new empty `ShellCommand` alternative declared next to `ToggleView`.
  - It is added in the same commands vector as the spectator keys, so a key bound to both yields both.
  - It is not a `SpectatorKey`, so it does not release a camera track.
- **`stepShell`:** performs `ToggleSpectatorHud` by flipping `AssemblyState::hud_hidden`.

### Hidden HUD

- `AssemblyState` gains `bool hud_hidden = false;`. `beginAssemblyFrame` sets it to false whenever `spectator_hud_active` is false after its own update, so leaving spectating, the replay or the kill-cam shows the HUD again next time.
- `activeHudLayout` returns an empty `render::HudLayout` (a function-local `static render::HudLayout const`) when `hud_hidden && spectator_hud_active`. Otherwise it applies the rule of `PLAN-spectator-pov-hud`. `updateHudPointer` hit-tests that empty layout, so no press acts.
- `assembleFrame`, when `hud_hidden && spectator_hud_active`:
  - `hud.layout` is that empty layout and `hud.spectator_layout` is false;
  - `spectator_rows` are cleared and `hud.spectator_rows` is null;
  - `hud.follow_announcement` is empty;
  - the new `FrameAssembly::hud_hidden` is true. It is false otherwise.
- `main.cpp:2229`: the `capture_mode` branch also runs when `out.frame.hud_hidden`, so no build stamp and no follow announcement are drawn.
- Everything else falls out of the empty layout: no elements, no chat overlay, no match HUD, no name plates, health bars, flag markers or knowledge markers.

No wire, format or sim change. KEYS.md impact (orchestrator): six rows in the "Rebindable" table next to the `bind_spec_*` rows, plus the note that while spectating they share keys with melee, reload, the voice grid and the trajectory preview on purpose.

### Public API sketch

`src/unbound/shell/keys.hpp`:

```cpp
struct ShellBindings {
    // ... unchanged ...
    ResolvedKey spec_next;
    ResolvedKey spec_slower;       ///< bind_spec_slower: playback 5 % slower
    ResolvedKey spec_faster;       ///< bind_spec_faster: playback 5 % faster
    ResolvedKey spec_pause;        ///< bind_spec_pause: pause / resume playback
    ResolvedKey spec_speed_reset;  ///< bind_spec_speed_reset: playback at 100 %, playing
    ResolvedKey spec_hud;          ///< bind_spec_hud: hide / show the spectator's HUD
    ResolvedKey spec_fly_boost;    ///< bind_spec_fly_boost: free-fly boost (PLAN-spectator-free-fly-keys)
    // ... loadout, voice_grid unchanged ...
};
```

`src/unbound/shell/routing.hpp`:

```cpp
/// \brief The spectator's HUD hide/show key (bind_spec_hud): flips AssemblyState::hud_hidden.
struct ToggleSpectatorHud {};
```

`routeEventStep`'s `\detail` bullets gain:
- k_playback: "… and spec_slower, spec_faster, spec_pause, spec_speed_reset as k_slower, k_faster, k_toggle_pause, k_reset".
- k_spectator_keys: "while context.spectating and not context.debug_spectate, a key matching spec_hud adds ToggleSpectatorHud (after the spectator commands of the same key)".

`src/unbound/shell/frame_assembly.hpp`:

```cpp
struct AssemblyState {
    // ... unchanged ...
    /// The spectator's HUD is hidden (bind_spec_hud); false again whenever the spectator HUD ends.
    bool hud_hidden = false;
};

struct FrameAssembly {
    // ... unchanged ...
    bool hud_hidden = false;  ///< this frame draws no HUD (hud_hidden while the spectator HUD is on)
};

/// \brief The HUD layout this frame draws: an empty layout while hud_hidden and
///   spectator_hud_active; else the spectator layout while spectator_hud_active and not
///   follow_hud_active; else the player layout.
[[nodiscard]] render::HudLayout const& activeHudLayout(AssemblyState const& state,
                                                       HotReloadState const& reload);
```

The `beginAssemblyFrame` `\detail` gains: "hud_hidden becomes false when spectator_hud_active is false." The `assembleFrame` `\detail` gains the hidden-HUD paragraph from Design.

### Blast radius

| Changed file | Target | Dependents | Edit |
|---|---|---|---|
| `config/game_config.hpp`, `game_config_fields.cpp`, `configs/default.input.cfg` | `//src/unbound/config:config` | 116 | six bindings; step 1, alone |
| `shell/keys.hpp` | `//src/unbound/shell:keys` | 33 | six fields; step 2 with the resolver |
| `app/binding_resolve.cpp` | `//src/unbound/app:binding_resolve` | 9 | six lines |
| `shell/routing.hpp/.cpp` | `//src/unbound/shell:routing` | 23 | one command type, two stage edits |
| `shell/shell.cpp` | `//src/unbound/shell:shell` | — | perform the command |
| `shell/frame_assembly.hpp/.cpp` | `//src/unbound/shell:frame_assembly` | 12 | flag, layout rule |
| `app/main.cpp` | `//src/unbound/app:main` | 6 | one condition |

- Size: 11 files across config, shell and app, about 60-90 coder turns.
- It touches three modules because a binding necessarily runs config → app resolver → shell. Each module edit is small, so the plan stays whole.
- No other open plan edits `routing.*`, `keys.hpp` or `binding_resolve.cpp`. `frame_assembly.*` is also edited by `PLAN-spectator-pov-hud` (merge that first).

### Derived data

`config/default_config_files_test` pins `default.input.cfg` against the descriptors. Both change in step 1. Nothing else is involved.

## Acceptance criteria

1. The six bindings exist with the listed defaults in `GameConfig`, the descriptor table and `default.input.cfg`. `config/default_config_files_test` passes.
2. In a replay or a live rewind, a fresh press of each of Q, E, X and Z (with default bindings) yields a `PlaybackKey` of kind `k_slower`, `k_faster`, `k_toggle_pause` and `k_reset` respectively. Outside both, the `k_playback` stage yields nothing for them.
3. While spectating (not debug spectate), a fresh R press yields `ToggleSpectatorHud`. In debug spectate, and while not spectating, the spectator stage yields no `ToggleSpectatorHud`.
4. After one `ToggleSpectatorHud`, with the spectator HUD on, `assembleFrame` yields:
   - a `hud.layout` with no elements;
   - `hud.spectator_rows == nullptr`;
   - no `hud.follow_announcement`;
   - `FrameAssembly::hud_hidden == true`.

   A second toggle restores the previous layout. Leaving the spectator HUD resets `hud_hidden`.
5. With the HUD hidden, a press issues no playback command and asks to follow nobody.
6. `main.cpp` draws no build stamp or follow announcement while `out.frame.hud_hidden` (the code reads it in the same branch as `capture_mode`).
7. `tools/run_tests.sh`, `unused_deps` and `dependency-graph` are green.

## Test contract

`routeEventStep` (through the existing routing test fixture):
- **Q/E/X/Z in playback.** A fresh key-down of each, with `session.replay_mode` set, yields exactly one `PlaybackKey` of the mapped kind. Shift sets `shift`.
- **Live rewind.** The same with `live_playback` set and `replay_mode` false.
- **No playback.** With neither set, Q yields no `PlaybackKey`.
- **Gates.** A repeat (not fresh) press, a press while settings are open, and a press while `imgui.want_text_input`: no command (the stage's existing gates).
- **R.** R with `spectating` set yields `ToggleSpectatorHud`. R with `debug_spectate` set and `spectating` false yields no `ToggleSpectatorHud`. R while the chat field is open yields nothing.
- **Rebinding.** Rebind `spec_hud` to another key: R yields nothing, and that key yields the command.

`assembleFrame` / `activeHudLayout` / `beginAssemblyFrame`:
- **Hidden.** `hud_hidden` set with the spectator HUD on: empty layout, null rows, no follow announcement, `out.hud_hidden` true.
- **Hidden flag without the spectator HUD.** `hud_hidden` set with the spectator HUD off: the player layout and `out.hud_hidden` false. After that `beginAssemblyFrame`, `hud_hidden` is false.
- **Hidden in a follow.** `hud_hidden` set during a first-person follow (`PLAN-spectator-pov-hud`'s follow HUD): still the empty layout.
- **Pointer.** A press on a spot that hits a player row in the spectator layout does nothing while hidden.

`resolveShellBindings` (`binding_resolve`): each new field resolves its config binding's key names to codes, as for `spec_next`. Do not pin the default letters beyond what `default_config_files_test` already checks.

Smoke: in the shell smoke or routing test, run a replay session for three frames:
1. R hides the HUD (empty layout).
2. Q issues `k_slower`.
3. R shows the HUD again.

## Playtest steps

P-REP-37 (spectator speed and HUD keys). `./play --replay replays/20261202-211148-ubd_drop-client-low.ubreplay`:
1. In free fly or freelook (the spectator layout shows the speed dial), Q four times: the speed dial reads 80 %. E twice: 90 %. X pauses and X resumes. Z returns to 100 % and plays.
   - Wrong: Q or E move the camera or open the voice menu.
2. Follow a player (Keypad 3), then press R. Every HUD element, the spectating line, the score, the name plates, health bars and flag markers vanish, as does the build stamp. The world, trails and effects stay. R again brings everything back.
   - Over-corrected: R also hides trails or the world.
3. With the HUD hidden, F6 (free fly) and Keypad 0 (top view) keep it hidden. Quit the replay and start it again: the HUD is shown.
4. Join a live server as a spectator. R hides and shows the HUD. Q does nothing unless you rewind with Left.

## Sequencing

1. **Config.** `config/game_config.hpp` six members, `game_config_fields.cpp` six rows, `configs/default.input.cfg` six lines. Commit alone (116 dependents).
2. **Shell bindings.** `shell/keys.hpp` six fields and `app/binding_resolve.cpp` six lines. Commit.
3. **Routing.** `shell/routing.hpp` `ToggleSpectatorHud` added to the `ShellCommand` variant, the two stage edits in `routing.cpp`, and `shell.cpp` performing the command. Commit.
4. **Hidden HUD.** `shell/frame_assembly.hpp/.cpp` (`hud_hidden`, `FrameAssembly::hud_hidden`, `activeHudLayout`, `beginAssemblyFrame`, `assembleFrame`) and `app/main.cpp` (the build-stamp condition). Commit.

Steps 1-3 build without the two plans this depends on. Step 4 needs `PLAN-spectator-pov-hud` (same functions); the clean picture it produces needs `PLAN-clean-capture-frames`. `PLAN-spectator-free-fly-keys.md` comes after step 2 (it reads `spec_fly_boost`).

## Out of scope / follow-ups

- A capture flag or key that hides the build stamp outside spectating.
- A speed ladder for Q/E, if 5 % steps prove slow in use.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; no real preconditions.
- [x] Every number has a source: 5 % from `k_playback_speed_step_percent` through the existing command; defaults from the developer.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise.
- [x] P-REP-37 is free; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius is filled in; the 116-dependent edit is a step of its own; the three-module spread is explained.
- [x] Simulation invariants are untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions are empty.
