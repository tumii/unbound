# PLAN-spectator-pov-hud: the followed player's own HUD, the spectating line beside the score

Status: ready
Pair: low
Backlog source: docs/backlog/improve-recordings.md bullets 2 and 3 (bullet 1 is `PLAN-replay-rounds-from-muzzle.md`, bullet 4 is `PLAN-spectator-speed-hud-keys.md` and `PLAN-spectator-free-fly-keys.md`)
Depends on: `PLAN-clean-capture-frames.md` merged first. It adds the `queue` HUD element and places it as `spectator_element_14`; this plan moves that element and adds one to the player layout.
Concept sources:
- guidance/unbound - spectating.csv: the spectating rows (no row fixes HUD content or placement).
- guidance/unbound - core features.csv row `"...being a spectator ""e-sport""",implies good observer/replay support`.
- No deviation or under-playtest file touches them.

Developer decisions:
- The followed player's HUD shows in a first-person and a third-person follow. Freelook orbit, free fly and top view keep the spectator layout.
- In a replay, the timeline, transport and speed dial are hidden while the player's HUD shows. The keys still work.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The draft:
- "when spectating from a players perspective, draw that players hud information";
- "the "spectating" line is mostly in the way => move it to top of the screen, left of the scoreboard, between where a minimap would be (once the ego hud is drawn) and the score".

A watcher or replay viewer who follows a player in first or third person should see what that player saw: their bars, weapons, speed, compass, minimap and crosshair. The spectating line should stop covering the middle of the screen. Both serve TARGET's spectator and e-sport goal and the advent capture work.

## Scope

- In:
  - While the spectator cameras follow an agent in `k_first` or `k_third`, the frame uses the player layout (`hud_element_*`) instead of the spectator layout. This covers watching, replays, the kill-cam and a highlight playback; F5's debug spectate is excluded.
    - `buildHudState` already fills the per-player panels from the followed agent.
    - In freelook, free fly, top view and during a fly-to glide, the spectator layout stays.
  - The shipped spectator layout's `queue` element moves to the top, left of the score, between the minimap and the score.
  - A `queue` element is added to the shipped player layout at the same place relative to its score, so the line also shows over the followed player's HUD.
- Out (non-goals and follow-ups):
  - **The keymap element in a follow.** It is gated on `aim_hud` (the ego's own body) and stays hidden. Showing the followed player's held keys needs a new `HudState` flag in `render/view_state.hpp` (`//src/unbound/render:api`, 241 dependents). That is a follow-up.
  - The third-person crosshair of a followed agent (ISSUE 26-10-18-02 (a) explains why a centre crosshair would lie).
  - Debug spectate's HUD.
  - The capture presets `video`, `pov` and `no`: their player and spectator layouts already agree (checked below) and stay unchanged.
  - Camera keys: `PLAN-spectator-speed-hud-keys.md` and `PLAN-spectator-free-fly-keys.md`.

## Current state

- **Layout choice.** `src/unbound/shell/frame_assembly.hpp/.cpp` (`//src/unbound/shell:frame_assembly`, 12 dependents):
  - `beginAssemblyFrame` sets `AssemblyState::spectator_hud_active` when `ui::usesSpectatorCameras(...) || session.replay_mode || death.killcam_on || death.death_zoom || debug_spectate` (`frame_assembly.cpp:124-126`).
  - `activeHudLayout(state, reload)` returns `reload.spectator_hud_layout` while that flag is set, else `reload.hud_layout` (`:129-131`). `updateHudPointer` hit-tests presses against it, and only while `spectator_hud_active`.
- **What `assembleFrame` writes** (`frame_assembly.cpp:257-305`):
  - `followed = spectatorCamerasOn(cameras) ? ui::followedAgent(state.spectator_targets, cameras.spectate) : nullptr`;
  - `hud.layout = &activeHudLayout(state, reload)`;
  - `hud.spectator_layout = state.spectator_hud_active`;
  - `spectator_rows` rebuilt and `hud.spectator_rows` set only while `spectator_hud_active`.
  - The spectator camera's frame is `context.spectator_frame` (`std::optional<ui::SpectatorFrame>`: `follow_id` set exactly in `k_follow`, `view` a `ui::FollowView` `k_first | k_third | k_freelook`, `ui/spectator_camera.hpp:189-210`).
- **Which camera states count as spectating.**
  - `CameraState::spectating` (`shell/cameras.hpp:49`) is true while watching, in the kill-cam, in the death zoom and during a highlight (`cameras.cpp:446-451`).
  - The kill-cam follows the killer with `followInstant(killcam_viewer, k_first)` (`cameras.cpp:459-461`).
  - `CameraState::debug_spectate` (`:57`) is F5.
- **Per-player panels.** `app::buildHudState` (`shell/hud_state.hpp`) already shows the followed agent's state: `snapshot = followed ? *followed : snapshot` and `compass_yaw_rad` from it. The `live_owned_placed` arm pips follow the same agent (`hudStateInputFrom`).
- **Gates** (`render/hud.hpp:201-215` `hudElementSceneGateOk`):
  - bars, weapons, panels, announce, voice timers: `gameplay_hud`, which the 3D backend sets to `playing && (ego_has_body || follow_active)` (`renderer3d_impl.cpp:701-702`);
  - crosshair: `crosshair_hud`, which includes a first-person follow;
  - minimap, fps, ping: `world_hud`;
  - score: `gameplay_hud || (world_hud && spectator_layout)`;
  - compass: `has_player_state`;
  - keymap, text, line, circle: `aim_hud` (ego body only);
  - timeline, transport, speed dial: present only in the spectator layout.
- **Shipped layouts** (`configs/default.hud.cfg`, `configs/tumi.hud.cfg`, `configs/tester.hud.cfg`, the same geometry in all three; the schema defaults are the `GameConfig` members in `src/unbound/config/game_config.hpp`, `//src/unbound/config:config`, 116 dependents, pinned by `config/default_config_files_test`):
  - Player: `ping` anchor top-left offset 284,8; `fps` top-left 204,8; `minimap` top-left 8,8 size 180,180; `score` anchor top offset 0,8 size 440,56; `voice_timers` at top ±8,80 size 220,40; `hud_element_23` is empty.
  - Spectator: `score` anchor top offset 0,12 size 520,40; `minimap` top-left 12,12 size 180,180; health, shield and energy bars at top -140/0/140,76.
  - After `PLAN-clean-capture-frames`, `spectator_element_14 = type=queue name=queue anchor=top offset=0,72 size=320,28 bg=#00000070` in all three files and the schema default. `queue` is visible when `match->show && match->spectating`; it draws one centred line, "spectating" or "in queue: #n", then " | up next: <name>", clipped to its rect.
- **UI viewport.** The logical UI viewport is 1280x720 at the default UI scale for 720p and 1080p alike (`render/ui_scale.hpp`: `k_ui_reference_width/height`). Element pivots default to the anchor (`hud_layout.hpp`, serializer: `pivot` "only if different from `anchor`").
- **Capture presets.** `configs/video.hud.cfg` has the same three elements (score, announce, eventlog) in both layouts; `configs/no.hud.cfg` is empty in both; `configs/pov.hud.cfg` has the ego HUD in both. A capture following a player draws the same set as today.
- **Related issues.** ISSUE 26-09-30-06 (spectator HUD lists) and ISSUE 26-10-18-02 (debug spectate HUD) are related and not closed.

## Design

### Follow HUD rule (shell)

- `AssemblyState` gains `bool follow_hud_active = false;` (this frame: the followed agent's player layout replaces the spectator layout).
- In `assembleFrame`, right after `followed` is found and before `hud.layout` is set:
  ```cpp
  state.follow_hud_active = state.spectator_hud_active && cameras.spectating && !cameras.debug_spectate &&
      followed != nullptr && context.spectator_frame.has_value() &&
      context.spectator_frame->follow_id == followed->spawn.agent_id &&
      context.spectator_frame->view != ui::FollowView::k_freelook;
  ```
- `activeHudLayout` returns the spectator layout iff `spectator_hud_active && !follow_hud_active`.
- `hud.spectator_layout` and the `spectator_rows` rebuild use that same condition: no player rows are built while the follow HUD is on, and `hud.spectator_rows` stays null.
- `updateHudPointer` hit-tests only while the spectator layout is the active one (`spectator_hud_active && !follow_hud_active`, last frame's values, so the HUD hits what was drawn). A press over the player layout does nothing.
- `beginAssemblyFrame` leaves `follow_hud_active` as the last `assembleFrame` set it.

### Queue placement (data)

Engineering choice: one `queue` per layout, with its right edge 8 px left of the score's left edge, its bottom on the score's bottom edge, font 13, and the strip's panel look `#00000070`. Values are computed for the 1280x720 logical viewport, which is the same at 720p and 1080p.

- **Spectator layout, `spectator_element_14`:** `type=queue name=queue anchor=top pivot=top-right offset=-268,24 size=168,28 bg=#00000070 font=13`.
  - Rect: x 204..372, y 24..52.
  - Score x 380..900, y 12..52: gap 8, bottoms equal.
  - Minimap x 12..192: gap 12.
- **Player layout, `hud_element_23`:** `type=queue name=queue anchor=top pivot=top-right offset=-228,36 size=208,28 bg=#00000070 font=13`.
  - Rect: x 204..412, y 36..64.
  - Score x 420..860, y 8..64: gap 8, bottoms equal.
  - Minimap x 8..188: gap 16.
  - fps and ping anchors at y 8: the line starts 28 px below them, more than one 16 px HUD text line.
  - Voice timers start at y 80: 16 px below.
- **Where these go:** the `GameConfig` schema defaults (`spectator_element_14`, `hud_element_23`) and the same lines in `configs/default.hud.cfg`, `configs/tumi.hud.cfg` and `configs/tester.hud.cfg`. `configs/video.hud.cfg`, `pov.hud.cfg` and `no.hud.cfg` are not changed (they carry no `queue`, by the developer's decision in `PLAN-clean-capture-frames`).
- A long "up next" name is clipped by the element, as `queue` already does. The width covers "spectating | up next: " plus a short name. The art critic checks it on the screenshots.

No new dependency, key, wire or format change.

### Public API sketch

`src/unbound/shell/frame_assembly.hpp`:

```cpp
struct AssemblyState {
    // ... unchanged ...
    /// This frame: the followed agent's player layout replaces the spectator layout (set by
    /// assembleFrame; read by activeHudLayout and updateHudPointer, so they see last frame's value
    /// until assembleFrame runs).
    bool follow_hud_active = false;
};

/// \brief The HUD layout this frame draws: the spectator layout while spectator_hud_active and not
///   follow_hud_active, else the player layout.
[[nodiscard]] render::HudLayout const& activeHudLayout(AssemblyState const& state,
                                                       HotReloadState const& reload);
```

`updateHudPointer` `\detail`: "Nothing happens to a press while spectator_hud_active is false" becomes "Nothing happens to a press while the spectator layout is not the active one (spectator_hud_active false, or follow_hud_active true)". A scrub or speed-bar drag in progress also ends when the spectator layout stops being the active one.

`assembleFrame` `\detail` gains:

> follow_hud_active is set first. It is true when every one of these holds:
> - spectator_hud_active;
> - cameras.spectating and not cameras.debug_spectate;
> - there is a followed agent;
> - context.spectator_frame is set and its follow_id is that agent's id;
> - its view is k_first or k_third.
>
> Otherwise it is false: in freelook, free fly, top view, a fly-to, debug spectate, and without a spectator frame. While it is true, hud.layout is the player layout, hud.spectator_layout is false, spectator_rows are cleared and hud.spectator_rows is null. While spectator_hud_active is true and follow_hud_active false, the frame is as before.

### Blast radius

| Changed file | Target | Dependents | Edit |
|---|---|---|---|
| `shell/frame_assembly.hpp/.cpp` | `//src/unbound/shell:frame_assembly` | 12 | one field, rule, Doxygen |
| `config/game_config.hpp` | `//src/unbound/config:config` | 116 | two default strings; a step of its own |
| `configs/default.hud.cfg`, `tumi.hud.cfg`, `tester.hud.cfg` | data | — | two lines each |

- Size: 6 files, 2 modules (shell, config) plus data; about 30-50 coder turns.
- Conflicts: `PLAN-clean-capture-frames` edits the same config lines (`spectator_element_14`) and must be merged first. No other open plan edits `frame_assembly.*` (`grep` of `docs/plans/`).

### Derived data

- `config/default_config_files_test` pins `default.hud.cfg` against the schema defaults. Both change together in one step.
- No snapshot, kernel, replay or map data is involved.

## Acceptance criteria

1. With a following spectator (watching, replay, kill-cam or highlight) in `k_first` or `k_third` with the follow arrived, `assembleFrame` yields the player layout: `hud.layout == &reload.hud_layout`, `hud.spectator_layout == false`, `hud.spectator_rows == nullptr`, and `hud.followed` is the followed agent. In `k_freelook`, free fly, top view and a fly-to it yields the spectator layout, as before.
2. In debug spectate (F5) the layout choice is unchanged: the spectator layout throughout.
3. A press while the follow HUD is on issues no playback command and asks to follow nobody.
4. The schema default and `default.hud.cfg`, `tumi.hud.cfg` and `tester.hud.cfg` hold `spectator_element_14` and `hud_element_23` exactly as in Design. `config/default_config_files_test` passes.
5. In each shipped layout at a 1280x720 logical viewport, the `queue` rect resolved with `resolveHudRect(e, 1280, 720, 0, 0)`:
   - lies strictly between the minimap's right edge and the score's left edge;
   - has its bottom equal to the score's bottom;
   - in the player layout, starts more than 20 px below the fps and ping anchors' y.
6. `tools/run_tests.sh` is green, and `unused_deps` and `dependency-graph` pass.

## Test contract

`assembleFrame` / `activeHudLayout` / `updateHudPointer` (tested through the existing `FrameAssemblyTest` fixture, which builds `SessionView`, `CameraState` and `AssemblyContext`):
- **Follow classes.** Each of these follows an agent present in the targets, with `spectator_frame{follow_id = it}`:
  - a watcher in `k_first`: player layout;
  - a watcher in `k_third`: player layout;
  - a watcher in `k_freelook`: spectator layout;
  - a replay (`session.replay_mode`) in `k_first`: player layout;
  - the kill-cam (`death.killcam_on`, `cameras.spectating`) in `k_first`: player layout.
- **No follow.**
  - Free fly (`spectator_frame` with `camera_override`, no `follow_id`): spectator layout.
  - No `spectator_frame`: spectator layout.
  - `follow_id` naming an agent other than the followed one: spectator layout.
- **Debug spectate.** In `k_first` on the ego: spectator layout.
- **Player with a body, not spectating.** Player layout and `follow_hud_active == false` (unchanged).
- **Pointer.**
  - After a frame with the follow HUD on, a press on the spot where a spectator `player_list` row or the play/pause button would be does nothing (no request, `hit == false`).
  - After a frame back in freelook, the same press acts.
- **Rows.** `hud.spectator_rows` is null while the follow HUD is on, and non-null in freelook.

Layout data (a config or HUD layout test reading `hudLinesFromConfig(GameConfig{})` and `spectatorHudLinesFromConfig(GameConfig{})`, then `parseHudLayout` and `resolveHudRect`):
- Each default layout holds exactly one enabled `queue` element.
- Its rect lies right of the minimap rect and left of the score rect (strictly, no overlap), and its bottom equals the score's bottom.
- In the player layout, its top is more than 20 px below the `fps` and `ping` anchor y, and its bottom is above the voice timers' top.

Smoke: the existing `FrameAssemblyTest` replay case driven through `beginAssemblyFrame`, `updateHudPointer` and `assembleFrame` for two frames:
1. Following in `k_first` gives the player layout, and a press does nothing.
2. Switching to `k_freelook` gives the spectator layout back, with rows.

Do not test exact offsets, sizes, colours or font values beyond the relations above. Do not test ImGui drawing.

## Playtest steps

P-HUD-60 (followed player's HUD; spectating line beside the score). `./play --replay replays/20261202-211148-ubd_drop-client-low.ubreplay` at 1280x720, then again at 1920x1080 (same `configs/active.cfg`):
1. Keypad . (first person) on a player. Their health, shield and energy bars, weapons with ammo, speed bars, compass, minimap and crosshair show and change with their fight. The spectating line sits at the top, left of the score, clear of the minimap, fps and ping. There is no timeline and no player list.
   - Wrong: the spectator layout (player lists, timeline) or your own empty bars.
   - Over-corrected: the player HUD in free fly.
2. Keypad 3 (third person): the same HUD, without the crosshair.
3. Keypad 6 (freelook), F6 (free fly) and Keypad 0 (top view): the spectator layout with timeline and player lists. The spectating line is left of the score, between minimap and score, and does not cover the score or the minimap.
4. Left and Right still seek, and the keypad speed keys still change the speed while the player HUD shows.

## Sequencing

1. **Shell rule.** `shell/frame_assembly.hpp/.cpp`: the field, the rule in `assembleFrame`, `activeHudLayout`, `updateHudPointer`'s gate and the rows gate, plus the Doxygen. Existing `FrameAssemblyTest` cases keep passing: they set no follow frame, so `follow_hud_active` stays false. Commit.
2. **Layout data.** `config/game_config.hpp` defaults for `spectator_element_14` and `hud_element_23`, plus `configs/default.hud.cfg`, `tumi.hud.cfg` and `tester.hud.cfg`, in one commit (116 dependents; the default-file test needs both sides at once).

Step 2 needs `PLAN-clean-capture-frames` merged: the `queue` type must parse. Step 1 does not, and can be merged on its own. This plan does not run in parallel with `PLAN-clean-capture-frames` (same config lines).

## Out of scope / follow-ups

- **The followed player's keymap.** A `HudState` flag for "following another agent" lets the keymap gate pass in a follow, with key levels from `look.held` and `look.laser_on`. It is a `render:api` edit with 241 dependents, so it belongs in its own small plan.
- **Third-person follow crosshair** along the followed agent's aim (ISSUE 26-10-18-02 (a) reasoning).
- **The other plans of this backlog item:**
  - `PLAN-spectator-speed-hud-keys.md`: Q/E/X/Z speed and the R HUD toggle. Its step 4 builds on this plan.
  - `PLAN-spectator-free-fly-keys.md`: move keys into free fly and C back.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; there are no real preconditions.
- [x] Every number has a source (layout geometry from the shipped files; rects recomputed for 1280x720).
- [x] Every "Current state" claim is cited from code or config read for this plan.
- [x] No geometric premise needs a probe: rects follow from `resolveHudRect`'s documented rule, and the text fit is the art critic's.
- [x] P-HUD-60 is free; the named issues exist; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius is filled in; the 116-dependent header edit is a step of its own.
- [x] Simulation invariants are untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions are empty.
