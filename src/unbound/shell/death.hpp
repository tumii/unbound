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
#include "unbound/common/units.hpp"

// The local player's death in the shell: the death edge and its held re-spawn, the kill-cam's
// enter, skip and leave, the death zoom-out, the start grace and the release latch. The cameras
// follow it through CameraRequest; it writes the join funnel's pick state (FunnelState) directly.
namespace unbound::shell {

/// \brief The death zoom-out on screen: its start pose, the wall time it started, and whether the
///   dead body has gone (or is held) since; a live body after that is the respawn, which ends it.
struct DeathZoom {
    CameraPose start{};
    std::int64_t started_ns = 0;
    bool body_gone = false;
};

/// \brief How long the shell waits in play, bodiless, for a published re-spawn before it gives
///   up and opens the spawn screen.
inline constexpr std::int64_t k_respawn_arrival_timeout_ns = 2'000'000'000;

/// \brief The death state carried from frame to frame.
/// \detail The death module and the funnel (shell/funnel.hpp) write each other's state; this is
///   the accepted design, unlike a single writer per state datum. The death module writes into
///   FunnelState: map_edit_mode (cleared by a death edge and the held re-spawn), have_live_pick,
///   map_pan_active, team_panel_open and reopen_with_spot (leaveSpawnPicks, whenever it returns to
///   play or opens the spawn screen), spawn_exit_refused_at_ns and map_view_reset_pending
///   (noteSpawnScreenOpened, when it opens the spawn screen), and remembered_spawn,
///   spawn_pick_refused and published_spawn (publishRespawn, for the held re-spawn a death
///   publishes), and every spawn pick field forgetSpawnPicks clears (spawn_veil_at_ns too). The
///   funnel writes into DeathState: every field forgetSpawnPicks clears (on a map or mode change),
///   awaiting_respawn and automatic_respawn_in_flight (noteRespawnPublished, on a published spawn),
///   loadout_repick_pending (a loadout pick while the body is spawn-held or a respawn is awaited),
///   loadout_reservation_pending (a loadout pick while the body is alive),
///   spawn_release_latched (a release asked for before the body is ready), and
///   killcam_grace_until_ns, death_zoom and pending_crater_zoom (releaseSpawn and openSpawnScreen,
///   which it calls for K, M, SPAWN NOW and the release).
struct DeathState {
    /// A respawn was published and its body has not arrived alive yet: the stale dead snapshots
    /// of the window between publishing and the first live one do not count as a death.
    bool awaiting_respawn = false;
    /// This join has had a body since the funnel last (re)started (the join, a map change, a mode
    /// reset): only then does a respawn hold until SPAWN NOW.
    bool had_real_spawn = false;
    /// Set when a death published the held re-spawn and a kill-cam may still arrive; past it
    /// without one, the death lands.
    std::optional<std::int64_t> killcam_grace_until_ns;
    /// The pending respawn is the automatic held re-spawn a death or K published (the server may
    /// refuse it). Cleared by any later publish and by the next live body.
    bool automatic_respawn_in_flight = false;
    /// When the current bodiless wait for a published re-spawn began (see updateDeath); unset
    /// while no such wait runs.
    std::optional<std::int64_t> bodiless_wait_since_ns;
    bool ego_had_body_last_frame = false;  ///< the death edge's memory
    /// The kill-cam (by its death time) the shell left itself (skipped or released), whose
    /// published view may still read active for a frame or two.
    std::optional<std::int64_t> dismissed_killcam_death_ns;
    /// The kill-cam (by its death time) whose camera is on screen.
    std::optional<std::int64_t> shown_killcam_death_ns;
    /// The wall time the first after-death view of this death (a kill-cam or the zoom-out)
    /// appeared; kept across a crater's hand-over from its replay to the zoom.
    std::optional<std::int64_t> killcam_shown_at_ns;
    std::optional<DeathZoom> death_zoom;  ///< the death zoom-out on screen
    /// A crater's zoom-out start pose, waiting for its replay to end on its own (or the grace).
    std::optional<CameraPose> pending_crater_zoom;
    std::uint32_t seen_local_deaths = 0;  ///< SessionView::local_death.count as last seen
    /// The last death edge published the held re-spawn (app::afterDeathView); outlives the held
    /// body's arrival.
    bool death_respawn_published = false;
    std::uint32_t seen_killcam_ends = 0;  ///< SessionView::killcam.ends as last seen
    /// A key or click asked for the held body's release before it was ready; it is released the
    /// moment it is.
    bool spawn_release_latched = false;
    /// A loadout pick while the body was spawn-held or a respawn was awaited: this frame's
    /// updateDeath re-spawns the body with the new loadout.
    bool loadout_repick_pending = false;
    /// A loadout pick while the body was alive (armor above 0, not spawn-held, no respawn
    /// awaited): this frame's updateDeath tells the server through a reserve-only request at the
    /// remembered spot, so the go-live respawn builds the picked loadout.
    bool loadout_reservation_pending = false;
    /// This frame: a kill-cam is on screen (the published one, unless the shell left it).
    bool killcam_on = false;
    /// This frame: the after-death view has been on screen for app::killCamSkipDelay.
    bool killcam_skip_allowed = false;
};

/// \brief Whether the published local body is still in its spawn hold: it exists and
///   local.state.live.vitals.spawn_hold_remaining_ns > 0. hold_until_release is not read, so a
///   timed hold (a first spawn, the go-live respawn) counts as much as one waiting for SPAWN NOW.
/// \detail False without a body and for a hold of exactly 0. heldForRelease(local) implies
///   spawnHeld(local).
[[nodiscard]] bool spawnHeld(LocalPlayerView const& local);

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
///   recorded as dismissed and a waiting crater zoom dropped) and killcam_on goes false: M wins.
///   killcam_skip_allowed is true when app::killCamSkipDelay(`respawn_hold`) is not positive, or
///   killcam_shown_at_ns is set and at least that long before `now_ns`.
void beginDeathFrame(DeathState& state, ScreenState& screen, SessionView const& view,
                     std::int64_t now_ns, NanosecondI64 respawn_hold, RequestState& ids,
                     ShellRequests& requests);

/// \brief Records that a respawn was published: awaiting_respawn set, automatic_respawn_in_flight
///   cleared.
void noteRespawnPublished(DeathState& state);

/// \brief Opens the spawn screen: the start grace, the death zoom-out and a waiting crater zoom
///   end, app_mode becomes k_birds_eye_select_spawn and the funnel notes it
///   (noteSpawnScreenOpened: the live pick, the pan and map-edit mode end, the spawn-exit nag
///   ends, the map view reset is pending).
void openSpawnScreen(DeathState& state, ScreenState& screen, FunnelState& funnel);

/// \brief Forgets every spawn pick and every pending respawn. In `funnel`: remembered_spawn,
///   published_spawn and spawn_veil_at_ns unset; have_live_pick, reopen_with_spot and
///   map_edit_mode false; spawn_pick_refused k_none. In `death`: awaiting_respawn,
///   automatic_respawn_in_flight, spawn_release_latched, loadout_repick_pending,
///   loadout_reservation_pending, death_respawn_published and had_real_spawn false;
///   killcam_grace_until_ns and bodiless_wait_since_ns unset. Nothing else changes
///   (pending_loadout, its row and loadout_picks stay).
void forgetSpawnPicks(FunnelState& funnel, DeathState& death);

/// \brief SPAWN NOW: issues a SpawnReleaseRequest and returns to play at once.
/// \detail A set `killcam_death_ns` is recorded as dismissed; the death zoom-out, a waiting crater
///   zoom and the start grace end; app_mode becomes k_playing and the funnel's picks end
///   (leaveSpawnPicks). spawn_release_latched is cleared: the release it waited for is this one,
///   so a still-held, ready next view fires no second SpawnReleaseRequest.
void releaseSpawn(DeathState& state, ScreenState& screen, FunnelState& funnel,
                  std::optional<std::int64_t> killcam_death_ns, RequestState& ids,
                  ShellRequests& requests);

/// \brief Performs one routed death command; every other command is ignored (nothing changes).
/// \detail "Dismiss" issues a KillCamRequest k_skip, records the kill-cam's death time as
///   dismissed and drops a waiting crater zoom. "Land" is where a death lands: the spawn screen
///   (openSpawnScreen) when the view has no body, state.ego_had_body_last_frame is false and
///   app::afterDeathView(death_respawn_published) says so and the view is not waiting for its
///   turn (updateDeath's "waiting"); otherwise play (the grace ends, the
///   funnel's picks end (leaveSpawnPicks), k_playing). updateDeath sets ego_had_body_last_frame to
///   this frame's has_body before its own lands, so inside updateDeath, and in any call after it in
///   the same frame, the field means "a body this frame"; during routing (before updateDeath) and
///   on updateDeath's kill-cam-leaving path it is last frame's. KillCamSkip is not gated here;
///   routing applies killcam_skip_allowed before emitting it.
///   - KillCamSkip: with a kill-cam on, dismiss it, killcam_on false, land; else the zoom-out
///     ends and the death lands.
///   - KillCamMapKey: a kill-cam on is dismissed, killcam_on false, the spawn screen opens,
///     funnel.reopen_with_spot is ui::reopenWithSpot(join_funnel, remembered spot) (as the funnel's
///     MapKey sets it) and spawn_screen_by_map_key is set.
///   - KillCamSkipAndRelease: a release-ready body is released (releaseSpawn, with the kill-cam's
///     death time when one is on); otherwise a kill-cam on is dismissed with the grace ended,
///     the picks ended and k_playing, or without one the zoom-out ends and app_mode becomes
///     k_playing (the picks untouched), and the release latches. killcam_on goes false.
///   - KillCamSpawnNow: releaseSpawn (with the kill-cam's death time when one is on), killcam_on
///     false.
///   - KillCamInteract: issues a KillCamRequest k_interact.
///   - SpawnNow: releaseSpawn with no kill-cam.
///   - LatchSpawnRelease: the release latches.
void applyDeathCommand(DeathState& state, ScreenState& screen, FunnelState& funnel,
                       ShellCommand const& command, SessionView const& view, RequestState& ids,
                       ShellRequests& requests);

/// \brief The kill-cam request for the cameras this frame: k_enter_killcam with the kill-cam's
///   viewer when one is on and none is shown yet, k_leave_killcam when none is on and one is
///   shown, else k_none.
[[nodiscard]] CameraRequest killcamCameraRequest(DeathState const& state, SessionView const& view);

/// \brief The death frame after the cameras' watching update: the kill-cam's enter and leave, the
///   death edge, the zoom-out, the release latch, the loadout re-pick, the body's arrival, the
///   grace and the after-death clock. Returns k_start_death_zoom when a zoom-out started this
///   frame, else k_none.
/// \pre `in.view`, `in.config` and `in.session` are non-null.
/// \detail It runs after the cameras' updateWatching and reads screen.app_mode and
///   funnel.map_edit_mode as the watching start left them (startWatching sets k_playing and ends
///   map-edit mode). "Watching" is funnel.join_funnel.watching. "Waiting" for its turn is
///   `!view.local.has_body && view.local.bodiless_kind == ui::BodilessKind::k_waiting_turn`. While
///   waiting, the death edge publishes no held re-spawn; a landing enters play; and instead of the
///   spawn screen opening, awaiting_respawn, automatic_respawn_in_flight and
///   spawn_release_latched are cleared. "Publish the held re-spawn" ends
///   map-edit mode and, with a remembered spot, calls publishRespawn at it with
///   state.had_real_spawn; without one nothing is published. A loadout_repick_pending is consumed
///   here, the frame the pick was made, whatever screen is up: it is cleared, and when not in a
///   tutorial, not watching, with a remembered spot, and spawnHeld(view.local) or
///   state.awaiting_respawn as it stood when this call began, it ends map-edit mode and publishes
///   at that spot with `had_real_spawn` = (spawnHeld(view.local) ? the body's
///   spawn.hold_until_release : state.had_real_spawn), noteRespawnPublished when published,
///   app_mode untouched; otherwise nothing is published.
///   A loadout_reservation_pending is consumed here too, after the re-pick, the frame the pick
///   was made, whatever screen is up: it is cleared, and when not in a tutorial, not watching,
///   view.local has a body with armor above 0, and neither spawnHeld(view.local) nor
///   state.awaiting_respawn held when this call began, publishLoadoutReservation runs (nothing
///   is noted with the death module: awaiting_respawn, automatic_respawn_in_flight, app_mode and
///   map_edit_mode are untouched); otherwise nothing is published. In this order ("land" and
///   "dismiss" as applyDeathCommand defines them; "held" is heldForRelease of the view):
///   - A kill-cam entering (on, none shown) becomes the shown one, starts the after-death clock
///     when unset, ends the grace, the picks end and k_playing. A kill-cam leaving (off, one
///     shown) clears the shown one and, when the view's kill-cam end count rose and the shell did
///     not dismiss it itself, lands.
///   - The death edge (a body last frame, none now; not in a tutorial nor watching) ends map-edit
///     mode and, not waiting, after a real spawn with a remembered spot, publishes the held
///     re-spawn; a published respawn is noted (noteRespawnPublished) and becomes the automatic one
///     in flight and death_respawn_published. In play with no kill-cam on, a published held
///     re-spawn with in.session->killcam_possible, a positive
///     app::killCamLead(context.respawn_hold) and no rise of the local death count with cause
///     k_suicide this frame (a suicide has no replay) starts the grace
///     (app::k_killcam_start_grace_ns); otherwise the death lands.
///   - A rise of the local death count, outside a tutorial, a replay and watching, with
///     in.supports_mouselook and app::deathZoomFollows(cause, kill_cam): a suicide starts the
///     zoom-out from ui::deathZoomStartPose(cameras.last_ego_pos_mm, cameras.last_body_yaw) at
///     once (k_start_death_zoom); a crater keeps that pose waiting when app_mode is k_playing at
///     this point and drops it otherwise (no zoom starts on a later return to play).
///   - A latched release lapses when nothing is held or in flight, off k_playing or with a
///     kill-cam on; else, once the body is release-ready and neither panels.settings_open nor
///     panels.loadout_screen_open, it fires (releaseSpawn, which clears the latch); while one of
///     those menus is open it stays latched.
///   - A pending loadout re-pick clears the frame the pick was made and, as described above,
///     re-spawns a spawn-held body or an awaited respawn at the remembered spot with the new
///     loadout.
///   - A pending loadout reservation clears the frame the pick was made and, as described above,
///     sends a live body's new loadout to the server as a reserve-only request.
///   - A body sets had_real_spawn. A live body (armor above 0) clears awaiting_respawn and the
///     automatic respawn, and leaves a spawn screen for play unless in map-edit mode or held.
///     Otherwise, while waiting, those two and spawn_release_latched are cleared; else, outside a
///     tutorial, in play, with nothing awaited, not watching, and no kill-cam,
///     grace, zoom-out or crater zoom, the spawn screen opens.
///     Else, outside a tutorial, in play, with a respawn awaited or in flight
///     (awaiting_respawn or automatic_respawn_in_flight), no body, not waiting, not watching and
///     no kill-cam, grace or waiting crater zoom (a running zoom-out counts: without a body it
///     never ends by itself): the first such frame sets
///     bodiless_wait_since_ns to in.now_ns; a frame at or past bodiless_wait_since_ns +
///     k_respawn_arrival_timeout_ns clears awaiting_respawn, automatic_respawn_in_flight,
///     spawn_release_latched and bodiless_wait_since_ns, opens the spawn screen
///     (openSpawnScreen) and sets funnel.reopen_with_spot to ui::reopenWithSpot(join_funnel,
///     whether a spot is remembered), as the map key does. Any frame outside that state clears
///     bodiless_wait_since_ns, so the 2 s count only consecutive such frames (a kill-cam, a grace
///     or a waiting crater zoom restarts it). openSpawnScreen ends a running zoom-out.
///   - A grace past `in.now_ns` with no kill-cam on ends, landing when in play.
///   - A waiting crater zoom with no kill-cam or grace, in play, starts (k_start_death_zoom).
///   - The zoom-out ends off k_playing, without in.supports_mouselook (in.backend_3d is never
///     read) or watching; else no body or a held one marks the body gone, and a live body after
///     that ends it.
///   - The after-death clock starts with a kill-cam or zoom-out on screen and clears when neither
///     is on nor a crater zoom waits.
/// \todo ISSUE 26-09-30-35 Held re-spawn published without a death or stale
[[nodiscard]] CameraRequest updateDeath(DeathState& state, ScreenState& screen, FunnelState& funnel,
                                        FrameInputs const& in, CameraState const& cameras,
                                        PanelFlags const& panels, FunnelContext const& context,
                                        RequestState& ids, ShellRequests& requests);

}  // namespace unbound::shell
