/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "src/unbound/shell/death.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"

// The join funnel and the map/spawn screen: the server's team and mode adopted from the view, the
// team, loadout and spawn picks, the press/drag/release spawn gesture, confirm, and the M, K and
// Escape keys on and off the spawn screen. The state is FunnelState (shell/funnel_state.hpp).
namespace unbound::shell {

/// \brief The spawn screen's panel states for this frame:
///   ui::funnelPanels({state.join_funnel, state.team_panel_open, !session.tutorial_active}).
[[nodiscard]] ui::FunnelPanels funnelPanelsOf(FunnelState const& state,
                                              ShellSession const& session);

/// \brief The spawn screen's column in a UI `ui_width` logical px wide: ui::funnelColumnLayout
///   of the frame anchored k_loadout_panel_margin_px from the top-right corner,
///   k_funnel_dialog_width_px wide, with that margin as the gap (render/view_tuning.hpp).
[[nodiscard]] ui::FunnelColumnLayout funnelColumnLayoutFor(float ui_width, std::uint8_t team_count,
                                                           bool roles);

/// \brief The funnel at the top of a frame, after the session view is read.
/// \todo ISSUE 26-10-17-16 The funnel module's interim shape
/// \detail In a tutorial (`session.tutorial_active`) app_mode becomes k_playing unless
///   screen.spawn_screen_by_map_key (M opened the spawn screen, which stays up). The server's
///   announced respawn delay and reservation distance are copied from the view's session info. A
///   changed LocalPlayerView::mode_changes resets the funnel with
///   ui::resetFunnelForMode(join_funnel, view.team_count, keep), keep =
///   teamKeptAcrossModeChange(view.match.mode, rulesFor(view.match.mode).life, view.team_count, t),
///   where t is k_spectator_team while watching, else the funnel's team (k_spectator_team when
///   none). It then forgets every spawn pick and pending respawn (forgetSpawnPicks) and opens the
///   spawn screen (openSpawnScreen), from whatever screen was up. The funnel then follows the
///   view's team count (ui::syncTeamCount: a picked team the count lacks returns to the team
///   step).
///   The funnel and the death module write each other's state, the accepted design (unlike a
///   single writer per datum): the funnel writes DeathState's had_real_spawn, awaiting_respawn,
///   loadout_repick_pending and spawn_release_latched, and, through forgetSpawnPicks,
///   releaseSpawn and openSpawnScreen, after_death, death_answer_pending, respawn_refused,
///   refused_before_death, the vanish wait, its kill-cam grace and death cam; the death module
///   writes FunnelState's map_edit_mode, the gesture flags, the exit nag, the map-view reset and,
///   for the loadout re-pick, remembered_spawn, spawn_pick_refused and published_spawn (DeathState
///   lists them field by field).
///   Frame order (shell::stepShell): this runs before the frame's map
///   change (restartFunnelForMapChange) and followSessionMap, so a map change in the same frame as
///   a mode change ends at the team step either way.
///   In a tutorial session (`session.tutorial_active`) whose view names a playable server team
///   (ui::teamPlayable(view.local.server_team, view.team_count)), the funnel takes that team as
///   its own (`join_funnel.team`), counts the loadout step as done (`loadout_confirmed`) and is
///   not watching -- every frame, without issuing a TeamRequest: the tutorial director owns the
///   ego's team, so the funnel never walks team -> loadout there, and canRequestSpawn holds
///   whether or not the ego has a body. An unplayable server team leaves the funnel as it is.
///   After the team count sync, while view.match.mode_announced or in a tutorial session,
///   ui::syncModeRoles(join_funnel, view.match.mode_announced && modeHasRoles(view.match.mode) &&
///   !session.tutorial_active): the role step is owed only in an announced mode with roles
///   outside a tutorial. An unannounced mode outside a tutorial (the window after a map load
///   until the next match state) leaves join_funnel.roles and join_funnel.role as they were; the
///   role is dropped by a map change (restartFunnelForMapChange), a mode change
///   (resetFunnelForMode) or an announced mode without roles.
///   In a tutorial session the mode branch's openSpawnScreen overrides the tutorial's k_playing,
///   so the spawn screen is up for that frame.
///   When join_funnel.team ends this call different from how it began (a mode change that drops
///   the team, a team the count lacks), remembered_spawn and reopen_with_spot reset; the tutorial's
///   write of an unchanged team resets nothing.
void beginFunnelFrame(FunnelState& state, ScreenState& screen, DeathState& death,
                      SessionView const& view, ShellSession const& session);

/// \brief The app loaded another map: the funnel starts over (ui::restartFunnelForMap), every
///   spawn pick and pending respawn is forgotten (forgetSpawnPicks), team_panel_open clears and
///   the spawn screen opens (openSpawnScreen) from whatever screen was up.
/// \detail Afterwards no command publishes a spawn until a team (unless watching), a loadout and
///   a spot have been picked on the new map: RespawnKey and SpawnScreenExit find
///   no remembered spot, and the death module has nothing in flight.
void restartFunnelForMapChange(FunnelState& state, ScreenState& screen, DeathState& death);

/// \brief The screen after the session's map is known: from k_connecting, a session info with a
///   map name opens the spawn screen; the map pan ends, team_panel_open and reopen_with_spot
///   clear (this screen is not a reopen) and the map view reset is pending. Nothing happens
///   otherwise. (A map change in play is restartFunnelForMapChange's.)
void followSessionMap(FunnelState& state, ScreenState& screen, SessionView const& view);

/// \brief Confirms a spawn at `point` facing `direction`: publishRespawn with `after` and, as
///   its had_real_spawn, the body's spawn.hold_until_release while spawnHeld(view.local) (a
///   re-pick during a spawn countdown is a new request of the countdown's own kind: a first
///   spawn's re-pick releases by itself, a held body's still waits for SPAWN NOW), else
///   death.had_real_spawn; a published one is noted with the death module
///   (noteRespawnPublished) and, only for AfterPick::k_close, app_mode becomes k_playing. Publishes
///   nothing (and changes nothing) while the view has no body and ui::teamOutOfLives(view.match,
///   the funnel's team, 0 when none is picked). With a view, when
///   ui::suitAllowedForTeam(view.match, ui::localBodyTeam of view.local, the funnel's team (0 when
///   none), pending_loadout.suit, ui::bodiesInSuit(*view.others, that team, that suit)) is false,
///   nothing is published: loadout_notice becomes LoadoutNotice{app::suitFullText(that suit),
///   in.now_ns, app::suitCapReasonText(that suit, its thirds, its cap, its taken count, computed as
///   for chooseSavedLoadout), true} and the funnel is back at its loadout step
///   (join_funnel.loadout_confirmed false).
/// \pre As publishRespawn.
void confirmRespawn(FunnelState& state, ScreenState& screen, DeathState& death,
                    FrameInputs const& in, FunnelContext const& context, Vec3d const& point,
                    Vec3d const& direction, RequestState& ids, ShellRequests& requests,
                    AfterPick after);

/// \brief Takes `loadout` (from saved row `index`, unset for a loadout with no row) for the next
///   spawn; returns false and changes nothing when ui::suitAllowedForTeam(view.match,
///   ui::localBodyTeam of view.local, the funnel's team (0 when none is picked), its suit,
///   ui::bodiesInSuit(*view.others, that team, that suit)) is false.
/// \detail Sets pending_loadout and pending_loadout_index, adds one to loadout_picks, confirms the
/// funnel's loadout step
///   (ui::confirmLoadout, a no-op before a team pick or while watching), and sets
///   death.loadout_repick_pending when spawnHeld(view.local), death.awaiting_respawn or
///   death.death_answer_pending;
///   otherwise, when view.local has a body with armor above 0, sets
///   death.loadout_reservation_pending. A refused pick sets neither.
bool chooseLoadout(FunnelState& state, DeathState& death, SessionView const& view,
                   std::optional<int> index, Loadout const& loadout);

/// \brief Takes saved loadout row `index` (`loadout`, named `name`) as chooseLoadout does. Only
///   while a team is picked and not watching, a notice is set at `now_ns`: when it was taken,
///   LoadoutNotice{app::loadoutSelectedText(name), now_ns, "", false}; when chooseLoadout refused
///   it, LoadoutNotice{app::loadoutRefusedText(name), now_ns, app::suitCapReasonText(suit,
///   view.match.suit_cap_thirds[suit], suitCap(thirds, ui::suitCapTeamSize(view.match,
///   ui::localBodyTeam of view.local, team)), ui::bodiesInSuit(*view.others, team, suit)), true}
///   with suit = loadout.suit and team the funnel's team. A refused pick changes nothing else (no
///   pending loadout, pick count or screen change). Then, when it was taken, app_mode is
///   k_birds_eye_select_spawn and ui::spawnScreenClosesOnPick(k_loadout, state.reopen_with_spot,
///   `auto_close`, `tutorial`): the exit nag ends (spawn_exit_refused_at_ns resets),
///   leaveSpawnPicks, app_mode becomes k_playing. Nothing else is recorded: updateDeath re-spawns a
///   pending re-pick on any screen.
void chooseSavedLoadout(FunnelState& state, ScreenState& screen, DeathState& death,
                        SessionView const& view, int index, Loadout const& loadout,
                        std::string_view name, std::int64_t now_ns, bool auto_close, bool tutorial);

/// \brief Performs one routed funnel command; every other command is ignored (nothing changes).
/// \pre `in.view`, `in.config` and `in.session` are non-null.
/// \detail "Held" is heldForRelease of the view; "waiting" is held or
///   death.death_answer_pending; "alive" is the funnel's has_body and not held.
///   Every confirm below passes AfterPick::k_close, except MapRelease.
///   - PickTeam: the funnel's own team, not watching and no auto_pending -> team_panel_open
///     clears and, when join_funnel.roles, join_funnel.role is unset (the role step follows); no
///     TeamRequest. Otherwise ui::pickTeam; an accepted pick issues TeamRequest{team, role k_flex}
///     and clears team_panel_open; one that changes the team resets remembered_spawn and
///     reopen_with_spot.
///   - AutoTeam: ui::requestAutoTeam and a TeamRequest with auto_pick and role k_flex;
///     team_panel_open clears.
///   - PickRole: ui::pickRole; an accepted pick issues TeamRequest{*join_funnel.team, role}. A
///     refused one changes nothing.
///   - Spectate: a TeamRequest with spectate, after ui::pickWatch unless
///     ui::isLocalDuelist(view.match) (a duelist's request is a forfeit: the funnel does not
///     park watching; the server's promotion moves the player to spectators); team_panel_open
///     clears. A bodiless non-duelist on the spawn screen leaves it at once (leaveSpawnPicks,
///     k_playing), already watching or not; with a body the watch start ends the screen.
///   - RespawnKey: waiting -> on the spawn screen, or in play with no body held, the picks end,
///     app_mode becomes k_playing and the release fires (releaseSpawn) when the view says it is
///     ready, else it latches (death.spawn_release_latched); in play with a held body nothing
///     happens. Not waiting, on the spawn screen with a body in its spawn countdown (spawnHeld)
///     -> the picks end and app_mode becomes k_playing; nothing is published and the countdown
///     goes on. Not waiting, with a body and off the spawn screen -> a SuicideRequest. Otherwise,
///     with ui::canRequestSpawn, no join_funnel.auto_pending (the key waits for the server's
///     team) and a remembered spot -> confirmRespawn there.
///   - MapKey: openSpawnScreen (death), then map_edit_mode is ui::mapKeyReopen(alive and not
///     spawnHeld)'s preserve_body (a body still in its spawn countdown is re-placed by a pick,
///     a new spawn request that starts the countdown over (confirmRespawn); a live body past it
///     is kept and the pick only reserves),
///     reopen_with_spot is ui::reopenWithSpot(join_funnel, remembered spot) and
///     spawn_screen_by_map_key is set.
///   - SpawnScreenExit: ui::spawnScreenExit for its key over (watching, canRequestSpawn,
///     remembered spot, alive, waiting): k_return ends the nag and the picks and goes to play;
///     k_confirm is confirmRespawn at the remembered spot; k_refuse sets spawn_exit_refused_at_ns
///     to in.now_ns.
///   - MapPanStart / MapPanEnd: map_pan_active set / cleared.
///   - MapPress: a pick that acceptSpawnPick takes becomes pending_spawn_point (its y set to 0 in
///     a networked session without a free heading) with the press pixel as the drag anchor, and
///     have_live_pick is set and spawn_veil_at_ns clears; a pick refused with k_outside_zone sets
///     spawn_veil_at_ns to in.now_ns; a missing pick or any other refusal changes nothing else.
///   - MapRelease: have_live_pick clears and confirmRespawn runs at pending_spawn_point facing
///     ui::spawnDirectionFromDrag(pending_spawn_point, release pick, pixels moved from the
///     anchor: the Euclidean distance from (drag_anchor_px_x, drag_anchor_px_y) to the release
///     pixel), with AfterPick::k_close when ui::spawnScreenClosesOnPick(k_spawn,
///     reopen_with_spot, in.config->auto_close_spawn_screen, in.session->tutorial_active), else
///     k_keep_open. It reads pending_spawn_point whether or not have_live_pick was set: routing
///     gives MapRelease only while have_live_pick (routeEventStep's k_spawn_drag_release), which
///     keeps a stale point from being confirmed.
void applyFunnelCommand(FunnelState& state, ScreenState& screen, DeathState& death,
                        ShellCommand const& command, FrameInputs const& in,
                        FunnelContext const& context, RequestState& ids, ShellRequests& requests);

/// \brief Performs the last frame's panel clicks (in.panel_actions).
/// \pre As applyFunnelCommand.
/// \detail In this order: hovered_team, open_team_panel, loadout_screen_select, pick_team,
///   auto_team, pick_role, spectate, funnel_loadout (each one sees what the earlier ones changed).
///   hovered_team is copied to the funnel on every call; open_team_panel sets
///   team_panel_open when funnelPanelsOf's team is k_done and is ignored otherwise.
///   loadout_screen_select is chooseLoadout with its row and never leaves the screen; pick_team,
///   auto_team, pick_role and spectate act as PickTeam, AutoTeam, PickRole and Spectate, except in
///   a tutorial session (in.session->tutorial_active), where they are dropped (no TeamRequest);
///   funnel_loadout is chooseSavedLoadout at in.now_ns with in.config->auto_close_spawn_screen and
///   in.session->tutorial_active.
///   Frame order (shell::stepShell): this runs before the frame's events and before this frame's
///   syncFunnelFromView, so it reads has_body and server_team as last frame's sync
///   left them against this frame's view.
void applyFunnelPanelActions(FunnelState& state, ScreenState& screen, DeathState& death,
                             FrameInputs const& in, FunnelContext const& context, RequestState& ids,
                             ShellRequests& requests);

/// \brief The funnel follows the view's local player: the funnel's has_body, server_team when the
/// view's team is playable under the funnel's team
///   count, a pending auto-join's answer (ui::adoptServerTeam), and a changed forced-move count's
///   team (ui::adoptForcedTeam). team_panel_open clears when adoptServerTeam returns true or
///   adoptForcedTeam changes the funnel. When join_funnel.team ends this call different from how
///   it began, remembered_spawn and reopen_with_spot reset.
void syncFunnelFromView(FunnelState& state, SessionView const& view);

/// \brief Forgets a remembered spot whose zone the picking team lost: when
///   spawnSpotLost(map, pickingTeam(state), zoneOwnersForMap(view, map), the spot's x, y),
///   remembered_spawn and reopen_with_spot reset.
/// \detail Nothing else changes: no request is issued, the screen stays. Nothing happens without a
///   remembered spot, and while zoneOwnersForMap(view, map) is empty.
///   Frame order (shell::stepShell): right after syncFunnelFromView, before updateDeath.
void forgetLostSpot(FunnelState& state, SessionView const& view, GameMap const& map);

/// \brief The cameras started watching: map-edit mode ends and app_mode becomes k_playing.
void startWatching(FunnelState& state, ScreenState& screen);

/// \brief The end of the funnel's frame: in play a spawn pick refusal is spent (k_none) and
///   spawn_veil_at_ns clears.
void endFunnelFrame(FunnelState& state, ScreenState const& screen);

}  // namespace unbound::shell
