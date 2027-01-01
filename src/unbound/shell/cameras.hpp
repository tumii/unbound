/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/debug_spectate.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/ui/follow_announcement.hpp"
#include "src/unbound/ui/spectate.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/ui/waiting_follow.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/vec3.hpp"

// Every camera of the shell: the ego's view mode (side, first person, the third-person ports) and
// its mouselook heading and pitch, the spectator cameras, F5's debug spectate, the F3 debug overlay
// flag and the sound listener's pose. The app applies the effects these functions report (a new
// slice, the backend swap, the renderer's wheel) and draws from the state.
namespace unbound::shell {

/// \brief The longest frame time, in seconds, the spectator camera integrates in one step (a
///   stall does not fling the camera).
inline constexpr double k_max_camera_dt_s = 0.1;

/// \brief The cameras' state carried from frame to frame.
/// \todo ISSUE 26-10-17-13 Camera override ownership and camera leftovers
struct CameraState {
    ViewMode view_mode = ViewMode::k_side;  ///< k_side, or the mouselook view on screen
    int mouselook_view = 0;                 ///< the mouselook view: 0 first person, 1..3 a port
    int last_mouselook_view = 0;            ///< the mouselook view Z and X return to from side
    int spectate_port = 1;          ///< the port whose rig the spectator's third/freelook use
    double look_heading_yaw = 0.0;  ///< the mouselook heading (radians)
    double look_view_pitch = 0.0;   ///< the mouselook pitch (radians), clamped per view
    std::uint32_t tutorial_respawns_seen = 0;  ///< the last followed tutorial respawn generation
    bool spectating = false;        ///< the spectator cameras apply (watching, kill-cam, zoom)
    bool watching_cameras = false;  ///< the player asked to watch and has no body
    ui::SpectatorCamera spectator_camera{CameraPose{}};  ///< the spectator cameras
    ui::SpectateState spectate;           ///< whom the spectator camera follows this frame
    std::int64_t last_spectator_ns = -1;  ///< the spectator camera's last step (-1: none yet)
    std::optional<std::uint64_t> last_followed_id;  ///< the last agent followed
    double spectator_look_yaw = 0.0;                ///< the spectator camera's look yaw
    double spectator_wheel_notches = 0.0;           ///< wheel notches for the free-flying spectator
    bool debug_spectate = false;  ///< F5's debug spectate is on (spectator cameras, body plays)
    bool debug_overlay_visible = false;  ///< the F3 debug overlay shows
    Vec3d last_ego_pos_mm{};             ///< the ego's last feet position with any body (render mm)
    double last_body_yaw = 0.0;          ///< the view yaw at that position
    /// The ego's last feet position with a body not spawn-held (render mm).
    Vec3d last_live_ego_pos_mm{};
    double last_live_body_yaw = 0.0;                           ///< the view yaw at that position
    std::optional<ui::SpectatorCamera> camera_before_killcam;  ///< restored when it ends
    bool replay_follow_started = false;  ///< a replay's camera is on its recorded viewer
    std::optional<ui::FollowAnnouncement> follow_announcement;  ///< the followed name label
    std::optional<std::uint64_t> last_follow_target;            ///< last frame's follow target
    bool mouselook_swap_failed = false;     ///< a 2D -> 3D swap for a no-slice session failed
    bool client_session_unclamped = false;  ///< the announced session has a free heading
    bool pending_backend_swap = false;      ///< the app swaps the backend at the next frame top
    /// The configured launch view (view_mode "first" or "third") has not been applied yet:
    /// beginCameraFrame enters it once the session gives a free heading.
    bool launch_view_pending = false;
    std::vector<SpectatorCommand> pending_spectator_commands;  ///< this frame's spectator keys
    bool moved_to_free_fly = false;  ///< the last spectator step left a follow, flight or top view
    ui::WaitingFollowState waiting_follow;  ///< the shootout auto-follow (ui/waiting_follow.hpp)
};

/// \brief What the death module asks of the cameras: the kill-cam's enter or leave (consumed by
///   updateWatching) or the death cam's start (consumed by updateListener): the death cam
///   starts, or a kill-cam left while it runs.
struct CameraRequest {
    enum class Kind : std::uint8_t { k_none, k_enter_killcam, k_leave_killcam, k_start_death_zoom };
    Kind kind = Kind::k_none;
    std::uint64_t killcam_viewer = 0;  ///< k_enter_killcam: the killer to watch first-person
};

/// \brief The app-owned state the mouselook changes read, as of the call.
struct CameraContext {
    AppMode app_mode = AppMode::k_playing;  ///< the screen the shell shows
    bool awaiting_respawn = false;          ///< a confirmed respawn waits for its body
    Slice active_slice;                     ///< the slice the ego plays in
    bool supports_mouselook = false;        ///< the backend on screen draws the mouselook views
    bool can_hot_swap = false;              ///< this build links both backends
};

/// \brief What a camera change asks of the app.
struct CameraEffects {
    std::optional<Slice> slice;  ///< the new active slice (the app tells the renderer)
};

/// \brief Where an unbound wheel notch goes in the renderer.
struct RendererWheel {
    float notches = 0.0F;                   ///< the notches, as the event carried them
    ViewMode view_mode = ViewMode::k_side;  ///< the view the renderer zooms or dollies
};

/// \brief What a step's camera commands ask of the app.
struct CameraCommandOutput {
    CameraEffects effects;
    WheelNotches wheel_notches;        ///< wheel directions the action sampler now sees
    WheelNotches wheel_notches_taken;  ///< directions the camera took (earlier notches too)
    bool wheel_fov_step_in = false;    ///< a first-person notch away steps the FOV in
    bool wheel_fov_step_out = false;   ///< a first-person notch toward steps the FOV out
    std::optional<RendererWheel> renderer_wheel;  ///< a notch the renderer takes
};

/// \brief The app-owned state the look update reads after the frame's events.
struct LookContext {
    AppMode app_mode = AppMode::k_playing;
    bool chat_input_open = false;
    PanelFlags panels;  ///< settings, loadout screen and large scoreboard
    bool supports_mouselook = false;
    bool relative_mouse = false;  ///< relative mouse mode is applied
    float mouse_dx = 0.0F;        ///< relative mouse motion since the last read (px)
    float mouse_dy = 0.0F;
    double radians_per_pixel = 0.0;  ///< the mouse sensitivity
};

/// \brief The relative mouse motion a look update left unconsumed.
struct MouseDelta {
    float dx = 0.0F;
    float dy = 0.0F;
};

/// \brief The app-owned state the spectator-camera update reads.
struct WatchContext {
    bool killcam_on = false;  ///< a kill-cam is on screen this frame
    /// The death cam shows its own pose this frame (DeathState::death_cam_posed, as the shell
    /// estimates it before updateDeath).
    bool death_cam_active = false;
    /// A highlight replay runs (SessionView::highlight.active): the spectator cameras apply, with
    /// or without a body of the local player, so the follow camera can show the award winner.
    bool highlight_active = false;
    bool funnel_watching = false;  ///< the player picked watching in the join funnel
    bool supports_mouselook = false;
    std::optional<Ray3d> click_ray;  ///< the ray under this frame's spectator click, if any
};

/// \brief What the spectator-camera update asks of the app.
struct WatchOutput {
    bool watch_started = false;  ///< the cameras switched to a watching player this frame
};

/// \brief The app-owned state the spectator step reads.
struct SpectatorStepContext {
    bool chat_input_open = false;
    PanelFlags panels;
    bool supports_mouselook = false;
    bool look_held = false;       ///< the look button is held, or debug spectate turns the view
    bool relative_mouse = false;  ///< relative mouse mode is applied
    MouseDelta mouse;             ///< what the look update left
    double radians_per_pixel = 0.0;
    ui::FlyInput fly_keys;            ///< the free-fly keys held (no look, no wheel)
    bool move_leaves_follow = false;  ///< a fly move switches a follow, flight or top to free fly
    std::optional<CameraPose> destination;  ///< the follow camera on the target, if alive
    CameraPose top_view_pose;               ///< the top view of the map on this display
    GameMap const* map =
        nullptr;  ///< the loaded map; free fly keeps clear of it (null: no clipping)
};

/// \brief Whether the spectator camera set applies this frame:
///   app::spectatorCamerasActive(state.spectating, state.debug_spectate).
[[nodiscard]] bool spectatorCamerasOn(CameraState const& state);

/// \brief What the local body receives this frame: nullopt outside debug spectate, else
///   app::debugSpectateBodyRoute of the spectator camera's mode and follow view.
[[nodiscard]] std::optional<app::BodyInputRoute> debugSpectateRoute(CameraState const& state);

/// \brief The agents the spectator cameras step, cycle and follow: `*view.others`; while not
///   `state.debug_spectate` and with a `localSide`, only those that are not `isKnowledgeSubject` of
///   it (the own team), and for a teamless side (`team_id == 0`) also every agent that carries a
///   flag of `*view.flags` (`flagIndexHeldBy`), so nobody while no flag is carried; plus the ego's
///   `view.local.state` appended last while `state.debug_spectate` is on and the ego has a body.
/// \pre view.others and view.flags are non-null.
/// \detail The local agent id given to `localSide` (shell/local_side.hpp) is
///   `view.local.agent_id.value_or(k_ego_agent_id)`. The order is that of `*view.others`. Without a
///   local side every agent stays: a spectator (`k_spectator_team`), any playback (a kill-cam, a
///   highlight, a replay) and a team-0 player with neither a body nor, in a teamless mode, an agent
///   id. A follow asked for an agent outside the list never becomes the follow: the spectator
///   camera finds its target only here.
[[nodiscard]] std::vector<PlayerState> spectatorTargets(CameraState const& state,
                                                        SessionView const& view);

/// \brief Replaces the contents of `*targets` with spectatorTargets(state, view), reusing its
///   capacity.
/// \pre `targets`, view.others and view.flags are non-null.
void refillSpectatorTargets(CameraState const& state, SessionView const& view,
                            std::vector<PlayerState>* targets);

/// \brief The spectator camera tuning from the graphics config's five `spectator_*` fields.
[[nodiscard]] ui::CameraTuning cameraTuningFrom(GameConfig const& config);

/// \brief Which third-person ports the config enables (ports 1..3 at index 0..2).
[[nodiscard]] std::array<bool, 3> thirdPortsEnabled(GameConfig const& config);

/// \brief Third-person port `port`'s rig (config metres to mm); any port other than 1 or 2 is
///   port 3.
[[nodiscard]] ThirdPersonRig thirdPortRig(GameConfig const& config, int port);

/// \brief The cameras' initial state: side view; the remembered mouselook view first person
///   when `config.view_mode` is "first", else the first enabled port (app::launchThirdPort),
///   which `spectate_port` also takes; the spectator camera at
///   `session.free_camera_start_pose`; `last_ego_pos_mm` and `last_live_ego_pos_mm` at
///   `ego_start_mm`; nothing toggled.
///   launch_view_pending is true when `config.view_mode` is "first" or "third".
[[nodiscard]] CameraState makeCameraState(ShellSession const& session, GameConfig const& config,
                                          Vec3d const& ego_start_mm);

/// \brief Whether the session lets the view drive a free heading: always in local play, the
///   served session's mode on a listen host, the announced one
///   (`state.client_session_unclamped`) on a client.
[[nodiscard]] bool sessionFreeHeading(CameraState const& state, ShellSession const& session);

/// \brief The view on screen: `state.view_mode`, unless the spectator camera follows an agent,
///   then k_first for its first-person follow view and k_third for the others.
[[nodiscard]] ViewMode activeViewMode(CameraState const& state);

/// \brief Enters mouselook view `target` (0 first person, 1..3 a port) from side.
/// \detail The view mode follows the target, which becomes the remembered view; the heading is
///   seeded from `context.active_slice`'s direction and the pitch zeroed; the free heading is
///   issued as a ConstraintRequest when the session owns the clamp (local play or a listen
///   host). The returned effects are always empty (the slice is untouched); the return type
///   matches leaveMouselook so every mouselook change reports its effects alike.
CameraEffects enterMouselook(CameraState& state, int target, CameraContext const& context,
                             ShellSession const& session, RequestState& ids,
                             ShellRequests& requests);

/// \brief Leaves the mouselook view for side.
/// \detail In play with no respawn awaited the slice re-clamps to the vertical plane through
///   `last_ego_pos_mm` along the heading (returned in effects.slice); otherwise the active slice
///   stays. The clamp to the resulting slice is issued when the session owns the clamp.
[[nodiscard]] CameraEffects leaveMouselook(CameraState& state, CameraContext const& context,
                                           ShellSession const& session, RequestState& ids,
                                           ShellRequests& requests);

/// \brief Re-seeds the mouselook heading to face `direction` with a level pitch, in a mouselook
///   view; in side view nothing changes (a fresh life faces the way the player picked).
void reseedLook(CameraState& state, Vec3d const& direction);

/// \brief Turns the mouselook toward a fresh director respawn: when `view.respawn_generation`
///   differs from `state.tutorial_respawns_seen`, records it and, if `view.respawn_yaw_rad` is
///   set, calls reseedLook with (cos yaw, sin yaw, 0) (a no-op in side view). Otherwise nothing.
void followTutorialRespawn(CameraState& state, ui::TutorialView const& view);

/// \brief The cameras after the app's frame-top backend swap.
/// \detail A swap to 2D that succeeded ends debug spectate, the spectator follow (free fly) and
///   the mouselook view (leaveMouselook); a swap to 3D that succeeded changes nothing. A failed
///   swap ends debug spectate and the mouselook view; a failed swap to 3D sets
///   mouselook_swap_failed (logging once that a no-slice session cannot be honoured).
[[nodiscard]] CameraEffects applyBackendSwap(CameraState& state, BackendSwap const& swap,
                                             bool slice_view_allowed, CameraContext const& context,
                                             ShellSession const& session, RequestState& ids,
                                             ShellRequests& requests);

/// \brief The cameras at the top of a frame, after the session view `view` is read.
/// \detail client_session_unclamped takes `view.session.unclamped`. Then, before the view policy:
///   a view other than k_side clears launch_view_pending. In k_side, with launch_view_pending, not
///   spectating, pending_backend_swap false and sessionFreeHeading(state, session) (for a joined
///   client: `view.session.unclamped` of this frame), launch_view_pending clears; with
///   context.supports_mouselook the result is enterMouselook(last_mouselook_view) (first person
///   for view_mode "first", the first enabled third port for "third"); without it a line is
///   printed, the view stays k_side and no backend swap is requested. Otherwise the flag stays
///   set for a later frame. The view policy is
///   app::forcesMouselook with networked = session.net_mode != k_local,
///   clamped = !sessionFreeHeading (after that update) and `view.session.slice_view_allowed`. When
///   it does not force mouselook, mouselook_swap_failed clears. While it forces it and view_mode is
///   k_side, not spectating and pending_backend_swap is false: with context.supports_mouselook,
///   enterMouselook( last_mouselook_view) runs (issuing the free-heading constraint as
///   enterMouselook says); else, when context.can_hot_swap and not mouselook_swap_failed,
///   pending_backend_swap is set and enterMouselook(last_mouselook_view) runs; otherwise nothing
///   changes.
[[nodiscard]] CameraEffects beginCameraFrame(CameraState& state, SessionView const& view,
                                             ShellSession const& session,
                                             CameraContext const& context, RequestState& ids,
                                             ShellRequests& requests);

/// \brief Performs the camera commands of one routing step, in order; other commands are ignored.
/// \pre `in.config`, `in.input_bindings` and `in.session` are non-null.
/// \detail
///   - A ToggleView, SelectView or SideView command clears launch_view_pending (the player's own
///     choice wins).
///   - ToggleDebugOverlay flips its flag unconditionally. ToggleDebugSpectate (gated by routing's
///     k_fly stage: 3D backend, k_playing, no panel open, not spectating) flips debug_spectate and
///     resets the follow: turned on, the spectator camera follows the ego (`in.view->local.state`'s
///     agent id) at once in third person when `in.view` is set and the ego has a body, else it
///     flies free from its pose; turned off, the spectator camera flies free from its pose (its
///     follow and target discarded) and the player's own view mode, heading and pitch, untouched
///     meanwhile, are on screen again.
///   - SpectatorKey queues its command for updateWatching.
///   - ToggleView with the spectator cameras on (spectatorCamerasOn), outside debug spectate, while
///     the spectator camera flies free (SpectatorMode::k_free_fly) queues
///     SpectatorCommand{k_toggle_free} for updateWatching (which sends the camera back to the last
///     followed agent, or the first spectatable, as that key does) and asks for no view.
///     Otherwise ToggleView asks for the next view of app::nextMouselookView (first -> enabled
///     ports -> first) from the view on screen (the spectator's followed view while following), or
///     the remembered view from side; SelectView asks for its view. The last view asked for in the
///     step is applied after the step: with the spectator cameras on (spectatorCamerasOn) on a
///     mouselook backend it changes the followed
///     view (0 first person; a port becomes spectate_port, leaving first person for third), a
///     spectator not following ignores it; from side, unless the session is clamped
///     (sessionFreeHeading false) or the build has neither a mouselook backend nor
///     context.can_hot_swap (a log line says why; mouselook_swap_failed is left untouched on
///     refusal), the view is entered (a 2D backend also
///     requests the swap); in a mouselook view the view switches with no re-seed, the pitch
///     re-clamped for the new view.
///   - SideView from a mouselook view leaves it; in side view it requests the backend swap when
///     the build can swap.
///   - Wheel: a positive notch (wheel turned away from the user) sets the up direction, a
///     negative one the down direction, zero neither. With a mouselook backend while the spectator
///     cameras are on (spectatorCamerasOn), the camera takes the notch: its direction (down for a
///     zero notch) is unset again and reported in wheel_notches_taken, which clears it for the
///     whole frame so far (an earlier notch's sampled direction included). A free-flying spectator
///     camera accumulates it, a third-person or freelook follow hands it to the renderer as
///     k_third. Otherwise a zero notch goes to the renderer; a notch whose direction is
///     bound (wheelDirectionBound(*in.input_bindings, bit)) stays an action only; an unbound notch
///     steps the FOV in first person on a mouselook backend, else goes to the renderer in the view
///     on screen.
[[nodiscard]] CameraCommandOutput applyCameraCommands(CameraState& state, FrameInputs const& in,
                                                      std::span<ShellCommand const> commands,
                                                      CameraContext const& context,
                                                      RequestState& ids, ShellRequests& requests);

/// \brief The mouselook look after the frame's events; returns the relative mouse motion left for
///   the spectator camera.
/// \detail In a mouselook view on a mouselook backend, not spectating, outside debug spectate or
///   in it with the body route k_full (debugSpectateRoute), no settings, loadout screen, large
///   scoreboard or chat open and in play, the motion turns the heading (yaw -= dx *
///   radians_per_pixel: positive dx, right, turns right) and the pitch (pitch -= dy *
///   radians_per_pixel: negative dy, up, looks up), the pitch clamped for the view on screen, and
///   is consumed. Otherwise the motion is returned untouched and the heading and pitch hold.
[[nodiscard]] MouseDelta updateCameraLook(CameraState& state, LookContext const& context);

/// \brief Flies the spectator camera to `agent_id` (a HUD row click), keeping the follow view
///   when already on an agent, else in first person.
/// \detail "On an agent": spectate.following (as the last stepSpectatorCamera left it), or the
///   spectator camera flying to or awaiting an agent.
void followFromHud(CameraState& state, std::uint64_t agent_id);

/// \brief The spectator cameras' frame logic: kill-cam enter and leave, the watching edge, a
///   replay's first follow, the queued spectator keys and the click pick.
/// \pre `in.view` and `in.session` are non-null.
/// \detail In this order:
///   - k_enter_killcam saves the spectator camera (camera_before_killcam).
///   - spectating becomes ui::usesSpectatorCameras(view) or a kill-cam, the death cam
///     (context.death_cam_active) or a highlight (context.highlight_active) on screen;
///     watching_cameras becomes the funnel's watching without a body. A change of either resets the
///     follow, puts the spectator camera in free fly and ends debug spectate; watch_started reports
///     a change to watching.
///   - k_enter_killcam follows the viewer at once in first person; k_leave_killcam restores the
///     saved camera exactly (when one was saved) and resets the follow. It does not end
///     spectating by itself: spectating is recomputed from `context` in the step above.
///   - The shootout auto-follow steps (ui::stepWaitingFollow on waiting_follow): waiting is no
///     body with BodilessKind::k_waiting_turn; the camera is busy with a kill-cam, the death
///     cam or a highlight on; the team front is the front of
///     view.match.shootout_lines[view.match.local_team] for team 1 or 2 with a non-empty line,
///     with a body when an agent of view.others has its id; the camera's target() and awaiting()
///     are passed. A returned agent is flown to (flyToAgent) in the third-person view.
///   - In a replay, the first frame spectating on a mouselook backend whose recorded viewer is
///     followable, the camera follows it at once (once per session): in first person, or in
///     third person when ShellSession::replay_follow_third is set.
///   - With the spectator cameras on (spectatorCamerasOn) on a mouselook backend, over
///     spectatorTargets (the ego included in debug spectate), the queued keys apply in pressed
///     order (team steps keep
///     the follow view when on an agent, as followFromHud defines it, else first person; they fly
///     with Shift, else cut; top view; the follow views; free <-> back to the last followed agent,
///     or the next spectatable when it is gone, at once (no glide) in followView(), the remembered
///     follow view;
///     next), then, only while spectating (not in debug spectate), a click ray in top or free-fly
///     mode flies to the agent it picks. The queue is cleared every call.
/// \todo ISSUE 26-08-04-02 2D backend gaps: spectator camera and marker beams
[[nodiscard]] WatchOutput updateWatching(CameraState& state, FrameInputs const& in,
                                         CameraRequest const& request, WatchContext const& context);

/// \brief Applies the death module's death cam request, tracks the ego's last live pose and
///   returns the sound listener.
/// \pre `in.view` is non-null.
/// \detail First, a k_start_death_zoom request puts the spectator camera in free fly with no
///   follow (the death cam's override flies free over it); every other kind is ignored here. Then,
///   with a body, last_ego_pos_mm takes its fixed-point feet position in render mm and
///   last_body_yaw its view yaw in radians (the heading in a mouselook view, the slice
///   direction's yaw in side); with a body that is not in its spawn hold
///   (local.state.live.vitals.spawn_hold_remaining_ns not above 0), last_live_ego_pos_mm and
///   last_live_body_yaw take the same values, while a spawn-held body leaves them. The listener is
///   ui::listenerPose over `*in.view->others` (the ego excluded): the ego's pose (last_ego_pos_mm,
///   the same yaw; `ego_velocity` and its id only with a body, `ego_velocity` ignored without one)
///   when not spectating; when spectating, the followed agent, or the spectator camera's own pose.
///   Debug spectate does not move the listener: it stays on the ego. When `death_cam_camera` is
///   set, the returned listener is instead {position = its position_mm, velocity zero, facing_yaw =
///   its yaw_rad, agent_id nullopt}, whatever else holds; the death cam request and the ego pose
///   tracking still apply.
[[nodiscard]] ListenerPose updateListener(CameraState& state, FrameInputs const& in,
                                          CameraRequest const& request, Slice const& active_slice,
                                          SoundVec3 const& ego_velocity,
                                          std::optional<CameraPose> const& death_cam_camera);

/// \brief Steps the spectator camera and the followed-name announcement.
/// \pre `in.view` and `in.config` are non-null.
/// \detail Frame time since last_spectator_ns, capped at k_max_camera_dt_s (0 on the first call).
///   With the spectator cameras on (spectatorCamerasOn) on a mouselook backend: the held keys
///   (when no settings, loadout screen or chat is open), the motion while the
///   look button is held with relative mouse on, and the spectator's wheel notches drive
///   ui::SpectatorCamera::step over spectatorTargets toward `destination` with `context.map`.
///   Before that step, when `context.move_leaves_follow`, the camera input is live and the held
///   keys have a non-zero forward, right or up while the camera is in k_follow, k_flying_to or
///   k_top, the camera switches to free fly from its current pose (ui::SpectatorCamera::freeFly)
///   and moved_to_free_fly is set, so this step already flies with that input; boost, look and
///   wheel alone never switch. moved_to_free_fly is cleared at the start of every call. The follow,
///   last_followed_id and spectator_look_yaw follow the frame, which is returned. Otherwise the
///   follow resets and nothing is returned. The wheel notches clear every call. The announcement
///   restarts on every new follow target and ends when the follow ends.
[[nodiscard]] std::optional<ui::SpectatorFrame> stepSpectatorCamera(
    CameraState& state, FrameInputs const& in, SpectatorStepContext const& context);

/// \brief The agent the spectator camera follows in first person, if it does.
/// \detail state.spectator_camera.target() when its mode() is SpectatorMode::k_follow and its
///   followView() is FollowView::k_first; nullopt in every other mode or view (free fly, top
///   view, a flight to an agent, third person, freelook). Pure.
[[nodiscard]] std::optional<std::uint64_t> firstPersonFollowTarget(CameraState const& state);

}  // namespace unbound::shell
