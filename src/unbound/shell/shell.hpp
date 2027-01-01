/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/camera_track.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/controls.hpp"
#include "src/unbound/shell/death.hpp"
#include "src/unbound/shell/frame_assembly.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/hot_reload.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/large_scoreboard.hpp"
#include "src/unbound/shell/match_summary.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/voice_timers.hpp"
#include "src/unbound/ui/poll_panel.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/types.hpp"

// The app shell's frame logic as one aggregate: every module's state in ShellState, and stepShell,
// which runs the modules over one frame's FrameInputs in one fixed order and reports what the app
// must apply (SDL, ImGui, the renderer, the session channels).
namespace unbound::shell {

/// \brief Every module's state, carried from frame to frame.
/// \detail `active_slice` is the vertical plane the ego plays in (side view and the sim's clamp):
///   a leaving mouselook view re-clamps it and, in local play, a published spawn moves it.
struct ShellState {
    HotReloadState reload;
    RoutingState routing;
    ScreenState screen;
    FunnelState funnel;
    DeathState death;
    CameraState cameras;
    ControlsState controls;
    AssemblyState assembly;
    RequestState request_ids;
    MatchSummaryScreenState match_summary;
    LargeScoreboardState large_scoreboard;
    Slice active_slice{};
    CameraTrackState camera_track;  ///< the replay track's release and speed state
    /// The resolved colours for the local viewer: built by makeShellState, refreshed by stepShell
    /// (refreshColorPalette, rebuilt only when the config's colour settings or the viewer change).
    /// Only stepShell writes it; consumers get it as `ColorPalette const&`.
    ColorPalette palette;
    /// The voice timers folded from the published chat ring; stepShell folds it every frame
    /// (foldVoiceTimers, each timer with its speaker's voiceSpeakerTeam: looked up in the published
    /// stats, then among the drawn agents, the local one included while it has a body); the app
    /// reads it through voiceTimerRows.
    VoiceTimerState voice_timers;
};

/// \brief The renderer learns the new active slice (Renderer::onSliceChanged).
struct SliceChanged {
    Slice slice;
};
/// \brief The renderer drops its trails (Renderer::clearTrails).
struct ClearTrails {};
/// \brief The map view resets to the whole-map fit (Renderer::resetMapView).
struct ResetMapView {};
/// \brief A wheel notch for the gameplay camera (Renderer::onMouseWheel).
struct GameplayWheel {
    float notches = 0.0F;
    ViewMode view_mode = ViewMode::k_side;
};
/// \brief A wheel notch for the map view (Renderer::onMapWheel).
struct MapViewWheel {
    float notches = 0.0F;
};
/// \brief A right-button drag of the map view (Renderer::onMapDrag).
struct MapViewDrag {
    float dx = 0.0F;
    float dy = 0.0F;
};
/// \brief Take a screenshot of the next drawn frame (Renderer::requestScreenshot).
struct TakeScreenshot {};
/// \brief One renderer call the frame asks of the app.
using RendererOp = std::variant<SliceChanged, ClearTrails, ResetMapView, GameplayWheel,
                                MapViewWheel, MapViewDrag, TakeScreenshot>;

/// \brief Open the settings menu, seeded from disk.
struct OpenSettingsPanel {};
/// \brief Close the settings menu.
struct CloseSettingsPanel {};
/// \brief Open the loadout screen, seeded from the config.
struct OpenLoadoutPanel {};
/// \brief Close the loadout screen, keeping its working copy.
struct CloseLoadoutPanel {};
/// \brief Select row `row` (1-9) of the open loadout screen.
struct SelectLoadoutPanelRow {
    int row = 1;
};
/// \brief Empty the chat field's draft.
struct ClearChatDraft {};
/// \brief One change of the app-owned panels the frame asks of the app.
using PanelCommand = std::variant<OpenSettingsPanel, CloseSettingsPanel, OpenLoadoutPanel,
                                  CloseLoadoutPanel, SelectLoadoutPanelRow, ClearChatDraft>;

/// \brief What the window and its loop must do.
struct WindowCommands {
    bool quit = false;           ///< leave the frame loop (a QuitEvent was routed to k_quit)
    int window_mode_cycles = 0;  ///< advance config.window_mode this many times (F11, Alt+Enter)
    bool reapply_window_mode = false;  ///< the drawable size differs: re-apply the window mode
    bool relative_mouse = false;       ///< the relative mouse mode this frame wants
};

/// \brief The loadout notice on screen.
struct LoadoutNoticeView {
    std::string text;
    float alpha = 1.0F;    ///< in (0, 1]
    std::string reason;    ///< second line; empty: none
    bool refused = false;  ///< drawn red, else amber
};

/// \brief The SPAWN NOW button (or its countdown) on the spawn screen.
struct SpawnButtonView {
    std::string text;
    bool ready = false;  ///< the held body can be released (the button, not a countdown)
    /// The local team's resolved effect colour (`paletteTeam(palette, team).effect`), the hue the
    /// button takes.
    Color hue{255, 255, 255, 255};
    std::string key_hint;  ///< app::spawnButtonKeyHint
    app::ScreenRect rect;  ///< where it sits on the display
};

/// \brief The labels the app draws over the frame with ImGui, from this frame's shell state.
struct FrameLabels {
    std::optional<std::string> replay_label;  ///< REC or SAVED, when one shows
    bool replay_label_saved = false;          ///< replay_label is the SAVED phase
    std::optional<LoadoutNoticeView> loadout_notice;
    std::optional<std::string> killcam_label;  ///< the KILLCAM label while a kill-cam shows
    /// Set exactly when `heldForRelease(view.local)` holds at the frame top, the session is not
    /// connecting and the app mode is `k_birds_eye_select_spawn`.
    std::optional<SpawnButtonView> spawn_button;
    /// The spawn countdown's remaining hold in seconds while a held-free body counts down.
    std::optional<double> spawn_countdown_s;
    bool spawning_in_flight = false;  ///< a confirmed spawn waits for its first body
    bool spawn_exit_nagging = false;  ///< a refused spawn-screen exit nags
    std::uint8_t chat_own_team = 0;   ///< the viewer's team for the chat colours
    /// The open voice menu, ui::voiceMenuView of RoutingState::voice_menu under the live
    /// availability (the poll state, and the join funnel's role, k_flex when unpicked, when its
    /// mode has roles, else none), with each grid position named by its `bind_voice_*` binding's
    /// primary key, else its secondary; nullopt while closed.
    std::optional<ui::VoiceMenuView> voice_menu;
    /// ui::pollPanelView of the session's poll aged by FrameInputs::now_ns minus its
    /// received_at_ns (floored at 0), with voiceMenuAllowed as menu_reachable and the voice-menu
    /// binding's name (its primary key, else its secondary) as menu_key_name, the voice grid's W
    /// position's name (bind_voice_top_2's primary, else its secondary) as ready_key_name;
    /// nullopt while the voice menu is open or the poll holds nothing.
    std::optional<ui::PollPanelView> poll_panel;
    /// The summary screen's tag to draw: MatchSummaryScreenState::shown when matchSummaryDrawn
    /// holds over this frame's gates (Tab held unless the large scoreboard spent the press, the
    /// large scoreboard, settings, loadout screen, chat, app mode, the after-death view, a running
    /// highlight), else null.
    std::shared_ptr<MatchSummaryTag const> match_summary;
    bool match_summary_focused = false;  ///< MatchSummaryScreenState::focused
    /// Award highlights may start: not a replay session and the match phase is not k_live.
    bool highlights_allowed = false;
    /// SessionView::rewind_first_tick: the live buffer's first world tick (nullopt without one).
    std::optional<TickPoint> rewind_first_tick;
    /// A highlight runs (SessionView::highlight.active): the app draws the way back to the summary.
    bool highlight_hint = false;
    bool large_scoreboard = false;  ///< the large scoreboard draws (LargeScoreboardState::open)
};

/// \brief One frame's results for the app to act on.
/// \detail `frame.hud` points into the ShellState, the FrameInputs' map data and session view;
///   it stays valid until the next stepShell on the same state. `routes` has one entry per event
///   of the frame, in order: whether ImGui sees it and which consumer takes it (from the event's
///   first routing step), with every command the event gave.
struct ShellOutputs {
    std::vector<EventRoute> routes;
    HotReloadOutput reload;
    ControlsOutput controls;
    ShellRequests requests;
    ListenerPose listener;
    FrameAssembly frame;
    std::vector<PanelCommand> panels;
    WindowCommands window;
    std::vector<RendererOp> renderer;
    FrameLabels labels;
};

/// \brief The initial state from the launch constants: the hot reload's layouts parsed from
///   `config` and `session.config_dir`, the controls, the funnel, the cameras (the placeholder
///   body at `session.ego_start_mm`) and the assembly at time 0; the screen in play for the
///   tutorial or a replay, connecting for a joined client, else on the spawn screen; the default
///   active slice; the palette `buildColorPalette(colorSettingsFromConfig(config), viewer)` with
///   the viewer `{nullopt, 0}` (neither the agent nor the team is known before the first view),
///   or `{nullopt, k_spectator_team}` when `session.replay_mode`.
[[nodiscard]] ShellState makeShellState(ShellSession const& session, GameConfig const& config);

/// \brief Runs one frame of the shell.
/// \pre in.view, in.config, in.bindings, in.input_bindings, in.session and every in.map pointer
///   are non-null.
/// \detail The order, each step reading the state the steps before it left this frame and the
///   steps after it as they left the last frame:
///   1. The frame top: the colour palette (refreshColorPalette with colorSettingsFromConfig of
///      in.config and the viewer `{view.local.agent_id, view.local.server_team}` (the local
///      agent's id with or without a body, nullopt while it has none), or
///      `{nullopt, k_spectator_team}` when in.session->replay_mode; rebuilt only when either
///      changed),
///      beginDeathFrame (the kill-cam on screen, the skip delay, the held
///      re-spawn's release), beginFunnelFrame; in.backend_swap clears
///      cameras.pending_backend_swap and runs applyBackendSwap; in.map_changed runs
///      restartFunnelForMapChange (team step, every spawn pick and pending respawn forgotten,
///      spawn screen open); followSessionMap; beginCameraFrame.
///   2. Routing: beginRouteFrame, then last frame's panel actions (applyFunnelPanelActions; a
///      non-empty chat send that `chatLineRated` calls not rated issues its ChatRequest in the
///      field's scope and closes the field without reading or changing routing.chat_cooldown; a
///      rated one that tryChatLine(routing.chat_cooldown, now_ns) accepts does the same; a rated
///      one it refuses issues nothing and leaves the field open; an empty one issues nothing and
///      closes the field), then
///      every event handler by handler (routeEventStep). Between two steps the RouteContext is
///      rebuilt from the live state, so a later handler sees what an earlier one changed (never the
///      frozen routeEvents form); its map_active is funnelPanelsOf(...).map_active and its
///      funnel_key_step is ui::funnelKeyStep over the same funnelPanelsOf result (team ==
///      k_active, role_step), so the step the top-row digits address follows the funnel within a
///      frame: after a team pick in a mode with roles (CTF) the next digit picks a role.
///      ChooseLoadout does nothing on the spawn screen while funnelPanelsOf(...).team is k_active.
///      Each step's commands go, in order, to the death module (applyDeathCommand), the funnel
///      (applyFunnelCommand) and the frame's own actions (panels, chat draft, replay, time-scale
///      and playback keys, window mode, suicide, map view, HUD press, spectator click, scrub end;
///      ToggleSpectatorHud flips AssemblyState::hud_hidden, which beginAssemblyFrame clears again
///      on a frame where the spectator HUD is off),
///      then as one batch to the cameras (applyCameraCommands). The panel flags follow the panel
///      commands within the frame (a loadout key right after N reads the rows openLoadoutScreen
///      seeds, loadoutFromConfig); the binding capture's own effects arrive next frame (the app
///      feeds them the routed events). The kill-cam's camera keys include the free-fly keys
///      (flyKeyCodes of `*in.input_bindings` and `bindings.spec_fly_boost`) only while the
///      spectator camera is in SpectatorMode::k_free_fly; no key counts as a fly key unless bound.
///      A camera key down while a kill-cam is on issues KillCamRequest{k_interact} (which keeps
///      the kill-cam up) into `requests.killcam`.
///      An event routed to RouteConsumer::k_quit (a QuitEvent) sets window.quit.
///   3. After the events: an open voice menu closes when voiceMenuAllowed fails on the live
///      state or its page is no longer ui::voiceMenuOpen under the live availability (a role or
///      poll change; RoutingState::voice_menu_keys kept), judged after the join funnel's view sync
///      so the labels never carry a page that is not open; before the relative mouse mode, the
///      large scoreboard closes by itself (observeLargeScoreboard over Tab held, the app mode, the
///      panels as the events left them, a running highlight, and a summary that
///      observeMatchSummaries opened or replaced in this frame's top); the relative mouse mode
///      (app::wantsRelativeMouse over the panels, the large scoreboard, chat, debug spectate,
///      spectating and the held right button; in debug spectate a view the spectator camera turns
///      counts as looking without the button).
///   4. beginAssemblyFrame (with CameraState::debug_spectate), the HUD pointer (updateHudPointer;
///      a row's follow goes to followFromHud and drops the spectator click), syncFunnelFromView,
///      forgetLostSpot, updateWatching (the last spectator click's cursor ray; the kill-cam request
///      killcamCameraRequest), startWatching; then the look (updateCameraLook, the motion zeroed
///      on a frame that switches the mode: in.applied_relative_mouse differs from the mode step 3
///      wants, which a nullopt always does), the levels with the wheel notches the cameras left
///      and updateControls (the cameras' state; ControlsContext from the cameras' wheel steps, the
///      active slice and debugSpectateRoute, masked_keys = every key RoutingState::voice_menu_keys
///      held at any point of the frame's routing, so a key the menu took and released within one
///      frame is still masked that frame; a key's release unmasks it from the next frame whichever
///      handler consumes the key up), both after updateWatching so the debug-spectate body route is
///      the one of the spectator mode this frame's keys left; then updateDeath, updateListener
///      (with updateDeath's request and, while no kill-cam is on, the death cam's pose; before it,
///      a death cam not from_top and without a rise gets rise =
///      app::deathCamRise(map, start, this frame's top view, FrameInputs::map.max_terrain_mm),
///      start unchanged), endFunnelFrame. "The death cam's pose" is nullopt without
///      death.death_cam, else ui::deathCamPose(rise, top view, ego, now - started_ns, remaining
///      hold): rise is ui::topDeathCamRise(top view) when death_cam.from_top, else
///      death_cam.rise (ui::openDeathCamRise(death_cam.start) were it not built); the top view is
///      this frame's (ui::topViewPose of the window aspect and the fov target, so it moves when
///      either changes); death_cam.rise is built once, on the death cam's first frame, and keeps
///      its back-off, travel start and arc control, while its travel ends at this frame's top
///      view; the remaining hold is view.local.spawn_hold_left, one physics
///      tick less when the body holds until release (it keeps one tick while ready), floored at 0,
///      and nullopt unless spawnHeld(view.local); ego is app::followCameraPose of the local body
///      (first person in k_first, the mouselook port's third-person rig in k_third, the cameras'
///      look), nullopt in k_side or without a body. death.death_cam_posed is whether that pose (at
///      agent fraction 1) has a value, set before beginAssemblyFrame and again after
///      updateDeath; it gates the spectator HUD, the cameras' spectating, the voice menu, the
///      summary's after-death view and the chat team.
///   The summary screen (observeMatchSummaries) is folded last in the frame top, before routing;
///   ToggleMatchSummary and CloseMatchSummary apply toggleMatchSummary / closeMatchSummary, and
///   panels.match_summary_focused follows the screen's focus for routing, the relative mouse and
///   the controls. ToggleLargeScoreboard applies toggleLargeScoreboard, and
///   panels.large_scoreboard_open follows LargeScoreboardState::open for routing, the relative
///   mouse, the look and the controls. While the large scoreboard is open neither the Tab board nor
///   the summary draws. Last frame's PanelActions::highlight_pick issues KillCamRequest{0,
///   k_highlight, agent, tick} with the panel actions; LeaveHighlight issues KillCamRequest{0,
///   k_skip}; highlightCameraRequest runs every frame and feeds updateWatching when
///   killcamCameraRequest gives k_none. Release: in a replay (`session.replay_mode`) with
///   `session.camera_track` set, a routed SpectatorKey, ToggleView or SelectView among a routing
///   step's commands, a HUD player-row follow, a spectator step that left a follow, flight or top
///   view for free fly
///   (`state.cameras.moved_to_free_fly`), or an issued playback command of kind k_faster, k_slower,
///   k_reset or k_set_speed
///   (`requests.playback` as steps 1-4 leave it, before step 5's track) sets
///   `state.camera_track.released` for the rest of the session, taking effect in the same frame
///   (no shot, no speed command). k_toggle_pause, k_jump_by and k_jump_to do not release.
///   While `view.replay_playback.active` is false, ToggleView, SelectView and the playback
///   commands k_faster, k_slower and k_reset still release; a spectator-next key does not.
///   5. updateHotReload (a changed spectator layout ends the HUD drags at once; a drag also ends
///      in updateHudPointer once the drawn layout's origin is another one: a re-parsed player
///      layout, a view switch between the spectator and the player layout, a hidden or shown
///      HUD); advanceSubTick at the
///      frame's time scale (or `in.sub_tick_override` clamped to [0, 1] when set, without
///      reading or updating the remembered sub-tick fraction, so a later unset frame continues
///      from the last unset frame's); in a replay with active playback and `session.camera_track`
///      set and not released, a `trackPovAgent` X at `displayedRecordingNs(view.replay_playback,
///      sub_tick_frac)` puts the spectator camera in `followInstant(X, k_first)` unless it already
///      follows X in first person (this is not a release); stepSpectatorCamera toward the follow
///      camera on its target (followCameraPose), with fly_keys = flyInputFromLevels of the frame's
///      `controls.levels` (after every mask) and boost bindingHeld(spec_fly_boost, held keys,
///      mouse buttons); while `session.replay_mode` or a live rewind plays
///      (`view.replay_playback.active && live`) every action bound to a held playback key
///      (heldPlaybackKeys) is dropped from those levels first, otherwise (a live watcher without
///      rewind) a key bound to both a playback binding and a move action still flies; and with
///      move_leaves_follow false in debug spectate, the kill-cam, the death cam and a highlight,
///      true otherwise; when `in.knowledge_for` is set, the frame's
///      knowledge becomes `in.knowledge_for(knowledgePovAgent(...))` of the stepped cameras;
///      then, when `in.round_knowledge_for` is set, the frame's round knowledge becomes
///      `in.round_knowledge_for(<the frame's knowledge>)`, called once per frame; the
///      announce and event-log feeds; AssemblyContext::death_cam_pose = the death cam's pose at
///      the frame's sub_tick_frac, and while it has a value and no kill-cam is on the listener
///      moves there (position, facing its yaw, no velocity or agent); assembleFrame
///      (context.match null: the app fills the match HUD view in), then, in a replay with active
///      playback
///      (`view.replay_playback.active`) and `session.camera_track` set and not released
///      (`state.camera_track.released`), a track shot
///      (`cameraTrackShot` at `displayedRecordingNs(view.replay_playback, sub_tick_frac)`, default
///      FOV the controls' `fov_target_deg`) sets the scene's `camera_override`, `fly_active =
///      true`, `follow_first_person = false`, look yaw and pitch from the pose, `fov_target_deg`
///      and `fov_transition_ms = 0`; and, unless the playback is paused or a playback command was
///      already issued this frame, a PlaybackCommand{0, k_set_speed, 0, w} with w =
///      `trackSpeedPercent` at `displayedRecordingNs(view.replay_playback, sub_tick_frac)` when w
///      differs from both the view's percent and `state.camera_track.last_speed_sent` (which then
///      becomes w; it resets to nullopt in a frame whose view percent equals w). The speed command
///      does not depend on a shot: it is issued whether or not `cameraTrackShot` returns one
///      (before the first camera key, on a `pov` key, with the follow agent absent). A release
///      (`state.camera_track.released`, set in the Release paragraph above) stops both the shot
///      and the speed command regardless of `view.replay_playback.active`; the death prompt; the
///      labels (voice_menu: the menu as the frame ends it, its rows by the poll's availability;
///      poll_panel while it is closed). The hit marker is the app's (its duration lives in the
///      ImGui-bound render:hud_overlay_tuning).
///   Every spawn the funnel or death publishes re-points the slice (local play), clears the
///   trails and re-seeds the look; an opened spawn screen resets the map view: each as a
///   RendererOp in the order it happened. Requests of every step go into `requests` (a
///   SayVoiceLine issues VoiceRequest{0, call} into requests.voice, a SendPollAction
///   PollActionRequest{0, action} into requests.poll); a
///   time-scale key changes the time scale from in.time_scale and reports it there.
///   Reads a value a later step writes: the death module's kill-cam flags as beginDeathFrame set
///   them for the whole of routing; the routing context's `over_hud_action` from last frame's
///   spectator_hud_active, spectator rows and drawn layout; the HUD pointer from last frame's
///   spectator rows and drawn layout; the HUD pointer and assembly's spectator layout from last
///   frame's death state (beginAssemblyFrame); the panel actions against last frame's
///   syncFunnelFromView; in.aim_world from last frame's cameras and slice; the routing context's
///   `spectating` from CameraState::spectating as last frame's updateWatching left it, so it lags
///   one frame: on the frame the local player starts watching (the first frame of a replay, or
///   the first frame whose view is bodiless with bodiless_kind k_watching) the spectator keys and
///   spectator clicks are not routed yet; they are from the next frame on.
///   Playback keys: each routed PlaybackKey issues a PlaybackCommand{0, kind, value_ns} into
///   requests.playback: k_faster, k_slower, k_reset and k_toggle_pause give the same-named
///   PlaybackCommandKind with value 0; k_back gives k_jump_by -j and k_forward k_jump_by +j, j =
///   k_jump_long_ns with `shift` held, else k_jump_short_ns; k_start gives k_jump_to the start
///   (the view's replay_playback.start_ns while a live rewind plays outside a replay, else
///   session.replay_start_ns); k_end gives k_jump_to the end (INT64_MAX while a live rewind plays
///   outside a replay, else session.replay_end_ns).
///   Track scoreboard: while session.replay_mode, session.camera_track, replay playback active and
///   the track not released, it sets AssemblyContext::track_scoreboard to
///   trackScoreboardShown(track, displayed recording time) before assembling the frame, so the
///   scoreboard shows whatever the Tab key and the chat field, but not over the open large
///   scoreboard. A playback command that releases
///   the track (k_faster, k_slower, k_reset, k_set_speed) is judged first, so the board drops on
///   that same frame; a released track, or a frame without playback, leaves track_scoreboard
///   false and the board shows only while Tab is held (not by a press the large scoreboard spent).
[[nodiscard]] ShellOutputs stepShell(ShellState& state, FrameInputs const& in);

/// \brief The agent whose first person the drawn shot shows, for whose side knowledge filters
///   the enemies.
/// \detail While a camera track drives the camera (`session.replay_mode`, `session.camera_track`
///   set, `!track_state.released` and `playback.active`): `trackPovAgent(*session.camera_track,
///   displayedRecordingNs(playback, sub_tick_frac))`, so nullopt on any non-`pov` key (chase,
///   pose, ...) whatever the spectator camera's follow state. Otherwise
///   `firstPersonFollowTarget(cameras)`. stepShell reads it after the frame's spectator camera
///   step, so the first frame of a first-person stretch and the first frame after it use that
///   frame's camera. Pure.
[[nodiscard]] std::optional<std::uint64_t> knowledgePovAgent(CameraState const& cameras,
                                                             CameraTrackState const& track_state,
                                                             ShellSession const& session,
                                                             PlaybackView const& playback,
                                                             double sub_tick_frac);

}  // namespace unbound::shell
