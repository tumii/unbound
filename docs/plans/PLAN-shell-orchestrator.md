# PLAN-shell-orchestrator: main.cpp as a minimal orchestration loop over SDL-free shell modules, each a state datum with an update function

Status: ready
High pair: no
Backlog source: none (the developer, 2026-10-15: "a lot of logic is in the main which should be really just a minimal orchestrating loop"; "input mapping shall use the world+ego state and player keys to generate the player controls"). Folds in docs/backlog/NEXT--1--investigate-architectural-debt.md ("dependency cutter keymapper check (state in (context aware), keys in, context-aware commands out)").
Concept sources: none (architecture only). GUIDELINES.md "Architecture": "the main loop shall be only minimal orchestration, everything that can be made into separate modules shall move there".
Owner of the plan: planner + developer.

Plan 3 of the dependency cleanup series. It runs after PLAN-state-datums and PLAN-unbound-self-contained (paths below are the ones those plans create). It may run in parallel with PLAN-rules-module: this plan touches `src/unbound/app/main.cpp`, the SDL-free `app` helpers it moves, `session.hpp`/`session_view.hpp` (datum split only) and `tools/scene_viewer` BUILD deps; PLAN-rules-module touches `server/`, `client/`, `session.cpp`, `session_feed.cpp`. If both are in flight, the second to merge rebases over `session.hpp`'s include lines.

## Goal

`src/unbound/app/main.cpp` is about 4,970 lines. `main()` declares about 205 mutable locals, about 23 named consts and about 47 lambdas before a 2,950-line frame loop that mixes SDL event routing, the shell state machines, cameras, HUD assembly and frame building. Any change to one of them needs the whole file in context, and none of it is unit-testable. This plan cuts the frame loop into SDL- and ImGui-free shell modules in a new package `//src/unbound/shell`. Each module is a state datum plus an update function, with its own tests. At the end `main.cpp` keeps only the window, the threads, the SDL event pump, the ImGui panels and the per-frame order: pump -> `stepShell` -> publish -> draw.

## Scope

- In:
  - Phase 0, the frame: package `//src/unbound/shell`; the SDL-free key vocabulary and resolved shell bindings; `ShellEvent`/`FrameInputs` (pumped from SDL in app); `PanelActions` (from the ImGui panels, entering the next frame); the session datums split out of `app/session.hpp`/`session_view.hpp`; `main.cpp`'s event loop iterating `ShellEvent`s instead of `SDL_Event`s.
  - One module per phase, in this order:
    1. **Requests**: the cross-thread requests of a frame as one `ShellRequests` datum plus their id counters.
    2. **Hot reload**: HUD layouts, spectator layout, crosshairs.
    3. **Input routing**: modal owners (key walkthrough, chat field, tutorial dialog, settings menu, loadout screen, spawn/map screen, kill-cam) classify every event into a route and a `ShellCommand`.
    4. **Controls**: action levels plus ego context (from the world datums) to `PlayerInputState` (`KeyMapper`, hold-or-toggle keys, laser, FOV, weapon-select masking, tutorial gates, aim, preview caches).
    5. **Cameras**: view mode, mouselook heading/pitch, third-person ports, spectator cameras, F5 fly, F3 overlay, listener pose.
    6. **Death and kill-cam**: the death edge, held re-spawn, kill-cam enter/leave/skip, death zoom, grace and release latches.
    7. **Join funnel and spawn screen**: team, loadout and spawn pick, confirm, map screen, server-team tracking.
    8. **HUD and scene**: `ShellHudInputs` and `FrameSceneInput` from `SessionView` plus shell state.
  - Phase 9: `ShellState` and `stepShell` aggregate the modules in one fixed order.
- Out:
  - The session threads (`app/session.cpp`): a follow-up plan after PLAN-rules-module.
  - The rules (PLAN-rules-module).
  - The ImGui panel drawing code itself (config menu, loadout screen, chat window, name dialog, labels), which stays in app, and the SDL-bound helpers (`binding_capture`, `binding_resolve`, `key_picker`, `config_menu`, `window_mode_apply`, `input_sampler`).
  - Any behaviour change beyond the two timing shifts accepted under Decisions.
  - New keys, new config fields, wire or map format changes.

## Decisions (developer)

- 2026-10-15: part of the series after PLAN-state-datums. The shell modules read the world only through `//unbound/state` datums and `SessionView`.
- 2026-10-15: **home**: a new SDL-free package `//src/unbound/shell`, one target per module. Edges: `app -> shell`; `shell -> state, kinematics, ui, input, config, render:api`, plus the datum targets the moved code needs (see Design). Nothing depends on app. The scene viewer and tests use the modules directly.
- 2026-10-15: **one aggregate**: `ShellState` holds every module's state. `stepShell(ShellState&, FrameInputs const&) -> ShellOutputs` runs the modules in one fixed, documented order.
- 2026-10-15: **death and cameras are two modules with a hand-off datum**: the death module decides what to show and emits a `CameraRequest`. The camera module owns every camera, including saving and restoring its own pose.
- 2026-10-15: session threads out of scope (follow-up after PLAN-rules-module).
- 2026-10-17: **panel actions enter the next frame**. The ImGui panels report clicks into a `PanelActions` datum that rides the next frame's `FrameInputs` into `stepShell` (one entry point). A loadout-screen Select, a funnel-panel button or a chat send therefore takes effect one frame later (about 7-16 ms). Config edits in the settings menu are written to the app-owned `GameConfig` while drawing, as today, and the shell reads that config on the next frame, as today.
- 2026-10-17: **one module per phase**, each merged on its own with its tests, in the order above.
- Planner (engineering):
  - Requests are published once, at the end of the frame (`ShellOutputs::requests`), instead of at each call site mid-frame. The session threads see them at most one frame-logic duration later. Latest-wins semantics and id numbering are unchanged.
  - `stepShell` (and so the HUD and scene assembly) runs before the panels are drawn. Today the HUD is built after the panels. A settings-menu edit (HUD layout, FOV, sensitivity, speed unit, ...) therefore shows on the next frame instead of the current one, the same one-frame shift as the panel actions.
  - The hot-reload module reads files itself (`std::filesystem`). Its update is deterministic given the filesystem and the clock it is handed; it is the one module that is not a pure function of its arguments.

## Current state

- `src/unbound/app/main.cpp`:
  - l.429-1997: setup.
  - l.1998-4968: frame loop:
    - top of frame (session view read, backend swap and window-mode apply, session info, view policy, team count) l.1998-2449;
    - `SDL_PollEvent` loop l.2450 to about 3330, with handlers in this order: quit, key walkthrough capture, chat field, tutorial dialog, chat open, keybind capture, kill-cam classification, SPAWN NOW, Escape on loadout screen, Escape on spawn screen, bind_open_menu, bind_loadout_screen, 1-9 on loadout screen, replay record/save, time-scale keys, replay/playback keys, F11/Alt+Enter, window pixel size, bind_respawn K, bind_map M, F5 fly, F3, spectator keys, bind_toggle_view Z and the direct view keys, bind_toggle_slice_view X, then the mouse handlers (map screen press/drag/release, spectator click, HUD press, wheel, motion);
    - post-event logic l.3330-3930: aim, controls, `KeyMapper`, FOV, weapon-select masking, death edge, kill-cam enter/leave, spectator cameras, death zoom, latches, listener pose;
    - panels l.3930-4140: `drawConfigMenu`, `drawLoadoutScreen`, chat window, funnel panels;
    - HUD and scene l.4560-4944: `hudStateInputFrom`, `buildFrameScene`, `renderer->drawFrame`.
- Mutable locals by module (the names the phases move; types as declared in main.cpp):
  - Requests: `next_respawn_request_id`, `next_team_request_id`, `next_suicide_request_id`, `next_identity_request_id`, `next_chat_request_id`, `next_replay_request_id`, `next_playback_request_id`, `next_spawn_release_request_id`, `next_killcam_request_id`, `next_constraint_request_id`; the request `SnapshotBuffer`s stay in app (they are the thread channels).
  - Hot reload: `last_hud_lines`, `hud_layout`, `last_spectator_hud_lines`, `spectator_hud_layout`, `crosshair_name`, `crosshair_path`, `crosshair_set`, `crosshair_file_last_write`, `hud_file_path`, `hud_file_last_write`, `last_hud_poll_time` (the `active_hud_file_path` lambda becomes a module function).
  - Routing: `chat_input_open`, `chat_scope`, `chat_opened_this_frame` (frame-local), `spawn_exit_refused_at_ns`.
  - Controls: `key_mapper`, `prev_action_levels`, `prev_ego_has_body`, `trajectory_preview_key`, `marker_laser_key`, `fov_state`, `fov_rest_seen`, `look_fov_deg`, `preview_cache`, `ballistic_tilt_cache`, `ballistic_tilt_epoch`, the frame-local `wheel_notches`/`wheel_fov_step_in`/`wheel_fov_step_out`.
  - Cameras: `view_mode`, `mouselook_view`, `last_mouselook_view`, `spectate_port`, `look_heading_yaw`, `look_view_pitch`, `spectating`, `watching_cameras`, `spectator_camera`, `spectate`, `last_spectator_ns`, `last_followed_id`, `spectator_look_yaw`, `spectator_wheel_notches`, `fly_active`, `free_fly`, `fly_pose`, `last_fly_ns`, `fly_wheel_notches`, `debug_overlay_visible`, `last_ego_pos_mm`, `last_body_yaw`, `camera_before_killcam`, `replay_follow_started`, `follow_announcement`, `last_follow_target`, `mouselook_swap_failed`, `client_session_unclamped`, `pending_backend_swap` (becomes an output command).
  - Death: `awaiting_respawn`, `had_real_spawn`, `killcam_grace_until_ns`, `automatic_respawn_in_flight`, `ego_had_body_last_frame`, `dismissed_killcam_death_ns`, `shown_killcam_death_ns`, `killcam_shown_at_ns`, `death_zoom` (with its local `DeathZoom` struct), `pending_crater_zoom`, `seen_local_deaths`, `seen_killcam_ends`, `death_respawn_published`, `spawn_release_latched`, `loadout_repick_pending`.
  - Funnel: `app_mode`, `spawn_screen_by_map_key`, `join_funnel`, `server_team`, `seen_forced_team_moves`, `seen_mode_changes`, `pending_spawn_point`, `drag_anchor_px_x/y`, `have_live_pick`, `map_pan_active`, `remembered_spawn`, `pending_loadout`, `pending_loadout_index`, `spawn_pick_refused`, `local_agent_id`, `map_edit_mode`, `loadout_notice` (with its local struct), `client_respawn_delay_s`, `client_reservation_distance_m`.
  - HUD and scene: `bot_suit_memory`, `overview_agents`, the spectator row cache and speed-bar drag, `frame_count`/`fps`/`fps_window_start`, `snapshot_arrival_ns`, `last_snapshot_ns`, `sub_tick_frac_snapshot_ns`, `last_sub_tick_frac`, `seen_replay_saves`, `replay_saved_until`.
  - Stay in app: window, renderer, threads, buffers, `config`, `config_menu`, `loadout_screen`, `key_picker`, tutorial name dialog state, `chat_draft`, `applied_relative_mouse`, `local_window_mode_token`, `pending_window_mode_apply`, `time_scale` (published by app from the request), volume and identity trackers, `tutorial_director`/`tutorial_shell`.
- Existing SDL-free helpers in `src/unbound/app` that the moved code calls, among them: `ego_context`, `sim_input_gate`, `hold_or_toggle`, `fov_input`, `view_cycle`, `view_policy`, `mouselook_pitch`, `mouse_mode`, `mouse_sensitivity`, `killcam`, `local_death`, `death_cause`, `follow_camera_pose`, `preview_overlays`, `ballistic_tilt`, `loadout_notice`, `loadout_config`, `loadout_panel_model`, `hud_state`, `hud_weapon_keys`, `frame_scene`, `replay_label`, `time_scale`, `playback_command`, `connect_progress`, `round_ledger`, `tutorial_shell`, `tutorial_input`, `tutorial_channels`, `launch`. SDL- or ImGui-bound app headers: `binding_capture`, `binding_resolve`, `config_menu`, `key_picker`, `window_mode_apply` (and the .cpp of `loadout_screen` and `shell_panels`).
- `app/session_view.hpp` includes `app/session.hpp`, which pulls net, server, replay, world and audio. `SessionView` (l.61), `LocalPlayerView` (`session.hpp` l.191), `KillCamView`, `LocalDeathView` and the request datums (`RespawnRequest` l.72, `ConstraintRequest`, `SuicideRequest`, `TeamRequest`, `ChatRequest`, `ReplayRequest`, `SpawnReleaseRequest`, `KillCamRequest`, `IdentityRequest`, `PlayerIdentity`) are datums the shell needs without the session stack.
- Shell-level keys are matched through `InputBindings` (`input/input_sampler.hpp`, holds `SDL_Scancode`) and `app/binding_resolve.hpp` (SDL), plus hardcoded `SDL_SCANCODE_*` keys: Escape, Return, F1-F4 (team picks, `SDL_SCANCODE_F1 + (team - 1)`), F3, F5, F8, F11, 1-9 (`SDL_SCANCODE_1 + (i - 1)`), Tab (held, scoreboard) and the shift/alt modifiers. The time-scale, playback and spectator keys are bindings, not hardcoded keys.
- Issues linked in the moved code move with it (`grep -n 'ISSUE' src/unbound/app/main.cpp`); none is closed by this plan.

## Design

### Package and edges

- `//src/unbound/shell`, SDL- and ImGui-free; one `cc_library` per module plus the shared datums.
- New structural assertion 14: `deps(//src/unbound/shell/...)` contains no SDL3 or ImGui label (the external repo names as they appear in `MODULE.bazel`) and no label under `//src/unbound/{app,physics,server,client,net,sync,platform}`. Under `//src/unbound/replay` it may contain only `:status` and `:format`. The assertion fails when the package matches no target.
- Allowed edges (one rules line each; render at target granularity, as `scripts/dependency-graph.sh --check` reports):
  - `shell -> state, kinematics, common, game, world, overview, ui, input, config`;
  - `shell -> audio` (for the `ListenerPose`/`SoundKindVolumes` datums);
  - `shell -> replay` (`:status`, `:format` only; assertion 14);
  - `shell -> render:api` and the other `render:*` datum targets the moved helpers already use (`hud_layout`, `fov`, `view_tuning`, ...);
  - `app -> shell` (covered by `app -> *`) and `tools/scene_viewer -> shell`.
- `replay::Status` (today in `replay/recording_session.hpp`, which pulls the recorder) moves to `src/unbound/replay/status.hpp` (target `replay:status`, deps `replay:format`). `recording_session.hpp` includes it.
- Helpers move with their first user. When a phase moves code that calls an SDL-free app helper, that helper is `git mv`ed to `src/unbound/shell/` in the same phase: same file name, same target name, includes rewritten, `tools/scene_viewer` and app deps repointed. SDL-bound helpers never move; their effects come from routes and commands (below).
- Phase 0 moves the session datums: `src/unbound/shell/session_datums.hpp` (target `:session_datums`) receives `LocalPlayerView`, `PlayerIdentity`, the nine request structs, `KillCamView`, `LocalDeathView`, `SessionView` and the types they hold that live in app (`DeathCause` from `death_cause.hpp`, `ConnectProgress` from `connect_progress.hpp`, both moved by the helper rule). `LocalDeathView` itself moves into `session_datums.hpp`; `LocalDeathTracker` (session-thread logic) stays in `app/local_death.hpp`, which includes the datum. `app/session.hpp` and `app/session_view.hpp` include it; `SessionViewBuilder` stays in `app/session_view.hpp`. `session_datums` depends on state, `render:session_types`, `render:view_state`, `render:ended_round`, `ui:bodiless_kind`, `ui:tutorial_view`, `replay:status` and the moved app datum headers, and not on `sync` (only `SessionViewBuilder::publish` needs `SnapshotBuffer`, and it stays in app).

### The frame datums (phase 0)

```cpp
// src/unbound/shell/keys.hpp
/// \brief An SDL-free key code: numerically SDL_Scancode (app/frame_pump.cpp static_asserts each
///   named constant against SDL).
using KeyCode = std::uint32_t;
inline constexpr KeyCode k_key_unknown = 0;
/// \brief The hardcoded shell keys main.cpp matches today, one constant each, named after the
///   key (k_key_escape, k_key_return, k_key_tab, k_key_f1 .. k_key_f4, k_key_f3, k_key_f5,
///   k_key_f8, k_key_f11, k_key_1 .. k_key_9, k_key_lshift, k_key_rshift, k_key_lalt,
///   k_key_ralt), values equal to SDL3's SDL_SCANCODE_*. No constant for a key nothing reads.
/// \brief Modifier bits of a key event (SDL_KMOD_* values for shift, alt, ctrl, gui).
using KeyMods = std::uint16_t;
/// \brief Mouse buttons (SDL_BUTTON_* values) and their mask bits (SDL_BUTTON_*MASK).
using MouseButton = std::uint8_t;

/// \brief One shell binding resolved to codes: two key slots and a mouse-button mask.
struct ResolvedKey {
    std::array<KeyCode, 2> keys{k_key_unknown, k_key_unknown};
    std::uint32_t mouse_mask = 0;
};
/// \brief Whether `key` is one of the binding's two slots (k_key_unknown never matches).
[[nodiscard]] bool matches(ResolvedKey const& binding, KeyCode key);
/// \brief Whether `button` is in the binding's mouse mask.
[[nodiscard]] bool matchesButton(ResolvedKey const& binding, MouseButton button);

/// \brief Every non-gameplay binding main.cpp resolves today, by its GameConfig field name minus
///   the `bind_` prefix (open_menu, loadout_screen, chat, chat_team, respawn, map, toggle_view,
///   view_first, view_third_1..3, toggle_slice_view, replay_record, replay_save_ring, the
///   spec_* keys, the time-scale and playback keys, screenshot), one ResolvedKey each. The fov_*
///   keys are gameplay actions and stay in InputBindings (sampled into ActionLevels).
struct ShellBindings { /* one ResolvedKey member per binding listed above */ };
```

```cpp
// src/unbound/shell/frame_inputs.hpp
struct KeyEvent { KeyCode key = k_key_unknown; bool down = true; bool repeat = false; KeyMods mods = 0; };
struct MouseButtonEvent { MouseButton button = 0; bool down = true; float x = 0; float y = 0;
                          std::uint8_t clicks = 1;
                          std::optional<Vec3d> world_pick; };  ///< pick_world(x, y), app-resolved
struct MouseMotionEvent { float x = 0; float y = 0; float dx = 0; float dy = 0; };
struct MouseWheelEvent { float notches = 0; float x = 0; float y = 0; };
struct TextInputEvent {};                                ///< only its position matters (chat drop)
struct PixelSizeEvent { int width = 0; int height = 0; };
struct QuitEvent {};
/// \brief Any other window event (focus, window, IME, ...): the shell reads nothing of it, but it
///   keeps its index so `events` stays index-aligned with the pump's raw SDL events and ImGui
///   still sees every event in order.
struct OtherEvent {};
using ShellEvent = std::variant<KeyEvent, MouseButtonEvent, MouseMotionEvent, MouseWheelEvent,
                                TextInputEvent, PixelSizeEvent, QuitEvent, OtherEvent>;

/// \brief What ImGui reported at the end of the last frame (read once at pump time; constant
///   over the event loop exactly as today, since ImGui recomputes it only in NewFrame).
struct ImGuiCapture { bool want_text_input = false; bool want_capture_mouse = false;
                      bool popup_open = false; };

/// \brief The app-owned modal panels' state the shell must see.
struct PanelFlags { bool settings_open = false; bool settings_capturing = false;
                    bool loadout_screen_open = false; bool key_walkthrough_capturing = false;
                    bool key_walkthrough_open = false; bool tutorial_dialog_open = false; };

/// \brief Everything one frame of the shell reads.
struct FrameInputs {
    std::int64_t now_ns = 0;                         ///< steady clock since start
    std::vector<ShellEvent> events;                  ///< this frame's events, SDL order
    ActionLevels levels{};                           ///< sampleActions after the events
    std::vector<bool> held_keys;                     ///< SDL_GetKeyboardState copy, by KeyCode
    std::optional<Vec3d> aim_world;                  ///< the backend's aimWorldPosition
    float display_width = 0; float display_height = 0;
    bool backend_3d = false; bool supports_mouselook = false;
    ImGuiCapture imgui; PanelFlags panels; PanelActions panel_actions;  ///< actions: last frame's
    std::shared_ptr<SessionView const> view;         ///< read once per frame
    GameConfig const* config = nullptr;              ///< app-owned, never null
    ShellBindings const* bindings = nullptr; InputBindings const* input_bindings = nullptr;
    ShellSession const* session = nullptr;           ///< launch constants (below), never null
};

/// \brief Launch-time constants the frame logic reads, built once by main before the loop.
/// \detail Phase 0 holds local_play, replay_mode, tutorial_active, killcam_possible,
///   host_session_unclamped, replay_start_ns/replay_end_ns and free_camera_start_pose. A later
///   phase adds the launch constant its moved code reads in the same commit (the net mode and
///   the map's overview data are expected in phases 5-8), never a field nothing reads.
struct ShellSession { /* the fields above */ };
```

- `FrameInputs` holds the app-owned config, bindings and session as `T const*` documented "never null" (and `stepShell`'s `\pre`), not as references: the datum is built by hand in tests and stays default-constructible and copy-assignable. Decided; not to be revisited when `stepShell` lands.

- `InputBindings` keeps its SDL types in `input/input_sampler.hpp`. Phase 0 moves `struct InputBindings` and `WheelNotches`/`applyWheelNotches`/`wheelDirectionBound` into an SDL-free `input/bindings.hpp` (target `input:bindings`), with `KeyCode`/`std::uint32_t` instead of `SDL_Scancode`/`SDL_MouseButtonFlags` (same numeric values). `input_sampler.hpp` includes it and converts at the SDL boundary. `input/BUILD.bazel` assertion 4 (`input:keymap` SDL-free) is extended to `input:bindings`.
- `app/frame_pump.hpp/.cpp` (app, SDL): `FramePump pumpFrame(...)` polls SDL. It keeps the raw `SDL_Event`s (index-aligned with `FrameInputs::events`), converts each to a `ShellEvent`, resolves `world_pick` through the renderer for every mouse-button event (the same `pick_world` call the handlers make today, now made at pump time from the same last-frame cameras), samples `levels`, `held_keys`, `aim_world` and the ImGui and panel flags. It does not feed ImGui yet (routing decides, below).

### Routing, commands and the frame order

- `routeEvents` (phase 3) returns, per event index, an `EventRoute`:
  - `forward_to_imgui`: false only for the text event right after a chat-opening key, as today.
  - `consumer`: one of `k_quit`, `k_key_walkthrough`, `k_binding_capture`, `k_chat_field`, `k_dialog`, `k_shell`, `k_none`.
  - Optionally one `ShellCommand`.
  App then performs the SDL-bound consumers on the raw event in index order (`ImGui_ImplSDL3_ProcessEvent` when forwarded, the key walkthrough's capture, `feedConfigMenuEvent`) before `ImGui::NewFrame`. Those consumers write only app-owned panel state, which the shell reads next frame. Today the same panels see the event earlier in the frame, but nothing in the shell reads their result in that frame.
- `ShellCommand` is a `std::variant` with one alternative per handler action of today's event loop (the list under Current state), named by the action, e.g. `OpenSettings`, `CloseSettings`, `ToggleLoadoutScreen`, `SelectLoadoutRow{int}`, `OpenChat{ChatScope}`, `ReplayKey{...}`, `TimeScaleKey{...}`, `PlaybackKey{...}`, `CycleWindowMode`, `RespawnKey`, `MapKey`, `SpawnScreenExit{key}`, `SpawnNow`, `KillCamSkip`, `KillCamInteract{...}`, `ToggleFly`, `ToggleDebugOverlay`, `SpectatorKey{SpectatorCommand}`, `ToggleView`, `SelectView{int}`, `SideView`, `MapPress{x, y, pick}`, `MapDrag{x, y}`, `MapRelease{x, y, pick}`, `MapPan{dx, dy}`, `SpectatorClick{x, y}`, `HudPress{x, y}`, `Wheel{notches}`, `Look{dx, dy}`, `AutoTeam`, `Spectate`, `PickTeam{team}`. The gates that decide whether a handler fires (modal owner, repeat, ImGui capture, app mode, tutorial, kill-cam classification via `app::classifyKillCamInput`) move into `routeEvents` unchanged. The action each handler performs moves into the module that owns the state it changes, which consumes the command in `stepShell` order.
- `stepShell` order (each module reads the states of modules before it as updated this frame, and of modules after it as left last frame, which is today's order of the corresponding code):
  1. `updateHotReload`.
  2. `routeEvents`.
  3. `updateFunnel` (screen transitions, team and spawn picks, map screen).
  4. `updateDeath` (death edge, kill-cam, zoom, latches; emits `CameraRequest`).
  5. `updateCameras` (consumes `CameraRequest` and the camera commands).
  6. `updateControls`.
  7. `assembleFrame` (HUD and scene).

  Requests are appended into one `ShellRequests` by every module through `RequestState`.
- Shared screen state: `ScreenState { AppMode app_mode; bool spawn_screen_by_map_key; }` is written by exactly the funnel and death modules (both take `ScreenState&`). Every other module reads it `const&`. This is the one datum two modules write, because today's death and funnel code both move the screen within one frame.
- Where today's code in one module's region reads a value another module's region writes later in the same frame, the read moves with the writer's module, or the value goes into a hand-off field of the earlier module's output. The coder records each such case in the module header's `\detail`. The reviewer checks it against the frame order above.

### Module APIs

Each module header holds its state datum and its update function. The state's members are the locals listed under Current state, with the same names and types, default-initialised from the same expressions (expressions that read launch constants take them from `ShellSession` in a `make<Module>State(ShellSession const&, GameConfig const&)` function).

```cpp
// src/unbound/shell/requests.hpp
/// \brief The cross-thread requests of one frame; each set field is published once at frame end.
struct ShellRequests {
    std::optional<RespawnRequest> respawn; std::optional<TeamRequest> team;
    std::optional<SuicideRequest> suicide; std::optional<IdentityRequest> identity;
    std::optional<ChatRequest> chat; std::optional<ReplayRequest> replay;
    std::optional<PlaybackCommand> playback; std::optional<SpawnReleaseRequest> spawn_release;
    std::optional<KillCamRequest> killcam; std::optional<ConstraintRequest> constraint;
    std::optional<app::TimeScale> time_scale;
};
/// \brief The id counters, one per request kind, each starting at 1.
struct RequestState { std::uint64_t next_respawn = 1, next_team = 1, next_suicide = 1,
    next_identity = 1, next_chat = 1, next_replay = 1, next_playback = 1,
    next_spawn_release = 1, next_killcam = 1, next_constraint = 1; };
/// \brief Stamps `request` with the kind's next id, advances that counter, and stores it in
///   `out` (a second request of the same kind in one frame replaces the first: latest wins, as
///   the SnapshotBuffer did; both ids are consumed). One overload per request kind.
void issue(RequestState& ids, ShellRequests& out, RespawnRequest request);
```

```cpp
// src/unbound/shell/hot_reload.hpp
/// \brief main.cpp's l.523-575 locals: last_hud_lines, hud_layout, last_spectator_hud_lines,
///   spectator_hud_layout, crosshair_name, crosshair_path, crosshair_set,
///   crosshair_file_last_write, hud_file_path, hud_file_last_write, last_hud_poll_ns.
struct HotReloadState { /* those members, same types */ };
/// \brief What the app must apply: the hud domain re-read from disk, to copy into its config.
struct HotReloadOutput {
    std::optional<GameConfig> hud_domain;   ///< app runs copyHudDomainFields(*hud_domain, &config)
    bool spectator_layout_changed = false;  ///< the HUD scrub indices reset (assembly state)
};
/// \brief Today's l.3980-4034, moved.
/// \detail At most once per second (now_ns - last_hud_poll_ns >= 1 s): the active hud file is
///   re-resolved (a changed name resets its stamp); a changed stamp re-reads and parses the hud
///   domain into hud_domain; a changed crosshair file stamp reloads crosshair_set. Every call:
///   the spectator and player HUD lines recomputed from `config`; changed lines re-parse their
///   layout (errors logged and kept in HudLayout::errors); a changed crosshair name re-targets
///   crosshair_path, reloads the set and its stamp. Reads the filesystem; otherwise pure.
[[nodiscard]] HotReloadOutput updateHotReload(HotReloadState& state, std::int64_t now_ns,
                                              GameConfig const& config,
                                              std::string const& config_dir);
```

```cpp
// src/unbound/shell/routing.hpp
struct RoutingState { bool chat_input_open = false; ChatScope chat_scope = ChatScope::k_all;
                      std::optional<std::int64_t> spawn_exit_refused_at_ns; };
struct EventRoute { bool forward_to_imgui = true; RouteConsumer consumer = RouteConsumer::k_none;
                    std::optional<ShellCommand> command; };
/// \brief Classifies every event of the frame, in order (see the plan's routing precedence: quit,
///   key walkthrough, chat field, tutorial dialog, chat open, binding capture, kill-cam
///   classification, then the shell handlers in today's order). Opens/closes the chat field.
/// \detail One route per event, same index. A key repeat never produces a toggle command. An
///   event a modal owner consumes produces no command. Pure apart from `state`.
[[nodiscard]] std::vector<EventRoute> routeEvents(RoutingState& state, FrameInputs const& in,
                                                  ShellState const& shell);
```

```cpp
// src/unbound/shell/controls.hpp
struct ControlsState { KeyMapper key_mapper; ActionLevels prev_action_levels{};
    bool prev_ego_has_body = false; app::HoldOrToggle trajectory_preview_key;
    app::HoldOrToggle marker_laser_key; render::FovControlState fov_state; int fov_rest_seen = 0;
    double look_fov_deg = 0; app::PreviewOverlayCache preview_cache;
    app::BallisticTiltCache ballistic_tilt_cache; std::uint64_t ballistic_tilt_epoch = 0; };
struct ControlsOutput { PlayerInputState input; bool input_live = false; double fov_target_deg = 0;
                        double fov_transition_ms = 0; };
/// \brief This frame's player controls from the action levels, the ego context of the published
///   view and the camera's look state.
/// \detail Today's l.3330-3430 logic: a has_body edge resets the key mapper; FOV edges and holds
///   plus the first-person wheel step; config.fov_deg moving re-seeds the stepped base;
///   weapon-select levels dropped while app_mode != k_playing or the funnel watches; tutorial
///   gates; the hold-or-toggle preview and laser keys; the mouselook yaw/pitch from the camera
///   state in a mouselook view, untouched in side view. input_live false (and input neutral)
///   whenever a modal owns input (sim_input_gate).
[[nodiscard]] ControlsOutput updateControls(ControlsState& state, FrameInputs const& in,
                                            CameraState const& cameras, ScreenState const& screen,
                                            FunnelState const& funnel);
```

```cpp
// src/unbound/shell/cameras.hpp
/// \brief What the death module asks of the cameras this frame.
struct CameraRequest {
    enum class Kind : std::uint8_t { k_none, k_enter_killcam, k_leave_killcam, k_start_death_zoom,
                                     k_end_death_zoom };
    Kind kind = Kind::k_none;
    std::uint64_t killcam_viewer = 0;      ///< k_enter_killcam: the killer to watch first-person
    CameraPose zoom_start{};               ///< k_start_death_zoom
};
struct CameraState { /* the camera locals listed under Current state */ };
struct CameraOutput { std::optional<CameraPose> camera_override; ListenerPose listener;
    bool reset_map_view = false; bool request_backend_3d = false; bool request_backend_swap = false;
    bool relative_mouse = false; std::optional<double> third_person_camera_yaw; };
/// \brief Advances every camera by this frame's camera commands and the death module's request.
/// \detail k_enter_killcam saves the spectator camera (camera_before_killcam) and follows the
///   viewer in first person; k_leave_killcam restores the saved camera; the death zoom pose is
///   driven by ui::death_zoom from zoom_start. Spectator commands apply in pressed order; F5 fly
///   integrates ui::FreeFly; the view keys follow app::view_cycle and the view policy (a
///   free-heading session gates mouselook; the 2D backend asks for the 3D swap on the way in).
///   The listener is the ego's pose, or ui::listenerPose while spectating.
[[nodiscard]] CameraOutput updateCameras(CameraState& state, FrameInputs const& in,
                                         std::span<ShellCommand const> commands,
                                         CameraRequest const& request, ScreenState const& screen,
                                         RequestState& ids, ShellRequests& requests);
```

```cpp
// src/unbound/shell/death.hpp
struct DeathState { /* the death locals listed under Current state, incl. DeathZoom */ };
/// \brief The death edge, the held re-spawn, the kill-cam and the death zoom for one frame.
/// \detail Today's logic, moved: a body last frame and none now publishes the held re-spawn at
///   the remembered spot and loadout after a real spawn; a kill-cam that starts is entered
///   (k_enter_killcam) unless M's spawn screen is up; skip (after app::killCamSkipDelay of the
///   session's respawn delay), SPAWN NOW, K and M leave it; one that ends on its own lands as
///   land_after_death says; a local death count rise with the 3D backend and kill_cam on zooms
///   out (suicide at once, a crater after its replay or the grace); the release latch fires when
///   the held body is ready.
[[nodiscard]] CameraRequest updateDeath(DeathState& state, ScreenState& screen,
                                        FrameInputs const& in,
                                        std::span<ShellCommand const> commands,
                                        FunnelState const& funnel, CameraState const& cameras,
                                        RequestState& ids, ShellRequests& requests);
```

```cpp
// src/unbound/shell/funnel.hpp
struct FunnelState { /* the funnel locals listed under Current state, minus app_mode and
                        spawn_screen_by_map_key (ScreenState) */ };
/// \brief The join funnel and the map/spawn screen for one frame.
/// \detail Today's logic, moved: server team and forced moves adopted from the view; the picker
///   sized to the server's team count, a mode change sending the player back to the team step;
///   team, auto-team and spectate picks; loadout picks (keys 1-9, the screen's Select via
///   PanelActions) with the suit-rule refusal; the press/drag/release spawn gesture with the
///   client-side refusal (spawnPickRefusal against the view's markers); confirm publishes the
///   respawn and returns to play; M and Escape follow ui::spawnScreenExit.
void updateFunnel(FunnelState& state, ScreenState& screen, FrameInputs const& in,
                  std::span<ShellCommand const> commands, DeathState const& death,
                  RequestState& ids, ShellRequests& requests);
```

```cpp
// src/unbound/shell/frame_assembly.hpp
struct AssemblyState { /* the HUD and scene locals listed under Current state */ };
struct FrameAssembly { app::ShellHudInputs hud; app::FrameSceneInput scene; };
/// \brief This frame's HUD inputs and scene input from the view and every module's state.
/// \detail Today's l.4560-4730, moved: fps window, sub-tick bookkeeping, bot suit memory,
///   overview agents, spectator rows and layout choice, the follow announcement, replay label.
///   The caller turns them into HudState/FrameScene with app::buildHudState/buildFrameScene
///   (moved to shell with this phase).
[[nodiscard]] FrameAssembly assembleFrame(AssemblyState& state, FrameInputs const& in,
                                          ShellState const& shell, HotReloadState const& reload);
```

```cpp
// src/unbound/shell/shell.hpp (phase 9)
/// \brief Every module's state.
struct ShellState { HotReloadState reload; RoutingState routing; ScreenState screen;
    FunnelState funnel; DeathState death; CameraState cameras; ControlsState controls;
    AssemblyState assembly; RequestState request_ids; };
/// \brief One frame's results for main to act on.
struct ShellOutputs { std::vector<EventRoute> routes; HotReloadOutput reload; ControlsOutput controls;
    ShellRequests requests; CameraOutput camera; FrameAssembly frame;
    PanelCommands panels;     ///< open/close settings and loadout screen, seed, chat focus
    WindowCommands window;    ///< quit, cycle window mode, backend swap, relative mouse };
/// \brief Builds the initial state from the launch constants (today's initialisers).
[[nodiscard]] ShellState makeShellState(ShellSession const& session, GameConfig const& config);
/// \brief Runs one frame: hot reload, routing, funnel, death, cameras, controls, assembly, in
///   that order, each consuming its own commands from the routes in event order.
/// \pre in.view, in.config, in.bindings, in.input_bindings and in.session are non-null.
[[nodiscard]] ShellOutputs stepShell(ShellState& state, FrameInputs const& in);
```

- `main.cpp` after phase 9:
  1. Pump.
  2. `stepShell`.
  3. Apply routes (ImGui, key walkthrough capture, binding capture) and `reload.hud_domain` (`copyHudDomainFields` into `config`).
  4. Apply window commands (backend swap and window mode at the top of the next frame, as today).
  5. Publish controls (`input_buffer`), each set request, listener pose and tutorial app state.
  6. Begin frame; draw panels from app state plus the shell state (const); collect `PanelActions` for the next frame.
  7. `buildHudState`/`buildFrameScene` from `ShellOutputs::frame`; `drawFrame`.

### Numbers

No new numbers. Every constant the moved code uses (poll interval, kill-cam delays, wheel steps, label timings) moves with it, keeping its source comment, into the module that uses it.

## Acceptance criteria

1. `//src/unbound/shell` exists, and assertion 14 (no SDL, no ImGui, none of app/physics/server/client/net/sync/replay/platform in its deps) is in `scripts/check_structural_deps.sh` and passes. `scripts/dependency-graph.sh --check` passes.
2. After phase 9, `main.cpp`'s frame loop contains: the pump call, `stepShell`, route application, window commands, publishing, panel drawing, `buildHudState`/`buildFrameScene`/`drawFrame`, and nothing else. No `SDL_Event` field is read outside `app/frame_pump.cpp` and the route application. `main.cpp` holds none of the locals listed under Current state as module locals.
3. Each module phase removes its locals from `main.cpp` and adds the module with tests. `main.cpp` builds and runs after every phase.
4. Behaviour is unchanged except for: panel actions taking effect one frame later; requests published at frame end; walkthrough and binding capture and ImGui receiving events after routing within the same frame. Every existing test passes unchanged apart from include paths, moved-target labels and the type conversions the SDL-free `InputBindings` forces (casts between `SDL_Scancode`/`SDL_MouseButtonFlags` and `KeyCode`/`std::uint32_t`, e.g. in `binding_resolve_test`); no expected value changes.
5. `input:bindings` exists without SDL types, and assertion 4 covers it.
6. Every moved SDL-free helper is a `//src/unbound/shell` target with its tests, and `tools/scene_viewer` depends on it there.
7. The session datums live in `shell:session_datums`. `app/session.hpp` and `session_view.hpp` include them; `SessionViewBuilder` stays in app.
8. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests include only `//src/unbound/shell` headers, `//unbound/state` and `//src/unbound/testing`, and drive each module with hand-built `FrameInputs` (a `SessionView` built in the test, a default `GameConfig`, `ShellBindings` with known codes). They assert outputs and the module's public state, never main.cpp.

- `issue`: ids start at 1 per kind and advance independently; a second issue of one kind in a frame replaces the first and consumes both ids; kinds do not share counters.
- `updateHotReload` (temp config dir):
  - Before one second since the last poll, a touched hud file gives no `hud_domain`; after it, a touched file gives one and an untouched file gives none.
  - A changed active-file name re-targets the watch.
  - Changed config HUD lines re-parse the layout on every call; a line with an error keeps the error in `HudLayout::errors`.
  - Changed spectator lines set `spectator_layout_changed`.
  - A layout naming another crosshair loads that set.
- `routeEvents`:
  - Precedence classes:
    - key walkthrough capturing (every key/button goes to `k_key_walkthrough`, no command);
    - chat field open (keys to `k_chat_field`, Escape closes it, no command);
    - tutorial dialog open (keys and mouse to `k_dialog`; Escape still reaches the menu command);
    - chat-open key (opens, and the following text event has `forward_to_imgui` false);
    - binding capture (`k_binding_capture`);
    - kill-cam on (classification: a camera key gives `KillCamInteract`, a skip key after the delay gives `KillCamSkip`, before the delay it is swallowed, K/M do their own job).
  - Repeats never toggle.
  - Escape: on the loadout screen it closes the screen (not the menu); with an ImGui popup or text field open it is left to ImGui; on the spawn screen it gives `SpawnScreenExit`; otherwise `OpenSettings`/`CloseSettings`.
  - With `want_capture_mouse`, map presses give no command.
- `updateControls`:
  - A has_body change resets the key mapper (an edge held across it does not fire twice).
  - Weapon-select levels are dropped off `k_playing` and while watching.
  - A modal sets `input_live` false.
  - Hold-or-toggle: a short press toggles and a long hold holds.
  - FOV: step in/out, the hold zoom, and a re-seed when `config.fov_deg` changes.
  - In a mouselook view yaw/pitch come from the camera state; in side view they are untouched.
- `updateCameras`:
  - `k_enter_killcam` then `k_leave_killcam` restores the spectator camera exactly.
  - `ToggleView` cycles first -> enabled ports -> first.
  - Entering mouselook is refused (and `mouselook_swap_failed` set) in a clamped session.
  - On the 2D backend, ToggleView sets `request_backend_swap`.
  - F5 toggles fly only in 3D and `k_playing`.
  - Spectator commands apply in order.
  - The listener follows the ego when playing and `ui::listenerPose` when spectating.
- `updateDeath`:
  - A death edge after a real spawn issues one held `RespawnRequest` at the remembered spot. No death edge issues nothing.
  - A kill-cam start gives `k_enter_killcam` with the killer, and none while M's spawn screen is up.
  - Skip before the delay does nothing; after it, it lands as `land_after_death`.
  - SPAWN NOW issues `SpawnReleaseRequest` and goes to play.
  - A kill-cam ending on its own lands.
  - Suicide with the 3D backend and kill_cam gives `k_start_death_zoom` at once; a crater zoom waits for the replay end or the grace.
  - A latched release fires when the held body is ready and lapses when nothing waits.
- `updateFunnel`:
  - A team pick issues a `TeamRequest` and advances the step; auto-team adopts the server's answer when it arrives.
  - A mode change with a team the mode lacks returns to the team step.
  - Loadout keys 1-9 pick saved rows; a refused suit rule changes nothing and shows the notice.
  - A press outside the team's zones is refused (no request, `spawn_pick_refused` set); press-drag-release confirms with the drag direction; a plain click faces the map centre.
  - M from play opens the map screen keeping the body, and M again re-broadcasts without a respawn.
  - Escape without a spot nags (`spawn_exit_refused_at_ns`).
- `assembleFrame`:
  - The spectator layout is chosen while watching or in a replay.
  - Sub-tick bookkeeping restarts on a new snapshot.
  - Bot suit memory survives a bot's death.
  - The fps window rolls each second.
- Smoke (`src/unbound/shell/shell_smoke_test.cc`, through `stepShell`): a local session view with no body.
  1. Frames pick a team (`PickTeam`), a loadout (key 1) and a spawn (press/release at a pick inside the zone). Assert one `RespawnRequest` with that point.
  2. The next view has a body: assert `app_mode` is `k_playing` and controls are live.
  3. A view without the body (death): assert a held `RespawnRequest`.
  4. A `SpawnNow` command: assert a `SpawnReleaseRequest`.
- Do not test: constants (poll interval, delays, FOV steps, wheel scales), the field layout of the state datums, `main.cpp`, the SDL pump's conversions beyond one round trip of each `ShellEvent` kind (`app/frame_pump_test.cc`).

## Playtest steps

Each phase's merge repeats these (the orchestrator adds them once as P-SHELL-NN):
- P-SHELL-01 local play, 3D: `./play`. Pick team, loadout and spawn by drag; play; Z cycles views, X returns to side; F5 fly; F3 overlay; N opens the loadout screen and Escape closes it; Escape opens and closes settings; T chat opens without the T in the field; K suicide gives the death zoom-out and a respawn at the remembered spot; M opens the map screen alive and M again closes it without a respawn. Correct: identical to before. Wrong: a key acting twice, a key leaking into the chat field, a respawn without a pick, a camera not restored.
- P-SHELL-02 host plus client with `kill_cam = true`: get killed by the other player. The kill-cam shows the killer in first person; a camera key interacts; after the skip delay any key skips; SPAWN NOW releases. The camera after the kill-cam is the one before it.
- P-SHELL-03 2D backend: `./play` with the 2D renderer. Z swaps to 3D on the way into mouselook; the map screen pick works; the HUD layout file edited on disk reloads within a second.
- P-SHELL-04 replay: `./play --replay FILE`. The viewer is followed in first person; the time-scale and seek keys work; the spectator keys cut cameras.

## Sequencing

Each phase is one merge with several commits that each build and pass `tools/run_tests.sh`. Phases run strictly in order.
0. **Frame.**
   - (a) `input:bindings` without SDL.
   - (b) Package, `keys.hpp` with `ShellBindings`, built by `binding_resolve` in app; main matches shell keys through it.
   - (c) `shell:session_datums` split.
   - (d) `frame_inputs.hpp` and `app/frame_pump`; the event loop iterates `FrameInputs::events` with each handler reading `ShellEvent` fields (mechanical). ImGui is still fed by main's event loop from the raw `SDL_Event` at today's place, not in the pump: feeding it at pump time leaks the chat key's letter into the chat field (P-SHELL-01). Phase 3 moves it behind the routes.
   - (e) Assertion 14.
1. **Requests**: `RequestState`/`ShellRequests`/`issue`; every publish site in main issues into one per-frame `ShellRequests` published at frame end.
2. **Hot reload.**
3. **Routing**: `routeEvents`, `ShellCommand`, `EventRoute`. The handlers in main switch on commands; ImGui, key walkthrough capture and binding capture move behind the routes.
4. **Controls.**
5. **Cameras** (with `CameraRequest` still produced by main's death code).
6. **Death** (now producing `CameraRequest`).
7. **Funnel** (with `ScreenState`).
8. **HUD and scene.**
9. **Aggregate**: `ShellState`, `stepShell`, `makeShellState`; main reduced to the order above; smoke test.

Not parallel with any plan that edits `main.cpp`: PLAN-hold-aim-fire and PLAN-review-cameras edit main.cpp's controls and camera code. They land before phase 4/5 or are rebased onto the moved modules, and the orchestrator orders them with the developer.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no new numbers; moved constants keep theirs).
- [x] No new dependency edge violates MAP.md; no include cycle (`app -> shell`; `shell` reaches no app, SDL, ImGui, physics, server, client, net, sync, replay, platform; assertion 14).
- [x] Simulation invariants in GUIDELINES.md hold (no sim code changes; controls still reach the sim only as `PlayerInputState` through `input_buffer`).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

## Out of scope / follow-ups

- The session threads (`app/session.cpp`, 3,290 lines) as modules over `MatchState`/stats folds: after PLAN-rules-module.
- Replacing `KeyCode`'s SDL numbering by an engine-neutral key enum (only if a second platform layer appears).
