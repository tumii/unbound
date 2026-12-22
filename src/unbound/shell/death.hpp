/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/ui/death_zoom.hpp"
#include "unbound/common/units.hpp"

// The local player's death in the shell: the death edge, the server's answer to it (a body held
// until release, or a refusal), the kill-cam's enter, skip and leave, the death cam, the
// start grace and the release latch. The cameras
// follow it through CameraRequest; it writes the join funnel's pick state (FunnelState) directly.
namespace unbound::shell {

/// \brief The death cam on screen: where it started (or the top view), and the wall time it
///   started; ui::deathCamPose turns it into a pose each frame.
struct DeathCam {
    CameraPose start{};
    bool from_top = false;  ///< the start is the frame's top view (a return from the spawn screen)
    std::int64_t started_ns = 0;
    /// The rise's path, built by the shell on the death cam's first frame (app::deathCamRise);
    /// nullopt until then and for a from_top death cam.
    std::optional<ui::DeathCamRise> rise;
};

/// \brief The death state carried from frame to frame.
/// \detail The death module and the funnel (shell/funnel.hpp) write each other's state; this is
///   the accepted design, unlike a single writer per state datum. The death module writes into
///   FunnelState: map_edit_mode (cleared by a death edge and the loadout re-pick), have_live_pick,
///   map_pan_active, team_panel_open and reopen_with_spot (leaveSpawnPicks, whenever it returns to
///   play or opens the spawn screen), spawn_exit_refused_at_ns and map_view_reset_pending
///   (noteSpawnScreenOpened, when it opens the spawn screen), and remembered_spawn,
///   spawn_pick_refused and published_spawn (publishRespawn, for the loadout re-pick), and every
///   spawn pick field forgetSpawnPicks clears (spawn_veil_at_ns too). The funnel writes into
///   DeathState: every field forgetSpawnPicks clears (on a map or mode change), awaiting_respawn
///   (noteRespawnPublished, on a published spawn), loadout_repick_pending (a loadout pick while
///   the body is spawn-held, a respawn is awaited or a death answer is pending),
///   loadout_reservation_pending (a loadout pick while the body is alive),
///   spawn_release_latched (a release asked for before the body is ready), and
///   killcam_grace_until_ns and death_cam (releaseSpawn and openSpawnScreen,
///   which it calls for K, M, SPAWN NOW and the release).
struct DeathState {
    /// A respawn picked by the player (spawn screen, loadout re-pick) was published and its body
    /// has not arrived with armor above 0 (spawn-held or not) yet. A death publishes nothing.
    bool awaiting_respawn = false;
    /// This join has had a body since the funnel last (re)started (the join, a map change, a mode
    /// reset): only then does a respawn hold until SPAWN NOW.
    bool had_real_spawn = false;
    /// Set when a death edge ran in play and a kill-cam may still arrive; past it without one, the
    /// death lands.
    std::optional<std::int64_t> killcam_grace_until_ns;
    /// The current life's death was taken (a death edge ran); cleared by a live body (armor above
    /// 0, not spawn-held). One death starts one edge, whichever of its signals comes first.
    bool after_death = false;
    /// A death was taken with no body in the view and neither a body nor a refusal has come since
    /// (the server answers every death with one of them, in the death's tick).
    bool death_answer_pending = false;
    bool ego_had_body_last_frame = false;  ///< last frame's view had a body
    /// Last frame's view had a body that was not spawn-held.
    bool ego_unheld_body_last_frame = false;
    /// A body vanished with no death counted: until this wall time the shell waits for the
    /// death's count or a body before treating it as a body loss without a death.
    std::optional<std::int64_t> vanish_wait_until_ns;
    /// LocalPlayerView::respawn_refusals as last consumed (see updateDeath).
    std::uint32_t seen_respawn_refusals = 0;
    /// The current death was refused and its landing is still ahead, so the landing opens the
    /// spawn screen. Set when a refusal is consumed while a kill-cam or its start grace is on,
    /// and on a death edge whose refusal came before its count (refused_before_death). Cleared by
    /// openSpawnScreen, forgetSpawnPicks and a live body (armor above 0, not spawn-held).
    bool respawn_refused = false;
    /// A refusal was consumed while no death edge had run for the current life (after_death
    /// false): the refusal answered a death whose count has not arrived yet, so that death's edge
    /// awaits no answer and lands on the spawn screen. Cleared by that edge, a live body and
    /// forgetSpawnPicks. A refusal that answered no death edge keeps it set until a live body, so
    /// a later death of a held body lands on the spawn screen. This is accepted.
    bool refused_before_death = false;
    /// The kill-cam (by its death time) the shell left itself (skipped or released), whose
    /// published view may still read active for a frame or two.
    std::optional<std::int64_t> dismissed_killcam_death_ns;
    /// The kill-cam (by its death time) whose camera is on screen.
    std::optional<std::int64_t> shown_killcam_death_ns;
    /// The wall time the first after-death view of this death (a kill-cam or the death cam)
    /// appeared; kept while either is on.
    std::optional<std::int64_t> killcam_shown_at_ns;
    std::optional<DeathCam> death_cam;  ///< the death cam on screen
    /// app_mode was k_playing at the end of last frame's updateDeath (a return to play from the
    /// spawn screen starts the death cam from the top view).
    bool played_last_frame = false;
    std::uint32_t seen_local_deaths = 0;  ///< SessionView::local_death.count as last seen
    std::uint32_t seen_killcam_ends = 0;  ///< SessionView::killcam.ends as last seen
    /// A key or click asked for the held body's release before it was ready; it is released the
    /// moment it is.
    bool spawn_release_latched = false;
    /// A loadout pick while the body was spawn-held, a respawn was awaited or a death answer was
    /// pending: this frame's updateDeath re-spawns the body with the new loadout.
    bool loadout_repick_pending = false;
    /// A loadout pick while the body was alive (armor above 0, not spawn-held, no respawn
    /// awaited): this frame's updateDeath tells the server through a reserve-only request at the
    /// remembered spot, so the go-live respawn builds the picked loadout.
    bool loadout_reservation_pending = false;
    /// This frame: the death cam shows its own pose (ui::deathCamPose has a value), not the
    /// player's own camera. Written by the shell (stepShell) before the assembly's frame start
    /// and again after updateDeath; the death module never reads it.
    /// \todo ISSUE 26-12-21-04 The death cam's posed flag lives on the death module's state
    bool death_cam_posed = false;
    /// This frame: a kill-cam is on screen (the published one, unless the shell left it).
    bool killcam_on = false;
    /// This frame: the after-death view has been on screen for app::killCamSkipDelay. The delay
    /// counts from the death.
    bool killcam_skip_allowed = false;
};

/// \brief Whether the published local body is still in its spawn hold: it exists and
///   local.state.live.vitals.spawn_hold_remaining_ns > 0. hold_until_release is not read, so a
///   timed hold (a first spawn, the go-live respawn) counts as much as one waiting for SPAWN NOW.
/// \detail False without a body and for a hold of exactly 0. heldForRelease(local) implies
///   spawnHeld(local).
[[nodiscard]] bool spawnHeld(LocalPlayerView const& local);

/// \brief Whether the published local body plays: it exists, has armor above 0 and is not
///   spawnHeld, so it acts on the input the sim receives.
[[nodiscard]] bool liveBody(LocalPlayerView const& local);

/// \brief Whether the published local body waits for SPAWN NOW: it exists, holds until release
///   and its hold has not run out to 0 (a hold of 0 is a live body whatever the flag says).
/// \detail True when local.has_body, local.state.spawn.hold_until_release and
///   local.state.live.vitals.spawn_hold_remaining_ns > 0; LocalPlayerView::spawn_hold_left is not
///   read.
[[nodiscard]] bool heldForRelease(LocalPlayerView const& local);

/// \brief The death state at the top of a frame, after the session view is read.
/// \detail killcam_on becomes the view's active kill-cam unless dismissed_killcam_death_ns names
///   it. spawn_screen_by_map_key clears when the spawn screen is not on screen. While it is set, a
///   kill-cam that is on but not yet shown is dismissed (a KillCamRequest k_skip is issued, it is
///   recorded as dismissed) and killcam_on goes false: M wins.
///   killcam_skip_allowed is true when app::killCamSkipDelay(`respawn_hold`) is not positive, or
///   killcam_shown_at_ns is set and at least that long before `now_ns`.
void beginDeathFrame(DeathState& state, ScreenState& screen, SessionView const& view,
                     std::int64_t now_ns, NanosecondI64 respawn_hold, RequestState& ids,
                     ShellRequests& requests);

/// \brief Records that a respawn was published: awaiting_respawn set.
void noteRespawnPublished(DeathState& state);

/// \brief Opens the spawn screen: the start grace and the death cam end, respawn_refused clears,
///   app_mode becomes k_birds_eye_select_spawn and the funnel notes it (noteSpawnScreenOpened:
///   the live pick, the pan and map-edit mode end, the spawn-exit nag ends, the map view reset is
///   pending).
void openSpawnScreen(DeathState& state, ScreenState& screen, FunnelState& funnel);

/// \brief Forgets every spawn pick and every pending respawn. In `funnel`: remembered_spawn,
///   published_spawn and spawn_veil_at_ns unset; have_live_pick, reopen_with_spot and
///   map_edit_mode false; spawn_pick_refused k_none. In `death`: awaiting_respawn,
///   spawn_release_latched, loadout_repick_pending, loadout_reservation_pending, had_real_spawn,
///   after_death, death_answer_pending, respawn_refused and refused_before_death false;
///   killcam_grace_until_ns and
///   vanish_wait_until_ns unset. Nothing else changes (pending_loadout, its row and loadout_picks
///   stay; seen_respawn_refusals keeps the view's per-session count).
void forgetSpawnPicks(FunnelState& funnel, DeathState& death);

/// \brief SPAWN NOW: issues a SpawnReleaseRequest and returns to play at once.
/// \detail A set `killcam_death_ns` is recorded as dismissed; the death cam and the start
///   grace end; app_mode becomes k_playing and the funnel's picks end
///   (leaveSpawnPicks). spawn_release_latched is cleared: the release it waited for is this one,
///   so a still-held, ready next view fires no second SpawnReleaseRequest.
void releaseSpawn(DeathState& state, ScreenState& screen, FunnelState& funnel,
                  std::optional<std::int64_t> killcam_death_ns, RequestState& ids,
                  ShellRequests& requests);

/// \brief Performs one routed death command; every other command is ignored (nothing changes).
/// \detail "Dismiss" issues a KillCamRequest k_skip and records the kill-cam's death time as
///   dismissed. The death cam ends here only through releaseSpawn, openSpawnScreen or a set
///   cut_death_cam; a kill-cam's dismissal leaves it running. "Land" is where a death lands: play
///   while the view is waiting for its turn (updateDeath's "waiting"); else, with
///   state.respawn_refused, the spawn screen (openSpawnScreen) with funnel.reopen_with_spot =
///   ui::reopenWithSpot(join_funnel, whether a spot is remembered), as the map key sets it;
///   otherwise play (the grace ends, the funnel's picks end (leaveSpawnPicks), k_playing): the body
///   is held, or the death's answer is pending, or there was no death (updateDeath's bodiless rule
///   then decides). KillCamSkip is not gated here; routing applies killcam_skip_allowed before
///   emitting it.
///   - KillCamSkip: with a kill-cam on, dismiss it, killcam_on false; then the death lands.
///   - KillCamMapKey: a kill-cam on is dismissed, killcam_on false, the spawn screen opens,
///     funnel.reopen_with_spot is ui::reopenWithSpot(join_funnel, remembered spot) (as the funnel's
///     MapKey sets it) and spawn_screen_by_map_key is set.
///   - KillCamSkipAndRelease: a release-ready body is released (releaseSpawn, with the kill-cam's
///     death time when one is on); otherwise a kill-cam on is dismissed with the grace ended,
///     the picks ended and k_playing, or without one app_mode becomes k_playing (the picks
///     untouched), and the release latches. killcam_on goes false; with cut_death_cam the death
///     cam ends, without it the death cam keeps running.
///   - KillCamSpawnNow: releaseSpawn (with the kill-cam's death time when one is on), killcam_on
///     false.
///   - KillCamInteract: issues a KillCamRequest k_interact.
///   - SpawnNow: releaseSpawn with no kill-cam.
///   - LatchSpawnRelease: the release latches; with cut_death_cam the death cam ends.
void applyDeathCommand(DeathState& state, ScreenState& screen, FunnelState& funnel,
                       ShellCommand const& command, SessionView const& view, RequestState& ids,
                       ShellRequests& requests);

/// \brief The kill-cam request for the cameras this frame: k_enter_killcam with the kill-cam's
///   viewer when one is on and none is shown yet, k_leave_killcam when none is on and one is
///   shown, else k_none.
[[nodiscard]] CameraRequest killcamCameraRequest(DeathState const& state, SessionView const& view);

/// \brief The death frame after the cameras' watching update: the kill-cam's enter and leave, the
///   death edge and the vanish wait, the death cam, the refusal, the release latch, the loadout
///   re-pick and reservation, the body's arrival, the grace and the after-death clock. Returns
///   k_start_death_zoom when the death cam runs at the end of the call with no kill-cam on and it
///   either started this frame or a kill-cam left this frame (the spectator camera flies free
///   under it again), else k_none. A death publishes no
///   respawn: the server answers it with a body held until release or a refusal.
/// \pre `in.view`, `in.config` and `in.session` are non-null.
/// \detail It runs after the cameras' updateWatching and reads screen.app_mode and
///   funnel.map_edit_mode as the watching start left them (startWatching sets k_playing and ends
///   map-edit mode). "Watching" is funnel.join_funnel.watching. "Waiting" for its turn is
///   `!view.local.has_body && view.local.bodiless_kind == ui::BodilessKind::k_waiting_turn`.
///   "Held" is heldForRelease of the view. A "live body" is a body with armor above 0 that is not
///   spawnHeld; "no live body" is its negation. "Counted" is a change of the view's
///   local_death.count from seen_local_deaths. In this order ("land" and "dismiss" as
///   applyDeathCommand defines them):
///   - A kill-cam entering (on, none shown) becomes the shown one, starts the after-death clock
///     when unset, ends the grace, the picks end and k_playing. A kill-cam leaving (off, one
///     shown) clears the shown one and, when the view's kill-cam end count rose and the shell did
///     not dismiss it itself, lands.
///   - The death edge runs outside a tutorial, not watching, with after_death false, when either
///     (a) last frame's view had a body that was not spawn-held (ego_unheld_body_last_frame) and
///     this frame's is held, or (b) counted and no live body. A body that vanished (a body last
///     frame, none now) with neither is no edge yet: only where an edge is allowed (outside a
///     tutorial, not watching, after_death false), vanish_wait_until_ns is set to in.now_ns +
///     app::k_killcam_start_grace_ns when unset. A frame at or past vanish_wait_until_ns without
///     an edge clears it (whatever else holds): the loss counts as one without a death and the
///     bodiless rule below decides. A body lost while after_death is set (a held body that never
///     went live) starts no vanish wait, so in play the bodiless rule opens the spawn screen at
///     once. On the edge: after_death is set, map-edit mode ends, vanish_wait_until_ns clears,
///     death_answer_pending becomes (no body, not waiting and not refused_before_death), and
///     nothing is published; with refused_before_death (the death's refusal came before its
///     count) it clears and respawn_refused is set, so the death lands on the spawn screen, after
///     a kill-cam that is on. In play with no kill-cam on, in.session->killcam_possible, a
///     positive app::killCamLead(context.respawn_hold) and no counted cause k_suicide this frame
///     (a suicide has no replay) start the grace (app::k_killcam_start_grace_ns); otherwise the
///     death lands. Every edge, for every cause and whatever config.kill_cam says, outside a
///     replay and with in.supports_mouselook (the edge already excludes the tutorial and
///     watching), starts the death cam: death_cam = {ui::deathZoomStartPose(
///     cameras.last_live_ego_pos_mm, cameras.last_live_body_yaw), from_top false, in.now_ns}, a
///     kill-cam on screen or not. ego_had_body_last_frame and ego_unheld_body_last_frame then
///     take this frame's view.
///   - Counted: seen_local_deaths takes the count.
///   - A refusal: view.local.respawn_refusals differs from seen_respawn_refusals and no live body
///     (a refusal that arrives while a body is live waits for the first frame without one). It is
///     consumed: seen_respawn_refusals takes the value; death_answer_pending, awaiting_respawn and
///     spawn_release_latched clear; with after_death false, refused_before_death is set. Then,
///     outside a tutorial and not watching: with a kill-cam on or the grace running,
///     respawn_refused is set (the landing opens the spawn screen); else in play the spawn screen
///     opens as the landing opens it for respawn_refused; on any other screen nothing more happens.
///   - A latched release lapses when neither held nor death_answer_pending, off k_playing or with
///     a kill-cam on; else, once the body is release-ready and neither panels.settings_open nor
///     panels.loadout_screen_open, it fires (releaseSpawn, which clears the latch); while one of
///     those menus is open it stays latched.
///   - A loadout_repick_pending is consumed here, the frame the pick was made, whatever screen is
///     up: it is cleared, and when not in a tutorial, not watching, with a remembered spot, and
///     spawnHeld(view.local), state.awaiting_respawn as it stood when this call began, or
///     death_answer_pending, it ends map-edit mode and publishes at that spot with
///     `had_real_spawn` = (spawnHeld(view.local) ? the body's spawn.hold_until_release :
///     state.had_real_spawn), noteRespawnPublished when published, app_mode untouched; otherwise
///     nothing is published.
///   - A loadout_reservation_pending is consumed here too, the frame the pick was made, whatever
///     screen is up: it is cleared, and when not in a tutorial, not watching, view.local has a
///     body with armor above 0, and neither spawnHeld(view.local) nor state.awaiting_respawn held
///     when this call began, publishLoadoutReservation runs (nothing is noted with the death
///     module: awaiting_respawn, app_mode and map_edit_mode are untouched); otherwise nothing is
///     published.
///   - A body sets had_real_spawn and clears death_answer_pending. A body with armor above 0
///     (spawn-held or not) clears awaiting_respawn and leaves a spawn screen for play unless in
///     map-edit mode or held; a live body also clears after_death, respawn_refused and
///     refused_before_death. Otherwise, while waiting,
///     awaiting_respawn, death_answer_pending and spawn_release_latched are cleared; else
///     (the bodiless rule), outside a tutorial, in play, with neither awaiting_respawn nor
///     death_answer_pending, no vanish wait, not watching, and no kill-cam or grace (a running
///     death cam does not hold it), the spawn screen opens (openSpawnScreen).
///   - A grace past `in.now_ns` with no kill-cam on ends, landing when in play.
///   - The return from the spawn screen: in play now, played_last_frame false, no death cam,
///     after_death set, no live body, outside a tutorial and a replay, not watching and with
///     in.supports_mouselook, the death cam starts from the top view: death_cam = {start unused,
///     from_top true, in.now_ns}. played_last_frame then takes whether this frame ends in play.
///   - The death cam ends off k_playing, without in.supports_mouselook (in.backend_3d is never
///     read), watching, or with a live body. A kill-cam neither ends nor pauses it.
///   - The after-death clock starts with a kill-cam or the death cam on screen and clears when
///     neither is on.
[[nodiscard]] CameraRequest updateDeath(DeathState& state, ScreenState& screen, FunnelState& funnel,
                                        FrameInputs const& in, CameraState const& cameras,
                                        PanelFlags const& panels, FunnelContext const& context,
                                        RequestState& ids, ShellRequests& requests);

}  // namespace unbound::shell
