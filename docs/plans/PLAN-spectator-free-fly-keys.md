# PLAN-spectator-free-fly-keys: free fly on the player's move keys, a move key leaves the follow, C goes back

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-recordings.md bullet 4, sub-item "pressing a direction key (left, right forward, backwards, up/jump, down/ski) changes the camera to free moving from the current location, left click next then slerps into the just left target".
Depends on: `PLAN-spectator-speed-hud-keys.md` step 2 (it adds `ShellBindings::spec_fly_boost` and the four `spec_*` speed bindings this plan masks).
Concept sources: guidance/unbound - spectating.csv row `watched how?,"external demo player ... convenient (including fast forward, rewind etc.)"`. No deviation or under-playtest file touches it.

Developer decisions (this session):
- Free fly reads the player's movement bindings, plus a rebindable boost `bind_spec_fly_boost` (default Left Alt).
- C (`bind_toggle_view`) from free fly snaps back to the player just left. This replaces the draft's "left click … slerps", which the developer dropped together with the LMB target keys.
- Left and Right: while a replay or live rewind runs, a key bound to a playback command never drives free fly ("playback wins"). This closes ISSUE 26-09-30-30.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A spectator who follows a player leaves the follow just by starting to move: the camera flies free from where it is, on the same keys the player moves with. C puts them back on that player. Free fly no longer uses keys of its own: Space is no longer "up" for a player whose Space is ski, and Q, E and C are free for the speed keys and the view key. This makes watching and replay capture work direct, which TARGET's spectator goal needs.

## Scope

- In:
  - Free fly is driven by the player's action levels, plus boost from `bind_spec_fly_boost`:
    - forward and back from `k_move_forward` and `k_move_back`;
    - right and left from `k_move_right` and `k_move_left`;
    - up from `k_up`, `k_jump`, `k_up_jump` and `k_up_jump_jet`;
    - down from `k_down`, `k_ski` and `k_ski_down`.

    The hard-coded fly keys (W/S/D/A, Space or E up, C or Q down, Left Shift boost) are removed.
  - While the playback keys are live (routing's `k_playback` condition), every action bound to a currently held playback key is masked out of the fly levels.
  - A fly move while the spectator camera follows an agent, flies to one, or shows the top view switches it to free fly from its current pose. This applies when watching or in a replay; not in debug spectate, the kill-cam, the death zoom or a highlight. It releases a `--camera-track` as a spectator key does.
  - C (`ToggleView`) while the spectator camera flies free (not in debug spectate) goes back the way F6 does: to the player last followed when spectatable, else the first spectatable, at once, in the remembered follow view.
  - The kill-cam's "camera keys while flying free" set uses the fly bindings' keys instead of the removed hard-coded set.
  - ISSUE 26-09-30-30 is closed.
- Out:
  - A glide back to the target (the developer chose the snap).
  - Mouse target keys (dropped).
  - The speed and HUD keys (`PLAN-spectator-speed-hud-keys.md`).
  - Debug spectate's camera rules are unchanged, apart from free fly using the same new key source.

## Current state

- **Hard-coded fly keys.** `src/unbound/shell/shell.cpp:55-74`: `k_fly_keys{W, S, D, A, Space, E, C, Q, LShift}` and `flyKeysHeld(held)` (W/S forward, D/A right, Space or E up, C or Q down, Left Shift boost).
  - `shell.cpp:750` sets `step_context.fly_keys = flyKeysHeld(m_in.held_keys)`.
  - `shell.cpp:114-116` adds `k_fly_keys` to the kill-cam's camera keys while `spectator_camera.mode() == k_free_fly` (`releaseBindings`).
- **Action levels.**
  - `m_out.controls.levels` (`ActionLevels`, `input/keymap.hpp:76`, after every mask, all false while sim input is not live) is computed by `updateControls` at `shell.cpp:676`, before the spectator step.
  - `simInputLive` needs `app_mode == k_playing` and no menu, chat, loadout screen or tutorial dialog (`shell/sim_input_gate.hpp:22-27`). Replays run in `k_playing`: the spectator key stage requires `playing` and works in replays.
  - `InputAction` (`input/keymap.hpp:26-…`) holds `k_move_left/right/forward/back`, `k_up`, `k_down`, `k_jump`, `k_ski`, `k_ski_down`, `k_up_jump`, `k_up_jump_jet`.
  - `dropKeyLevels(InputBindings, keys, &levels)` (`input/bindings.hpp:53-58`) sets false every action one of whose two key slots equals a listed key.
- **Shipped defaults** (`configs/default.input.cfg`):
  - move A, Left / D, Right / W / S;
  - `bind_up` empty, `bind_down = Left Ctrl`, `bind_jump` empty, `bind_ski = Space`, `bind_ski_down` empty, `bind_up_jump = Left Shift`, `bind_up_jump_jet` empty;
  - `bind_jet = Mouse Right`, which is not a fly action;
  - `bind_replay_back = Left`, `bind_replay_forward = Right`.
- **Spectator camera** (`ui/spectator_camera.hpp`):
  - `SpectatorCamera::freeFly()` is "k_free_fly from the current pose with zero velocity, no target; clears the wait".
  - `mode()` is `k_free_fly | k_top | k_follow | k_flying_to`. In `k_follow` the stored pose is the follow camera's pose of the last step.
  - `FlyInput{forward, right, up, boost, look_*, wheel_notches}`.
- **Spectator step** (`shell/cameras.hpp`):
  - `stepSpectatorCamera(state, in, SpectatorStepContext)` steps the camera with `context.fly_keys` when `cameraInputLive` (`cameras.cpp:552-580`).
  - `SpectatorStepContext` is at `cameras.hpp:146-159`.
- **C and F6 today.**
  - `applyCameraCommands` `ToggleView` (`cameras.cpp:379-391`; Doxygen `cameras.hpp:263-275`): while following it cycles the followed view; "a spectator not following ignores it".
  - `applySpectatorCommands` `k_toggle_free` (`cameras.cpp:185-196`): on an agent it calls `freeFly()`. Otherwise it calls `followInstant(back_to, followView())` with `back_to = last_followed_id` when that agent is spectatable, else `ui::nextSpectateTarget(bots, nullopt)`.
- **Camera track.** `shell.cpp:545-552` releases a `--camera-track` on any `SpectatorKey`, `ToggleView` or `SelectView`. `CameraTrackState::released`.
- **Gating context.** `CameraState::{spectating, debug_spectate, last_followed_id}`, `DeathState::{killcam_on, death_zoom}`, `SessionView::highlight.active`. Routing's playback condition is `session.replay_mode || context.live_playback` (`routing.cpp:446`, `shell.cpp:307-308`).
- **ISSUE 26-09-30-30** (`docs/issues/low-26-09-30-30-left-right-keys-double-use.md`): "a live watcher jumps 5 s and strafes the fly camera with one press (also in replay mode)". Code links are at `src/unbound/shell/routing.cpp:459` and `src/unbound/config/game_config.hpp:402`.
- **From `PLAN-spectator-speed-hud-keys`:** `ShellBindings::spec_fly_boost` (Left Alt) and `spec_slower/faster/pause/speed_reset` (Q/E/X/Z).

## Design

### New leaf `src/unbound/shell/fly_keys.hpp/.cpp`

New target `//src/unbound/shell:fly_keys`, deps `//src/unbound/input:keymap`, `//src/unbound/input:bindings`, `//src/unbound/ui:spectator_camera`, `:keys`. These are shell -> input, ui and shell edges, all allowed in `scripts/dependency_rules.txt` (`shell -> input`, `shell -> ui`).

```cpp
namespace unbound::shell {

/// \brief The actions that fly the spectator camera up, and down.
inline constexpr std::array<InputAction, 4> k_fly_up_actions{
    InputAction::k_up, InputAction::k_jump, InputAction::k_up_jump, InputAction::k_up_jump_jet};
inline constexpr std::array<InputAction, 3> k_fly_down_actions{
    InputAction::k_down, InputAction::k_ski, InputAction::k_ski_down};

/// \brief The free-fly input of one frame's action levels: forward = level(k_move_forward) -
///   level(k_move_back), right = level(k_move_right) - level(k_move_left), up = (any of
///   k_fly_up_actions) - (any of k_fly_down_actions), each in {-1, 0, 1}; boost = `boost`; no
///   look, no wheel. Pure.
[[nodiscard]] ui::FlyInput flyInputFromLevels(ActionLevels const& levels, bool boost);

/// \brief Whether `binding` is held: one of its key slots (not k_key_unknown, inside
///   `held_keys`) is held, or its mouse mask shares a bit with `mouse_buttons`. Pure.
[[nodiscard]] bool bindingHeld(ResolvedKey const& binding, std::vector<bool> const& held_keys,
                               std::uint32_t mouse_buttons);

/// \brief The held keyboard keys of the playback bindings: the key slots (not k_key_unknown) of
///   time_faster, time_slower, time_reset, time_pause, replay_back, replay_forward, replay_start,
///   replay_end, spec_slower, spec_faster, spec_pause and spec_speed_reset that are held in
///   `held_keys`, ascending, each once. Mouse masks are ignored. Pure.
[[nodiscard]] std::vector<std::uint32_t> heldPlaybackKeys(ShellBindings const& bindings,
                                                          std::vector<bool> const& held_keys);

/// \brief The keyboard keys that fly the spectator camera: every non-zero key slot of the move,
///   k_fly_up_actions and k_fly_down_actions bindings in `input`, and the key slots of `boost`
///   (not k_key_unknown), ascending, each once. Pure.
[[nodiscard]] std::vector<KeyCode> flyKeyCodes(InputBindings const& input,
                                               ResolvedKey const& boost);

}  // namespace unbound::shell
```

### Shell wiring (`shell.cpp`)

1. **Fly input.** Replace `flyKeysHeld` and `k_fly_keys` (delete both):
   ```cpp
   ActionLevels fly_levels = m_out.controls.levels;
   if (m_session.replay_mode || live_playback)
       dropKeyLevels(*m_in.input_bindings, heldPlaybackKeys(*m_in.bindings, m_in.held_keys), &fly_levels);
   step_context.fly_keys = flyInputFromLevels(
       fly_levels, bindingHeld(m_in.bindings->spec_fly_boost, m_in.held_keys, m_in.mouse_buttons));
   ```
   `live_playback` is the expression `RouteContext::live_playback` gets at `shell.cpp:307-308`. `m_in.bindings` and `m_in.input_bindings` are the `FrameInputs` pointers that `releaseBindings` (`shell.cpp:500`) and `updateControls` already read.
2. **Move leaves the follow.**
   ```cpp
   step_context.move_leaves_follow = !m_s.cameras.debug_spectate && !m_s.death.killcam_on &&
       !m_s.death.death_zoom.has_value() && !m_view.highlight.active;
   ```
   After `stepSpectatorCamera`, `if (m_s.cameras.moved_to_free_fly && m_session.replay_mode && m_session.camera_track) m_s.camera_track.released = true;`.
3. **Kill-cam camera keys.** In `releaseBindings`, while free flying, add `flyKeyCodes(*input_bindings, bindings.spec_fly_boost)` where `k_fly_keys` was added. `releaseBindings` (`shell.cpp:96`, called at `:500` and `:620`) gains an `InputBindings const&` parameter, and both callers pass `*m_in.input_bindings`.

### Cameras (`cameras.hpp/.cpp`)

- `SpectatorStepContext` gains `bool move_leaves_follow = false;`.
- `CameraState` gains `bool moved_to_free_fly = false;`.
- `stepSpectatorCamera` first sets `moved_to_free_fly = false`. Then, with the spectator cameras on, a mouselook backend and live camera input, it switches to free fly before stepping when all of these hold:
  - `context.move_leaves_follow`;
  - `fly_keys` has `forward != 0 || right != 0 || up != 0`;
  - `spectator_camera.mode()` is `k_follow`, `k_flying_to` or `k_top`.

  The switch calls `spectator_camera.freeFly()` and sets `moved_to_free_fly = true`. The same frame's step then flies from the pose the camera had, with that input. Boost alone, look and wheel never switch.
- **ToggleView in free fly.** In `applyCameraCommands`, with `spectatorCamerasOn(state)`, `!state.debug_spectate` and `spectator_camera.mode() == k_free_fly`:
  - `ToggleView` appends `SpectatorCommand{SpectatorCommandKind::k_toggle_free, false}` to `pending_spectator_commands`;
  - it asks for no view.

  `updateWatching` then applies it as F6, which sends a camera that is not on an agent back to the last followed player or the first spectatable. Every other `ToggleView` case is unchanged.

### Issue closure

- Delete `docs/issues/low-26-09-30-30-left-right-keys-double-use.md`.
- Delete the code links at `routing.cpp:459` and `game_config.hpp:402` (comment lines only).

No wire, format, config-key or sim change. KEYS.md impact (orchestrator):
- the free-fly keys become "your movement bindings (move, up/jump, down/ski) and `bind_spec_fly_boost`";
- a move key leaves a follow;
- C in free fly returns to the last followed player;
- Left and Right only seek while a replay or live rewind runs.

### Blast radius

| Changed file | Target | Dependents | Edit |
|---|---|---|---|
| `shell/fly_keys.hpp/.cpp` | `//src/unbound/shell:fly_keys` (new) | 0 | new leaf |
| `shell/cameras.hpp/.cpp` | `//src/unbound/shell:cameras` | 20 | one context field, one state field, two rules |
| `shell/shell.cpp`, `shell/BUILD.bazel` | `//src/unbound/shell:shell` | — | wiring, deps |
| `shell/routing.cpp` | `//src/unbound/shell:routing` | 23 | delete one comment line |
| `config/game_config.hpp` | `//src/unbound/config:config` | 116 | delete one comment line; last step, alone |
| `docs/issues/low-26-09-30-30-…md` | — | — | delete |

- Size: 9 files, essentially one module (shell) plus a comment line in config; about 50-80 coder turns.
- No other open plan edits `cameras.*` or `shell.cpp`'s fly code. `PLAN-spectator-speed-hud-keys` edits `shell.cpp`'s command performing and `routing.cpp`; merge it first.

### Derived data

None. No config default changes here: `bind_spec_fly_boost` comes from `PLAN-spectator-speed-hud-keys`.

## Acceptance criteria

1. `shell.cpp` has no hard-coded fly key list. With default bindings in free fly: W, S, A and D move forward, back, left and right; Left Shift goes up; Space and Left Ctrl go down; Left Alt boosts. Q, E and C do not move the camera.
2. With a rebound `bind_move_forward` (say I), I flies forward and W does not.
3. In a replay, holding Left seeks and does not strafe. With playback keys not live (a live watcher without rewind playback), Left strafes in free fly.
4. Watching or in a replay, following a player in any view, flying to one, or in top view: a held move key switches to free fly from the camera's pose that frame. The camera does not jump; it ramps from rest. In debug spectate, the kill-cam, the death zoom or a highlight it does not switch.
5. A move-key switch in a `--camera-track` replay releases the track.
6. C in free fly while spectating follows the last followed player at once in the remembered view, or the first spectatable when that player is gone. C while following still cycles views, and in top view it still does nothing.
7. While the kill-cam flies free, the fly bindings' keys and the boost key count as camera keys (`releaseBindings`), and the removed hard-coded keys no longer do unless bound.
8. ISSUE 26-09-30-30's file and both code links are gone. `python3 scripts/check_docs_refs.py --check`, `unused_deps`, `dependency-graph` and `tools/run_tests.sh` are green.

## Test contract

`flyInputFromLevels`:
- **Axes.** Each single action gives its axis ±1. Forward and back together give 0; left and right together give 0.
- **Up and down sets.** Every member of `k_fly_up_actions` gives up +1, and every member of `k_fly_down_actions` gives up -1. One of each gives 0.
- **Ignored actions.** Non-fly actions (`k_jet`, `k_fire`, `k_attach`, …) give all zero.
- **Boost.** Boost is passed through. Look and wheel are 0.

`bindingHeld`:
- A held key slot gives true, and an unheld one false.
- A `k_key_unknown` slot is never held, even when index 0 of `held_keys` is true.
- A key code beyond `held_keys.size()` gives false.
- The mouse mask matches `mouse_buttons`.

`heldPlaybackKeys`:
- Only held playback keys appear.
- A key bound to two playback bindings appears once, ascending.
- A held non-playback key does not appear.

`flyKeyCodes`:
- The keys of each fly action's slots and of the boost appear.
- Unbound slots do not appear.
- No duplicates, ascending.

`stepSpectatorCamera` (cameras test fixture):
- **Switch to free fly.** With `move_leaves_follow` and `fly_keys.forward = 1`:
  - from `k_follow`, `k_top` and a flight to an agent, `mode()` is `k_free_fly` after the call and `moved_to_free_fly` is true;
  - the returned frame has a `camera_override`, and its position is within one frame's ramped travel of the pre-call pose.
- **No switch.**
  - With `move_leaves_follow` false: the follow stays.
  - With only `boost`, or only look deltas: the follow stays.
  - Already in free fly: `moved_to_free_fly` is false.
- **Closed input.** With chat open (`cameraInputLive` false): no switch.

`applyCameraCommands` with `ToggleView`:
- **Free fly.** While spectating in free fly with `last_followed_id` spectatable, after `updateWatching` the camera follows that id in the remembered view. With it absent, it follows `nextSpectateTarget`'s agent.
- **Debug spectate.** In free fly: no follow change.
- **Following.** The view cycles as before.

Smoke (the shell smoke test, replay session):
1. Follow an agent and hold the forward binding for two frames: free fly, with the camera moved forward from the follow pose.
2. Release, press C: following the same agent.
3. Hold Left: a playback jump command is issued, and the free-fly right axis stays 0.

Do not test the free-fly speeds, ramp times or the default key letters.

## Playtest steps

P-REP-38 (free fly on the move keys). `./play --replay replays/20261202-211148-ubd_drop-client-low.ubreplay` at 1280x720:
1. Follow a player (Keypad 3), then press W. The camera starts flying forward from exactly where it was, without a jump.
   - Wrong: the view snaps to another place first, or nothing moves.
2. Fly with W/A/S/D, go up with Left Shift and down with Space or Left Ctrl, and boost with Left Alt. Q and E change the speed and do not fly.
3. Press C: back on the same player in the same view, at once.
4. Press Left: the replay jumps back 5 s, and the camera does not strafe.
5. In top view (Keypad 0), press W: free fly from the top-view pose.
6. Debug spectate in local play (F5): W still drives your body in a follow, and free fly (F6) flies with the same keys.

## Sequencing

1. **Leaf.** `shell/fly_keys.hpp/.cpp` and its `cc_library` in `shell/BUILD.bazel`. Commit. Nothing uses it yet.
2. **Fly input.** `shell.cpp`: the fly input from levels with the playback mask, `releaseBindings` with `flyKeyCodes`, `flyKeysHeld` and `k_fly_keys` removed, and `:fly_keys` added to `:shell`'s deps. Commit. This alone changes the keys of free fly.
3. **Leave and come back.** `shell/cameras.hpp/.cpp`: `move_leaves_follow`, `moved_to_free_fly`, the switch rule and the `ToggleView` free-fly rule. In `shell.cpp`: set `move_leaves_follow` and release the track. Commit.
4. **Issue closure.** Delete the issue file, the comment at `routing.cpp:459` and the comment at `config/game_config.hpp:402` (116 dependents). Commit alone.

This plan needs `PLAN-spectator-speed-hud-keys` steps 1-2 (the bindings) merged first. It shares no file with `PLAN-spectator-pov-hud`.

## Out of scope / follow-ups

- A glide back on C, if the snap feels abrupt in videos (`flyToAgent` instead of `followInstant`).
- Free-fly clipping and follow-camera wall issues stay with ISSUE 26-12-06-06.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; no real preconditions.
- [x] Every number has a source; no new numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise needs a probe: free fly starts from the camera's own stored pose (`freeFly()` contract).
- [x] P-REP-38 is free; ISSUE 26-09-30-30 and 26-12-06-06 exist; no "with tests" in coder steps.
- [x] The new dependency edges (shell -> input, ui) are allowed.
- [x] Blast radius is filled in; the 116-dependent edit is a step of its own.
- [x] Simulation invariants are untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions are empty.
