/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/ui/funnel_keys.hpp"
#include "src/unbound/ui/spawn_screen_exit.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/player_role.hpp"

// Input routing: which modal owner consumes each window event of a frame, whether ImGui sees it,
// and which shell action (a ShellCommand) it asks for. The router only classifies; the code that
// owns the state an action changes performs it.
namespace unbound::shell {

/// \brief Who consumes an event.
enum class RouteConsumer : std::uint8_t {
    k_none,             ///< nobody past ImGui (or not even ImGui, see EventRoute)
    k_quit,             ///< the window's close request
    k_binding_capture,  ///< the settings menu's keybind capture (app feeds it the raw event)
    k_chat_field,       ///< the open chat field (ImGui's text field has it)
    k_dialog,           ///< an open tutorial dialog (ImGui has it)
    k_shell,            ///< the shell's own handlers
};

/// \brief One spectator camera key (the ten `bind_spec_*` bindings).
enum class SpectatorCommandKind : std::uint8_t {
    k_next_team_1,
    k_next_team_2,
    k_prev_team_1,
    k_prev_team_2,
    k_top,
    k_first_person,
    k_third_person,
    k_freelook,
    k_toggle_free,
    k_next,
};

/// \brief A spectator camera key press and whether Shift was held with it.
struct SpectatorCommand {
    SpectatorCommandKind kind = SpectatorCommandKind::k_next;
    bool shift = false;
};

/// \brief One of the eight playback keys (the four time-scale bindings and the four replay seek
///   bindings) while a replay or a live rewind buffer plays.
enum class PlaybackKeyKind : std::uint8_t {
    k_faster,
    k_slower,
    k_reset,
    k_toggle_pause,
    k_back,
    k_forward,
    k_start,
    k_end,
};

/// \brief Escape closed the open chat field: nothing is sent and the draft is discarded.
struct CloseChat {};
/// \brief A chat key opened the chat field for `scope` with an empty draft.
struct OpenChat {
    ChatScope scope = ChatScope::k_all;
};
/// \brief Leave the after-death view (the kill-cam) for where the death lands.
struct KillCamSkip {};
/// \brief M during the after-death view: dismiss the kill-cam and open the spawn screen as M's.
struct KillCamMapKey {};
/// \brief A key that skips and asks for the release: release the held body when it is ready,
///   otherwise leave the view for held play and latch the release.
struct KillCamSkipAndRelease {
    /// Set for a fresh press (a key down that is not a repeat) of the respawn binding
    /// ShellBindings::respawn: the death cam ends.
    bool cut_death_cam = false;
};
/// \brief SPAWN NOW during the after-death view: release the held body.
struct KillCamSpawnNow {};
/// \brief A camera interaction during a kill-cam: tell the session thread.
struct KillCamInteract {};
/// \brief Release the held body now (SPAWN NOW outside the after-death view).
struct SpawnNow {};
/// \brief Latch the release until the held body is ready.
struct LatchSpawnRelease {
    /// Set for a fresh press (a key down that is not a repeat) of the respawn binding
    /// ShellBindings::respawn: the death cam ends.
    bool cut_death_cam = false;
};
/// \brief Escape on the open loadout screen: close it, keeping its working copy.
struct CloseLoadoutScreen {};
/// \brief M or Escape on the spawn screen: close, confirm or nag (ui::spawnScreenExit).
struct SpawnScreenExit {
    ui::SpawnScreenExitKey key = ui::SpawnScreenExitKey::k_escape;
};
/// \brief Open the settings menu, seeded from disk.
struct OpenSettings {};
/// \brief Close the settings menu.
struct CloseSettings {};
/// \brief Open the loadout screen (seeded from the config) or close it.
struct ToggleLoadoutScreen {};
/// \brief The summary key: cycle the summary screen (toggleMatchSummary).
struct ToggleMatchSummary {};
/// \brief Escape on the focused summary screen: close it (closeMatchSummary).
struct CloseMatchSummary {};
/// \brief Leave the running highlight replay for live.
struct LeaveHighlight {};
/// \brief Shift+Tab on the closed large scoreboard, Tab or Escape on the open one:
///   toggleLargeScoreboard. `by_tab` is false for Escape.
struct ToggleLargeScoreboard {
    bool by_tab = true;
};
/// \brief Keys 1-9 on the open loadout screen: select row `row` (1-9) and choose its loadout.
struct SelectLoadoutRow {
    int row = 1;
};
/// \brief Take a screenshot of the next drawn frame.
struct Screenshot {};
/// \brief A replay key: ask the session thread to toggle the recording or save the ring.
struct ReplayKey {
    ReplayRequestKind kind = ReplayRequestKind::k_toggle_recording;
};
/// \brief A time-scale key of local play: apply `command` to the time scale.
struct TimeScaleKey {
    app::TimeScaleCommand command = app::TimeScaleCommand::k_reset;
};
/// \brief A playback key while a replay or a live rewind buffer plays; `shift` held picks the
///   long seek.
struct PlaybackKey {
    PlaybackKeyKind kind = PlaybackKeyKind::k_faster;
    bool shift = false;
};
/// \brief F11 or Alt+Enter: advance the configured window mode.
struct CycleWindowMode {};
/// \brief The window's drawable size differs from the applied one: re-apply the window mode.
struct WindowResized {};
/// \brief The tutorial's K: ask for a suicide.
struct SuicideKey {};
/// \brief K (or Enter on the spawn screen) outside the tutorial: release, suicide or confirm the
///   remembered spot.
struct RespawnKey {};
/// \brief M: open the map screen from play, or try to leave it.
struct MapKey {};
/// \brief F5 in play: toggle the debug spectate (the spectator cameras and HUD on the player's own
///   match while the body keeps playing).
struct ToggleDebugSpectate {};
/// \brief F3 in play: toggle the debug overlay.
struct ToggleDebugOverlay {};
/// \brief A spectator camera key.
struct SpectatorKey {
    SpectatorCommand command;
};
/// \brief The toggle-view key: the next mouselook view (or the last one from the side view).
struct ToggleView {};
/// \brief The spectator's HUD hide/show key (bind_spec_hud): flips AssemblyState::hud_hidden.
struct ToggleSpectatorHud {};
/// \brief A direct view key: view `view` (0 first person, 1-3 the third-person ports).
struct SelectView {
    int view = 0;
};
/// \brief The side-view key: drop to the side view, or swap the backend when already there.
struct SideView {};
/// \brief Keys 1-9 or the keypad loadout keys: choose saved loadout `index` (1-9).
struct ChooseLoadout {
    int index = 1;
};
/// \brief A team key of the funnel: ask for team `team` (0 is MERC, the teamless modes' team).
struct PickTeam {
    std::uint8_t team = 0;
};
/// \brief The Auto digit (ui::k_auto_team_digit) or button on the team step of a team mode: ask
///   the server to pick a team.
struct AutoTeam {};
/// \brief A role digit (ui::roleDigit) or button on the role step: pick `role` for the current
///   team.
struct PickRole {
    PlayerRole role = PlayerRole::k_flex;
};
/// \brief The spectate digit (ui::k_spectate_digit) or button on the team step: ask to spectate.
struct Spectate {};
/// \brief The wheel on the spawn screen: zoom the map view.
struct MapWheel {
    float notches = 0.0F;
};
/// \brief The wheel anywhere else: bound actions, camera dolly or FOV step.
struct Wheel {
    float notches = 0.0F;
};
/// \brief A left click for the spectator camera at window pixel (`x`, `y`).
struct SpectatorClick {
    float x = 0.0F;
    float y = 0.0F;
};
/// \brief A left press on the spectator HUD at window pixel (`x`, `y`).
struct HudPress {
    float x = 0.0F;
    float y = 0.0F;
};
/// \brief The right button went down on the spawn screen: start panning the map.
struct MapPanStart {};
/// \brief The right button went up: stop panning the map.
struct MapPanEnd {};
/// \brief A left press on the spawn screen at (`x`, `y`) over `pick` (the event's world_pick).
struct MapPress {
    float x = 0.0F;
    float y = 0.0F;
    std::optional<Vec3d> pick;
};
/// \brief The left release that ends a live spawn drag at (`x`, `y`) over `pick`.
struct MapRelease {
    float x = 0.0F;
    float y = 0.0F;
    std::optional<Vec3d> pick;
};
/// \brief A motion while the map pans, by (`dx`, `dy`) pixels.
struct MapPan {
    float dx = 0.0F;
    float dy = 0.0F;
};
/// \brief The left button went up: end any spectator HUD scrub.
struct ScrubRelease {};
/// \brief The voice menu said `call`: the shell issues VoiceRequest{0, call}.
struct SayVoiceLine {
    VoiceCall call;
};
/// \brief The voice menu chose a poll action: the shell issues PollActionRequest{0, action}.
struct SendPollAction {
    PollAction action;
};

/// \brief One shell action an event asks for.
using ShellCommand = std::variant<
    CloseChat, OpenChat, KillCamSkip, KillCamMapKey, KillCamSkipAndRelease, KillCamSpawnNow,
    KillCamInteract, SpawnNow, LatchSpawnRelease, CloseLoadoutScreen, SpawnScreenExit, OpenSettings,
    CloseSettings, ToggleLoadoutScreen, SelectLoadoutRow, Screenshot, ReplayKey, TimeScaleKey,
    PlaybackKey, CycleWindowMode, WindowResized, SuicideKey, RespawnKey, MapKey,
    ToggleDebugSpectate, ToggleDebugOverlay, SpectatorKey, ToggleView, ToggleSpectatorHud,
    SelectView, SideView, ChooseLoadout, PickTeam, AutoTeam, PickRole, Spectate, MapWheel, Wheel,
    SpectatorClick, HudPress, MapPanStart, MapPanEnd, MapPress, MapRelease, MapPan, ScrubRelease,
    SayVoiceLine, SendPollAction, ToggleMatchSummary, CloseMatchSummary, LeaveHighlight,
    ToggleLargeScoreboard>;

/// \brief The router's own state: the chat field and the voice menu.
/// \detail `chat_opened_this_frame` is frame-local (beginRouteFrame clears it): set when a chat
///   key opened the field, it keeps the rest of the frame's text events from ImGui.
struct RoutingState {
    bool chat_input_open = false;
    ChatScope chat_scope = ChatScope::k_all;
    bool chat_opened_this_frame = false;
    /// The open voice menu page's path (ui/voice_menu.hpp); nullopt while closed.
    std::optional<std::string> voice_menu;
    /// The keys the voice menu took (its open key and every letter it captured), each removed on
    /// its key up; updateControls masks their actions (dropKeyLevels) meanwhile.
    std::vector<KeyCode> voice_menu_keys;
    /// \brief The local sender's copy of its chat rate state (world/chat_rate.hpp), judged with
    ///   tolerance 0 at FrameInputs::now_ns; read by the app to grey the chat field.
    ChatCooldown chat_cooldown;
};

/// \brief What the router reads besides the event and the frame: the live panel flags and the
///   other shell state its gates test, as of the moment the event is routed.
/// \detail `over_hud_action` and `over_spawn_button` describe the routed event: whether a left
///   press lies on a control of the HUD layout last drawn (drawnHudLayout; always false while
///   spectator_hud_active is false) or on the shown SPAWN NOW button (false for any other
///   event). `relative_mouse` is whether the window holds the mouse in relative mode.
///   `view_keys_allowed` and `slice_toggle_allowed` are the tutorial and view-policy gates of
///   the view keys and the side-view key; `funnel_input_live` is ui::funnelInputLive of the join
///   funnel; `map_active` is ui::FunnelPanels::map_active of the funnel: a left press on the spawn
///   screen picks a spawn. The two binding sets are the kill-cam's key sets (killcam_bindings) and
///   the in-play release sets (play_release_bindings), never null.
///   Terms the handler list of routeEventStep uses: "in play" is app_mode == k_playing, "on the
///   spawn screen" is k_birds_eye_select_spawn, "connecting" is k_connecting; "a mouselook
///   backend" is in.supports_mouselook; "in a replay" is session->replay_mode, "the tutorial"
///   session->tutorial_active, "local play" session->net_mode == k_local; "the body is ready" is
///   spawn_release_ready; "no kill-cam shown" tests killcam_on only; "any playback" is
///   replay_playback_active; "the after-death view" is killcam_on alone (the death cam routes as
///   play); "ImGui wanting the mouse" is in.imgui.want_capture_mouse and "ImGui text input" is
///   in.imgui.want_text_input. "No panel open" and "neither panel open" both mean
///   panels.settings_open and panels.loadout_screen_open are both false.
///   panels.tutorial_dialog_open and panels.large_scoreboard_open are never among these panels:
///   the first acts in k_start and k_large_scoreboard, the second in k_large_scoreboard only.
struct RouteContext {
    PanelFlags panels;
    AppMode app_mode = AppMode::k_playing;
    bool killcam_on = false;  ///< a kill-cam is on screen (not dismissed this frame)
    /// The death cam shows its own pose (DeathState::death_cam_posed); its own-view phase does not
    /// count.
    bool death_cam_active = false;
    bool spawn_button_shown = false;    ///< the local body is held for SPAWN NOW (button shown)
    bool body_waiting = false;          ///< a body waits: held, or the death's answer is pending
    bool killcam_skip_allowed = false;  ///< the after-death view has shown for its skip delay
    bool spawn_release_ready = false;   ///< the held body can be released now
    bool over_hud_action = false;
    bool over_spawn_button = false;
    /// A button press lands inside the spawn screen's funnel column (its panels, the compact
    /// scoreboard and Settings), whatever input flags its windows carry.
    bool over_funnel_column = false;
    bool relative_mouse = false;
    bool spectating = false;      ///< the local player watches; stepShell: as of last frame
    bool debug_spectate = false;  ///< F5's debug spectate is on (CameraState::debug_spectate)
    bool replay_playback_active = false;
    bool live_playback = false;
    bool view_keys_allowed = true;
    bool slice_toggle_allowed = true;
    bool funnel_input_live = false;
    bool map_active = false;
    /// ui::funnelKeyStep(panels.team == ui::PanelState::k_active, panels.role_step) of the
    /// funnel's funnelPanelsOf: the step the top-row digits address in k_funnel_keys.
    ui::FunnelKeyStep funnel_key_step = ui::FunnelKeyStep::k_loadout;
    bool have_live_pick = false;
    bool map_pan_active = false;
    /// The tutorial lets the map key (MapKey, SpawnScreenExit) and the spawn screen's loadout
    /// digits 1-9 (ChooseLoadout) through: its map gate is open or it is completed; false outside
    /// a tutorial. The team, auto-team, role and spectate digits never act in a tutorial, and the
    /// funnel panel's team, Auto and spectate clicks are neither drawn nor applied there.
    bool tutorial_map_screen = false;
    /// The tutorial lets the loadout screen key (ToggleLoadoutScreen) and the keypad loadout keys
    /// (ChooseLoadout) through: its loadout_screen gate is open or it is completed; false outside
    /// a tutorial.
    bool tutorial_loadout_screen = false;
    /// A highlight replay runs (SessionView::highlight.active).
    bool highlight_active = false;
    std::uint8_t team_count = 0;  ///< the server's team count (0: a teamless mode)
    int window_width = 0;         ///< the window's applied drawable width in pixels
    int window_height = 0;        ///< the window's applied drawable height in pixels
    /// What the voice menu offers this frame: the poll entries (ui::voiceMenuAvailability of the
    /// session's poll state) and the speaker's role.
    ui::VoiceMenuAvailability voice_availability;
    app::KillCamBindings const* killcam_bindings = nullptr;
    app::KillCamBindings const* play_release_bindings = nullptr;
};

/// \brief Where routing an event stands: the next handler to try, in today's handler order.
enum class RouteStage : std::uint8_t {
    k_start,
    k_voice_menu,
    k_chat_open,
    k_chat_open_after_skip,
    k_binding_capture,
    k_large_scoreboard,
    k_killcam,
    k_killcam_repeat,
    k_voice_menu_open,
    k_spawn_release,
    k_loadout_escape,
    k_summary_escape,
    k_spawn_screen_escape,
    k_open_menu,
    k_loadout_screen,
    k_summary_key,
    k_loadout_rows,
    k_screenshot,
    k_replay_keys,
    k_time_scale,
    k_playback,
    k_window_mode,
    k_pixel_size,
    k_tutorial_respawn,
    k_respawn,
    k_map,
    k_fly,
    k_spectator_keys,
    k_view_keys,
    k_side_view,
    k_debug_overlay,
    k_funnel_keys,
    k_keypad_loadout,
    k_wheel,
    k_button_down,
    k_spawn_drag_release,
    k_right_release,
    k_left_release,
    k_map_pan,
    k_end,
};

/// \brief The outcome of routing one event from one stage: up to the first handler that fires.
/// \detail `forward_to_imgui` and `consumer` describe the event and are meaningful on the step
///   from k_start only. `commands` are the firing handler's actions in order (one handler can ask
///   for several, e.g. two spectator keys bound to one key). `resume` is the stage to route the
///   same event from once the commands are performed (later handlers then read the state those
///   commands left), nullopt when the event is done.
struct RouteStep {
    bool forward_to_imgui = true;
    RouteConsumer consumer = RouteConsumer::k_none;
    std::vector<ShellCommand> commands;
    std::optional<RouteStage> resume;
};

/// \brief Everything routing decided for one event.
struct EventRoute {
    bool forward_to_imgui = true;
    RouteConsumer consumer = RouteConsumer::k_none;
    std::vector<ShellCommand> commands;
};

/// \brief `event` as the kill-cam rules see it: key downs and ups (scancode, repeat, Alt), button
///   presses and releases (left, right, middle, any other as k_other), motion and the wheel;
///   nullopt for every other event.
[[nodiscard]] std::optional<app::KillCamInputEvent> killCamInputEvent(ShellEvent const& event);

/// \brief Whether the voice menu may be open: app_mode k_playing; not in a replay
///   (in.session->replay_mode) and no playback (replay_playback_active, live_playback); not
///   spectating and not in debug spectate; no kill-cam (killcam_on) and no death cam
///   (death_cam_active); no panel open (settings, loadout screen), the summary screen not focused
///   (panels.match_summary_focused) and no tutorial dialog; the chat field closed
///   (state.chat_input_open). Pure.
/// \pre in.session is non-null.
[[nodiscard]] bool voiceMenuAllowed(RoutingState const& state, FrameInputs const& in,
                                    RouteContext const& context);

/// \brief Starts a frame's routing: clears `state.chat_opened_this_frame`.
void beginRouteFrame(RoutingState& state);

/// \brief Routes `event` from `from` up to and including the first handler that fires.
/// \pre in.session and in.bindings are non-null; context.killcam_bindings and
///   context.play_release_bindings are non-null.
/// \detail The handlers, in order (each `continue`s to the next unless it says it ends the event):
///   - k_start: first, a key up removes its key from voice_menu_keys, whichever later handler
///     (chat field, dialog, ...) consumes it. A QuitEvent goes to k_quit and ends. A
///     text event after a chat key opened the field this frame has forward_to_imgui false, consumer
///     k_none, and ends. An open chat field takes key downs and ups, text and
///     button downs (k_chat_field); Escape down closes it (chat_input_open false, CloseChat). An
///     open tutorial dialog takes the same kinds except an Escape down (k_dialog, no command).
///   - k_voice_menu: a key up goes on (k_start already released it). While the
///     menu is open: a repeat key down whose key is in voice_menu_keys ends the event (no
///     command), any other repeat goes on; a non-repeat Escape down closes the menu and ends the
///     event; a non-repeat key down whose voiceMenuKeyOf(key, in.bindings->voice_grid) gives a
///     key that stepVoiceMenu (called with the open path and context.voice_availability) turns
///     into VoiceMenuDescend moves the menu to its path,
///     adds the key to voice_menu_keys and ends, into VoiceMenuSay gives SayVoiceLine{call}, closes
///     the menu, adds the key and ends, and into VoiceMenuAct gives SendPollAction{action},
///     closes the menu, adds the key and ends; any other
///     non-repeat key down (no voiceMenuKeyOf key, or VoiceMenuMiss, which includes every key
///     on a page no longer voiceMenuOpen under context.voice_availability) closes the menu and goes
///     on. Button,
///     motion, wheel and text events go on and leave the menu as it is. Captured events have
///     consumer k_shell. A key is added to voice_menu_keys at most once.
///   - k_chat_open: a chat or team-chat key down, outside a replay and with no
///     settings menu or loadout screen open. During the after-death view the press goes through
///     classifyKillCamInput (no HUD, no button, body_held = body_waiting): anything but k_skip ends
///     the event without a command, k_skip gives KillCamSkip and resumes at k_chat_open_after_skip,
///     which opens the field (chat_input_open, chat_scope, chat_opened_this_frame set; OpenChat)
///     and ends.
///   - k_binding_capture: while the settings menu captures a binding, a key down, button down or
///     wheel goes to k_binding_capture and ends.
///   - k_large_scoreboard: with panels.large_scoreboard_open: Tab down without Alt, or Escape
///     down, ends the event, giving ToggleLargeScoreboard unless a repeat; a button press or a
///     wheel event ends it without a command (ImGui still gets it). While closed: a non-repeat
///     Tab down with Shift and without Alt or a GUI key, in play, outside the tutorial, with no
///     settings, loadout screen, focused summary, tutorial dialog or running highlight, gives
///     ToggleLargeScoreboard and ends.
///   - k_killcam: during the after-death view, with neither panel open and no chat key down,
///     keys and mouse events are classified (classifyKillCamInput with over_hud_action,
///     over_spawn_button and body_held = body_waiting): k_skip of a map key gives KillCamMapKey and
///     ends; other k_skip gives KillCamSkip, ending the event unless the key is a screen or respawn
///     key (then it resumes at k_killcam_repeat); k_skip_and_release, k_spawn_now and k_gated
///     end (KillCamSkipAndRelease, with cut_death_cam for a fresh press of the respawn binding
///     ShellBindings::respawn; KillCamSpawnNow; nothing); k_interact ends without a command
///     when no kill-cam shows, else gives KillCamInteract and resumes at k_killcam_repeat;
///     k_ignore goes on to k_killcam_repeat, which ends the event for a repeat of a screen,
///     respawn or map key.
///   - k_voice_menu_open: a non-repeat voice-menu key down (ShellBindings::voice_menu) while
///     the menu is closed and voiceMenuAllowed holds opens it at ui::k_voice_menu_root ("V"), adds
///     the key to voice_menu_keys and ends the event.
///   - k_spawn_release: with the SPAWN NOW button shown, no kill-cam and no panel open (the death
///     cam does not gate it): a left press on the button with the body ready and the mouse not
///     relative gives SpawnNow and ends; in play an event requestsSpawnRelease accepts gives
///     SpawnNow (ready) or LatchSpawnRelease (cut_death_cam for a fresh press of the respawn
///     binding ShellBindings::respawn) and goes on; a left press on a spectator HUD control
///     (over_hud_action, mouse not relative) is no such event. Enter on the spawn screen is the
///     respawn key (k_respawn).
///   - k_loadout_escape: Escape down on the open loadout screen ends the event, closing it
///     (CloseLoadoutScreen) unless a repeat or an ImGui popup or text field owns it.
///   - k_summary_escape: with highlight_active, a non-repeat Escape down, a non-repeat summary
///     key down (ShellBindings::match_summary) or a left button down gives LeaveHighlight and ends
///     the event. Otherwise, with panels.match_summary_focused, Escape down ends the event,
///     giving CloseMatchSummary unless a repeat or an ImGui popup or text field owns it.
///   - k_spawn_screen_escape: Escape down on the spawn screen with no panel open ends the event
///     (SpawnScreenExit{k_escape} unless a repeat).
///   - k_open_menu: the menu key down, not a repeat, loadout screen closed: CloseSettings or
///     OpenSettings.
///   - k_loadout_screen: the loadout key down outside a replay, outside the tutorial or with
///     tutorial_loadout_screen, settings closed: ToggleLoadoutScreen; a repeat gives nothing.
///   - k_summary_key: the summary key down, not a repeat, settings and loadout screen closed,
///     outside the tutorial: ToggleMatchSummary and ends; a repeat gives nothing.
///   - k_loadout_rows: keys 1-9 down on the open loadout screen, settings closed:
///     SelectLoadoutRow.
///   - k_screenshot: the screenshot key down: Screenshot.
///   - k_replay_keys: outside a replay, no ImGui text input, a non-repeat down: ReplayKey per
///     matching replay binding.
///   - k_time_scale: local play, no ImGui text input, a non-repeat down: TimeScaleKey per
///     matching time-scale binding.
///   - k_playback: in a replay or while live_playback (a live rewind buffer plays outside a
///     replay), settings closed, no ImGui text input, a non-repeat down: PlaybackKey per matching
///     playback binding, in this order: time_faster k_faster, time_slower k_slower, time_reset
///     k_reset, time_pause k_toggle_pause, replay_back k_back, replay_forward k_forward,
///     replay_start k_start, replay_end k_end, then spec_slower k_slower, spec_faster k_faster,
///     spec_pause k_toggle_pause, spec_speed_reset k_reset; `shift` is Shift held.
///   - k_window_mode: F11 or Alt+Enter down, not a repeat: CycleWindowMode.
///   - k_pixel_size: a pixel-size event differing from the window size: WindowResized.
///   - k_tutorial_respawn: the respawn key down in the tutorial, settings closed, not a repeat:
///     SuicideKey. On the spawn screen with no panel open, Enter without Alt counts as the respawn
///     key, here and in k_respawn.
///   - k_respawn: the respawn key down, not a repeat, outside a replay and the tutorial, no panel
///     open, not connecting: RespawnKey.
///   - k_map: the map key down, not a repeat, outside a replay, outside the tutorial or with
///     tutorial_map_screen, no panel open: MapKey in play, SpawnScreenExit{k_map} on the spawn
///     screen, nothing while connecting.
///   - k_fly: F5 down, not a repeat, in play, not in the tutorial, no panel open, a
///     mouselook backend, not spectating: ToggleDebugSpectate.
///   - k_spectator_keys: a non-repeat down while spectating or in debug spectate, in play on a
///     mouselook backend, no
///     panel or chat field open: SpectatorKey per matching spec binding (Shift recorded), in
///     binding order. While context.spectating and not context.debug_spectate, a key matching
///     spec_hud adds ToggleSpectatorHud (after the spectator commands of the same key).
///   - k_view_keys: a non-repeat key down with no panel open and view_keys_allowed: ToggleView for
///     the toggle-view key, SelectView{0..3} for the direct view keys, in that order.
///   - k_side_view: the side-view key down, not a repeat, with no panel open and
///     slice_toggle_allowed: SideView.
///   - k_debug_overlay: F3 down, not a repeat, in play with no panel open: ToggleDebugOverlay.
///   - k_funnel_keys: a non-repeat key down outside a replay, outside the tutorial or with
///     tutorial_map_screen, no panel open, not connecting, with funnel_input_live, on a top-row
///     digit (k_key_1..k_key_9 as 1-9, k_key_0 as 0): ui::funnelDigitAction(funnel_key_step,
///     team_count, digit) -> k_loadout ChooseLoadout{loadout}, k_team PickTeam{team},
///     k_auto_team AutoTeam, k_spectate Spectate, k_role PickRole{role}; k_none and every other
///     key emit nothing here. In a tutorial only k_loadout fires: team, auto-team, spectate and
///     role digits stay inert at every phase, completed included. No function key is a funnel
///     key. A digit that fires resumes at k_wheel, so the same key never also reaches
///     k_keypad_loadout (a ShellBindings::loadout key bound to a top-row digit acts once).
///   - k_keypad_loadout: a non-repeat down outside a replay and any playback, outside the
///     tutorial or with tutorial_loadout_screen, not
///     spectating, not in debug spectate, no kill-cam shown, no panel or chat field open, not
///     connecting: ChooseLoadout {i} for each ShellBindings::loadout[i - 1] (i = 1..9) the key
///     matches.
///   - k_wheel: the wheel with no panel open: MapWheel on the spawn screen, Wheel elsewhere.
///   - k_button_down: a button press with no panel open: SpectatorClick for a left press while
///     spectating in play on a mouselook backend without ImGui wanting the mouse and with the
///     mouse not relative (a held look button in free fly grabs it, so the cursor position
///     means nothing); HudPress for a
///     left press while spectating or in a replay, in play, without ImGui wanting the mouse and
///     with the mouse not relative; then MapPanStart for a right press on the spawn screen, or
///     MapPress (with the event's world_pick) for a left press there with map_active; both
///     only without ImGui wanting the mouse and off the funnel column (over_funnel_column), so
///     a press on a panel over the map, a locked one included, starts no pan and no pick. The
///     releases and the pan motion below do not read want_capture_mouse: a yielded press sets
///     neither have_live_pick nor map_pan_active (so MapRelease and MapPan stay silent and
///     MapPanEnd ends no pan), and a pick or pan started off a panel still ends when its release
///     lands on one, so none is left half-started.
///   - k_spawn_drag_release: a left release with no panel open while have_live_pick: MapRelease.
///   - k_right_release: any right release: MapPanEnd.
///   - k_left_release: any left release: ScrubRelease.
///   - k_map_pan: a motion while map_pan_active: MapPan with the motion's delta; ends.
///   A handler that
///   gives commands returns them with `resume` at the next handler, except where the list says
///   it ends. The consumer is k_shell for any event that reaches k_chat_open. Pure apart from
///   `state`.
[[nodiscard]] RouteStep routeEventStep(RoutingState& state, ShellEvent const& event,
                                       FrameInputs const& in, RouteContext const& context,
                                       RouteStage from);

/// \brief Classifies every event of the frame, in order, against one context.
/// \pre As routeEventStep.
/// \detail Calls beginRouteFrame, then routes each event through every step routeEventStep
///   gives, collecting the commands in order. Between steps only the panel flags of the context
///   follow the commands (OpenSettings and CloseSettings set and clear settings_open,
///   ToggleLoadoutScreen flips and CloseLoadoutScreen clears loadout_screen_open,
///   ToggleMatchSummary flips and CloseMatchSummary clears match_summary_focused,
///   ToggleLargeScoreboard flips large_scoreboard_open); every other context field stays as given.
///   One route per event, same index. Unlike stepShell, which rebuilds the whole context before
///   every step, this form freezes every RouteContext field except panels.settings_open,
///   panels.loadout_screen_open, panels.match_summary_focused and panels.large_scoreboard_open for
///   the whole frame: app_mode, killcam_on, death_cam_active, spawn_button_shown, body_waiting,
///   killcam_skip_allowed, spawn_release_ready, over_hud_action, over_spawn_button (the same values
///   for every event), relative_mouse, spectating, the playback, view, funnel and map flags,
///   team_count, the window size, the binding sets and the other panel flags. A command that would
///   change one of them (a kill-cam skip, MapKey, MapPress, ...) does not affect the later events'
///   routes.
[[nodiscard]] std::vector<EventRoute> routeEvents(RoutingState& state, FrameInputs const& in,
                                                  RouteContext const& context);

}  // namespace unbound::shell
