#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/ui/spawn_screen_exit.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/vec3.hpp"

// Input routing: which modal owner consumes each window event of a frame, whether ImGui sees it,
// and which shell action (a ShellCommand) it asks for. The router only classifies; the code that
// owns the state an action changes performs it.
namespace unbound::shell {

/// \brief Who consumes an event.
enum class RouteConsumer : std::uint8_t {
    k_none,             ///< nobody past ImGui (or not even ImGui, see EventRoute)
    k_quit,             ///< the window's close request
    k_key_walkthrough,  ///< the capturing key walkthrough (app feeds it the raw event)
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
/// \brief Leave the after-death view (the kill-cam, or the death zoom-out) for where the death
///   lands.
struct KillCamSkip {};
/// \brief M during the after-death view: dismiss the kill-cam and open the spawn screen as M's.
struct KillCamMapKey {};
/// \brief A key that skips and asks for the release: release the held body when it is ready,
///   otherwise leave the view for held play and latch the release.
struct KillCamSkipAndRelease {};
/// \brief SPAWN NOW during the after-death view: release the held body.
struct KillCamSpawnNow {};
/// \brief A camera interaction during a kill-cam: tell the session thread.
struct KillCamInteract {};
/// \brief Release the held body now (SPAWN NOW outside the after-death view).
struct SpawnNow {};
/// \brief Latch the release until the held body is ready.
struct LatchSpawnRelease {};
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
/// \brief K outside the tutorial: release, suicide or confirm the remembered spot.
struct RespawnKey {};
/// \brief M: open the map screen from play, or try to leave it.
struct MapKey {};
/// \brief F5 in play: toggle the debug fly camera.
struct ToggleFly {};
/// \brief F3 in play: toggle the debug overlay.
struct ToggleDebugOverlay {};
/// \brief A spectator camera key.
struct SpectatorKey {
    SpectatorCommand command;
};
/// \brief The toggle-view key: the next mouselook view (or the last one from the side view).
struct ToggleView {};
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
/// \brief A team key of the funnel: ask for team `team` (0 is the no-team team).
struct PickTeam {
    std::uint8_t team = 0;
};
/// \brief F5 on the funnel in a team mode: ask the server to pick a team.
struct AutoTeam {};
/// \brief F8 on the funnel: ask to spectate.
struct Spectate {};
/// \brief Enter on the spawn screen: confirm the remembered spot.
struct ConfirmRememberedSpawn {};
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

/// \brief One shell action an event asks for.
using ShellCommand = std::variant<
    CloseChat, OpenChat, KillCamSkip, KillCamMapKey, KillCamSkipAndRelease, KillCamSpawnNow,
    KillCamInteract, SpawnNow, LatchSpawnRelease, CloseLoadoutScreen, SpawnScreenExit, OpenSettings,
    CloseSettings, ToggleLoadoutScreen, SelectLoadoutRow, Screenshot, ReplayKey, TimeScaleKey,
    PlaybackKey, CycleWindowMode, WindowResized, SuicideKey, RespawnKey, MapKey, ToggleFly,
    ToggleDebugOverlay, SpectatorKey, ToggleView, SelectView, SideView, ChooseLoadout, PickTeam,
    AutoTeam, Spectate, ConfirmRememberedSpawn, MapWheel, Wheel, SpectatorClick, HudPress,
    MapPanStart, MapPanEnd, MapPress, MapRelease, MapPan, ScrubRelease>;

/// \brief The router's own state: the chat field and the spawn screen's refused-exit nag.
/// \detail `chat_opened_this_frame` is frame-local (beginRouteFrame clears it): set when a chat
///   key opened the field, it keeps the rest of the frame's text events from ImGui.
///   `spawn_exit_refused_at_ns` is written by the spawn screen's exit handling, not the router.
struct RoutingState {
    bool chat_input_open = false;
    ChatScope chat_scope = ChatScope::k_all;
    bool chat_opened_this_frame = false;
    std::optional<std::int64_t> spawn_exit_refused_at_ns;
};

/// \brief What the router reads besides the event and the frame: the live panel flags and the
///   other shell state its gates test, as of the moment the event is routed.
/// \detail `over_hud_action` and `over_spawn_button` describe the routed event: whether a left
///   press lies on a spectator HUD control or on the shown SPAWN NOW button (false for any other
///   event). `relative_mouse` is whether the window holds the mouse in relative mode.
///   `view_keys_allowed` and `slice_toggle_allowed` are the tutorial and view-policy gates of
///   the view keys and the side-view key; `funnel_input_live` and `can_request_spawn` are
///   ui::funnelInputLive and ui::canRequestSpawn of the join funnel. The two binding sets are the
///   kill-cam's key sets (killcam_bindings) and the in-play release sets (play_release_bindings),
///   never null.
struct RouteContext {
    PanelFlags panels;
    AppMode app_mode = AppMode::k_playing;
    bool killcam_on = false;
    bool death_zoom_active = false;
    bool spawn_button_shown = false;
    bool body_waiting = false;
    bool killcam_skip_allowed = false;
    bool spawn_release_ready = false;
    bool over_hud_action = false;
    bool over_spawn_button = false;
    bool relative_mouse = false;
    bool spectating = false;
    bool replay_playback_active = false;
    bool live_playback = false;
    bool view_keys_allowed = true;
    bool slice_toggle_allowed = true;
    bool funnel_input_live = false;
    bool can_request_spawn = false;
    bool has_remembered_spawn = false;
    bool have_live_pick = false;
    bool map_pan_active = false;
    std::uint8_t team_count = 0;
    int window_width = 0;
    int window_height = 0;
    app::KillCamBindings const* killcam_bindings = nullptr;
    app::KillCamBindings const* play_release_bindings = nullptr;
};

/// \brief Where routing an event stands: the next handler to try, in today's handler order.
enum class RouteStage : std::uint8_t {
    k_start,
    k_chat_open,
    k_chat_open_after_skip,
    k_binding_capture,
    k_killcam,
    k_killcam_repeat,
    k_spawn_release,
    k_loadout_escape,
    k_spawn_screen_escape,
    k_open_menu,
    k_loadout_screen,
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
    k_confirm_spawn,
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

/// \brief Starts a frame's routing: clears `state.chat_opened_this_frame`.
void beginRouteFrame(RoutingState& state);

/// \brief Routes `event` from `from` up to and including the first handler that fires.
/// \pre in.session and in.bindings are non-null; context.killcam_bindings and
///   context.play_release_bindings are non-null.
/// \detail The handlers, in order (each `continue`s to the next unless it says it ends the event):
///   - k_start: a QuitEvent goes to k_quit and ends. A text event after a chat key opened the
///     field this frame has forward_to_imgui false, consumer k_none, and ends. A capturing key
///     walkthrough (panels.key_walkthrough_capturing) takes every event (k_key_walkthrough, no
///     command). An open chat field takes key downs and ups, text and button downs
///     (k_chat_field); Escape down closes it (chat_input_open false, CloseChat). An open tutorial
///     dialog takes the same kinds except an Escape down (k_dialog, no command).
///   - k_chat_open: a chat or team-chat key down, outside a replay and with no walkthrough,
///     settings menu or loadout screen open. During the after-death view the press goes through
///     classifyKillCamInput (no HUD, no button): anything but k_skip ends the event without a
///     command, k_skip gives KillCamSkip and resumes at k_chat_open_after_skip, which opens the
///     field (chat_input_open, chat_scope, chat_opened_this_frame set; OpenChat) and ends.
///   - k_binding_capture: while the settings menu captures a binding, a key down, button down or
///     wheel goes to k_binding_capture and ends.
///   - k_killcam: during the after-death view, with neither panel open and no chat key down,
///     keys and mouse events are classified: k_skip of a map key gives KillCamMapKey and ends;
///     other k_skip gives KillCamSkip, ending the event unless the key is a screen or respawn
///     key (then it resumes at k_killcam_repeat); k_skip_and_release, k_spawn_now and k_gated
///     end (KillCamSkipAndRelease, KillCamSpawnNow, nothing); k_interact ends without a command
///     when no kill-cam shows, else gives KillCamInteract and resumes at k_killcam_repeat;
///     k_ignore goes on to k_killcam_repeat, which ends the event for a repeat of a screen,
///     respawn or map key.
///   - k_spawn_release: with the SPAWN NOW button shown, no after-death view and no panel open:
///     off play an Enter down without Alt ends the event (SpawnNow first when not a repeat and
///     the body is ready); a left press on the button with the body ready and the mouse not
///     relative gives SpawnNow and ends; in play an event requestsSpawnRelease accepts gives
///     SpawnNow (ready) or LatchSpawnRelease and goes on.
///   - k_loadout_escape: Escape down on the open loadout screen ends the event, closing it
///     (CloseLoadoutScreen) unless a repeat or an ImGui popup or text field owns it.
///   - k_spawn_screen_escape: Escape down on the spawn screen with no panel open ends the event
///     (SpawnScreenExit{k_escape} unless a repeat).
///   - k_open_menu: the menu key down, not a repeat, loadout screen closed: CloseSettings or
///     OpenSettings.
///   - k_loadout_screen: the loadout key down outside a replay and the tutorial, settings closed:
///     ToggleLoadoutScreen (repeats included).
///   - k_loadout_rows: keys 1-9 down on the open loadout screen: SelectLoadoutRow.
///   - k_screenshot: the screenshot key down: Screenshot.
///   - k_replay_keys: outside a replay, no ImGui text input, a non-repeat down: ReplayKey per
///     matching replay binding.
///   - k_time_scale: local play, a non-repeat down: TimeScaleKey per matching time-scale binding.
///   - k_playback: a replay or live rewind playback, settings closed, no ImGui text input, a
///     non-repeat down: PlaybackKey per matching playback binding, in binding order.
///   - k_window_mode: F11 or Alt+Enter down, not a repeat: CycleWindowMode.
///   - k_pixel_size: a pixel-size event differing from the window size: WindowResized.
///   - k_tutorial_respawn: the respawn key down in the tutorial, no walkthrough, settings closed
///     (repeats included): SuicideKey.
///   - k_respawn: the respawn key down, not a repeat, outside a replay and the tutorial, no panel
///     open, not connecting: RespawnKey.
///   - k_map: the map key down, not a repeat, outside a replay and the tutorial, no panel open:
///     MapKey in play, SpawnScreenExit{k_map} on the spawn screen, nothing while connecting.
///   - k_fly: F5 down in play, no panel open, a mouselook backend, not spectating: ToggleFly.
///   - k_spectator_keys: a non-repeat down while spectating in play on a mouselook backend, no
///     panel or chat field open: SpectatorKey per matching spec binding (Shift recorded), in
///     binding order.
///   - k_view_keys: a key down with no panel open and view_keys_allowed: ToggleView for the
///     toggle-view key, SelectView{0..3} for the direct view keys, in that order.
///   - k_side_view: the side-view key down with no panel open and slice_toggle_allowed: SideView.
///   - k_debug_overlay: F3 down in play with no panel open: ToggleDebugOverlay.
///   - k_funnel_keys: a key down outside a replay and the tutorial, no panel open, not
///     connecting, with funnel_input_live: ChooseLoadout for keys 1-9; PickTeam{0} for F1 when
///     team_count is 0, else PickTeam{1..4} for F1..F4 and AutoTeam for F5; Spectate for F8.
///   - k_keypad_loadout: a non-repeat down outside a replay, the tutorial and any playback, not
///     spectating, no kill-cam shown, no panel or chat field open, not connecting: ChooseLoadout
///     per matching keypad loadout binding.
///   - k_confirm_spawn: Enter down without Alt on the spawn screen with a remembered spot and no
///     panel open: ConfirmRememberedSpawn.
///   - k_wheel: the wheel with no panel open: MapWheel on the spawn screen, Wheel elsewhere.
///   - k_button_down: a button press with no panel open: SpectatorClick for a left press while
///     spectating in play on a mouselook backend without ImGui wanting the mouse; HudPress for a
///     left press while spectating or in a replay, in play, without ImGui wanting the mouse and
///     with the mouse not relative; then MapPanStart for a right press on the spawn screen, or
///     MapPress (with the event's world_pick) for a left press there with can_request_spawn.
///   - k_spawn_drag_release: a left release with no panel open while have_live_pick: MapRelease.
///   - k_right_release: any right release: MapPanEnd.
///   - k_left_release: any left release: ScrubRelease.
///   - k_map_pan: a motion while map_pan_active: MapPan with the motion's delta; ends.
///   Every handler with a walkthrough gate reads panels.key_walkthrough_open. A handler that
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
///   ToggleLoadoutScreen flips and CloseLoadoutScreen clears loadout_screen_open); every other
///   context field stays as given. One route per event, same index.
[[nodiscard]] std::vector<EventRoute> routeEvents(RoutingState& state, FrameInputs const& in,
                                                  RouteContext const& context);

}  // namespace unbound::shell
