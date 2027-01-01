/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

// The join funnel's state and its spawn primitives: the team, loadout and spawn picks, the map
// screen's gesture state, the remembered spot, and the publishing of a spawn. The funnel commands
// (shell/funnel.hpp) and the death module (shell/death.hpp) both drive it.
namespace unbound::shell {

/// \brief The loadout notice on screen: its first line, the frame time (FrameInputs::now_ns) it was
///   shown at, its second line and whether it reports a refusal.
/// \detail An accepted saved-row pick: text loadoutSelectedText, reason empty, refused false. A
///   refused saved-row pick: text loadoutRefusedText, reason suitCapReasonText, refused true. A
///   capped spawn (confirmRespawn): text suitFullText, reason suitCapReasonText, refused true.
struct LoadoutNotice {
    std::string text;
    std::int64_t shown_at_ns = 0;
    std::string reason;    ///< second line; empty: none
    bool refused = false;  ///< drawn red, else amber
};

/// \brief The app-owned facts a spawn is published against, read when it is published.
struct FunnelContext {
    GameMap const& map;                   ///< the loaded map
    Slice active_slice{};                 ///< the session's active slice
    bool free_heading = false;            ///< the session runs with a free heading
    NanosecondI64 respawn_hold = 0 * ns;  ///< the session's spawn hold (its respawn delay)
};

/// \brief The join funnel carried from frame to frame.
struct FunnelState {
    /// Which of team -> loadout -> spawn is still owed before a body may be asked for; its
    /// team_count follows the server's broadcast and its has_body the published view.
    ui::JoinFunnel join_funnel;
    /// The team the server has this player on, as last seen playable: what pickingTeam falls
    /// back to when the funnel holds no pick of its own.
    std::uint8_t server_team = 0;
    std::uint32_t seen_forced_team_moves = 0;  ///< LocalPlayerView::forced_team_moves last seen
    std::uint32_t seen_mode_changes = 0;       ///< LocalPlayerView::mode_changes last seen
    /// The mouse-down point of a live spawn drag on the map screen; meaningful only while
    /// have_live_pick is set.
    Vec3d pending_spawn_point{0.0, 0.0, 0.0};
    float drag_anchor_px_x = 0.0F;  ///< the window pixel the live drag started at
    float drag_anchor_px_y = 0.0F;  ///< the window pixel the live drag started at
    bool have_live_pick = false;    ///< a spawn drag is live on the map screen
    bool map_pan_active = false;    ///< a right-button pan of the map view is live
    /// The last published spawn point and facing; a confirm with no click reuses it. Unset until
    /// the first spawn is published, and again once forgotten: a team, map or mode change, or its
    /// zone lost (forgetLostSpot, shell/funnel.hpp).
    std::optional<Slice> remembered_spawn;
    /// The loadout the next spawn uses; changed only by a loadout pick.
    Loadout pending_loadout = defaultLoadout(suit::SuitType::k_light);
    /// The saved loadout row (1-9) pending_loadout came from; unset for the loadout screen's
    /// working copy of a row it has no saved equal of.
    std::optional<int> pending_loadout_index;
    /// Accepted loadout picks so far; chooseLoadout returning true adds one.
    std::uint32_t loadout_picks = 0;
    /// Why the last spawn pick was refused (k_none when it was not); cleared by an accepted pick
    /// and in play.
    SpawnPickRefusal spawn_pick_refused = SpawnPickRefusal::k_none;
    /// The frame time (FrameInputs::now_ns, the steady clock since start) of the last map press
    /// refused with SpawnPickRefusal::k_outside_zone; cleared by an accepted map press, by
    /// leaveSpawnPicks and by endFunnelFrame while app_mode is k_playing. Drives the spawn veil.
    std::optional<std::int64_t> spawn_veil_at_ns;
    /// The spawn screen re-picks the next spawn for a live body (opened by M): a confirm there
    /// only reserves, the body is untouched.
    bool map_edit_mode = false;
    std::optional<LoadoutNotice> loadout_notice;  ///< the notice on screen, if any
    double client_respawn_delay_s = 0.0;          ///< the server's announced respawn delay
    /// `config.respawn_delay_s` at launch: the delay local play and a listen host announced, so a
    /// later settings edit applies only after a restart.
    double launch_respawn_delay_s = 0.0;
    double client_reservation_distance_m = 0.0;  ///< the server's announced reservation distance
    /// The frame time (FrameInputs::now_ns, the steady clock since start) M or Escape last tried
    /// to leave the spawn screen with nothing to confirm: the owed panel's blinking border and the
    /// own zones' blink run from it.
    std::optional<std::int64_t> spawn_exit_refused_at_ns;
    /// A published (not reserve-only) spawn at this point and facing that the app has not applied
    /// yet (takeFunnelAppEffects).
    std::optional<Slice> published_spawn;
    /// The spawn screen opened and the app has not reset the map view to the whole-map fit yet
    /// (takeFunnelAppEffects).
    bool map_view_reset_pending = false;
    /// The player reopened SELECT TEAM on the spawn screen. A confirm or a watch start that
    /// returns to play leaves it set until the next opening clears it; funnelPanelsOf reads it
    /// every frame, but it has effect only on the spawn screen.
    bool team_panel_open = false;
    /// The spawn screen on screen was opened by M while ui::reopenWithSpot held: the only screen
    /// GameConfig::auto_close_spawn_screen governs. A confirm or a watch start that returns to
    /// play leaves it set until the next opening clears it; only spawn-screen picks read it.
    bool reopen_with_spot = false;
    /// The team button under the mouse, as the last frame's panel reported it.
    std::optional<std::uint8_t> hovered_team;
};

/// \brief Whether a pick leaves the spawn screen on screen.
enum class AfterPick : std::uint8_t {
    k_close,      ///< the pick returns to play
    k_keep_open,  ///< the spawn screen stays; a reserve-only pick keeps map_edit_mode
};

/// \brief What the app must apply after a funnel or death call.
struct FunnelAppEffects {
    /// A spawn was published at this point and facing: in local play the active slice becomes
    /// it; the renderer learns the slice and drops its trails; the mouselook look re-seeds along
    /// the facing.
    std::optional<Slice> published_spawn;
    bool reset_map_view = false;  ///< the map view resets to the whole-map fit
};

/// \brief The funnel at launch: a replay watches from the start (ui::pickWatch); the announced
///   respawn delay and reservation distance start at `config`'s, and `launch_respawn_delay_s` is
///   `config.respawn_delay_s`.
[[nodiscard]] FunnelState makeFunnelState(ShellSession const& session, GameConfig const& config);

/// \brief The respawn delay this session uses: the server's announced one for a joined client,
///   `state.launch_respawn_delay_s` (`config.respawn_delay_s` at launch, what the session thread
///   was started with) for local play and a listen host, so an edit of `respawn_delay_s` after
///   launch applies on the next start.
[[nodiscard]] double sessionRespawnDelayS(FunnelState const& state, ShellSession const& session);

/// \brief The spawn-reservation separation in mm the picker refuses against: the server's
///   announced distance for a joined client, `config.spawn_reservation_distance_m` otherwise,
///   times 1000.
[[nodiscard]] double sessionReservationDistanceMm(FunnelState const& state,
                                                  ShellSession const& session,
                                                  GameConfig const& config);

/// \brief The team whose zones the picker paints and judges a pick by: the funnel's picked team,
///   else server_team.
[[nodiscard]] std::uint8_t pickingTeam(FunnelState const& state);

/// \brief The view's live zone owners for `map`: view.match.zone_owners when it has exactly
///   map.zones.size() entries, else empty (the authored owners for every reader).
/// \detail Empty before the first match state, for a state without owners, and after a map change
///   until the new map's match state when the two maps' zone counts differ. The span points into
///   `view`.
[[nodiscard]] std::span<std::uint8_t const> zoneOwnersForMap(SessionView const& view,
                                                             GameMap const& map);

/// \brief The client's half of the spawn-refusal rule for `point` (render mm): sets
///   spawn_pick_refused to spawnPickRefusal against pickingTeam, zoneOwnersForMap of the view and
///   context.map, and every spawn marker of the view except one whose agent_id equals
///   `in.view->local.agent_id` (none is skipped while that is empty), at
///   sessionReservationDistanceMm; returns whether it is k_none.
/// \pre `in.view`, `in.config` and `in.session` are non-null.
[[nodiscard]] bool acceptSpawnPick(FunnelState& state, FrameInputs const& in,
                                   FunnelContext const& context, Vec3d const& point);

/// \brief Publishes a spawn at `point` facing `direction`; returns whether a (not reserve-only)
///   respawn was published.
/// \pre `in.view`, `in.config` and `in.session` are non-null.
/// \detail Nothing happens (false) when ui::canRequestSpawn refuses the funnel. When
///   acceptSpawnPick refuses `point` the result is false and only its spawn_pick_refused write
///   remains (nothing remembered, nothing issued). Otherwise the spot is remembered and a
///   RespawnRequest issued: the body makeSpawnState(context.map, point.x, point.y,
///   pending_loadout, context.respawn_hold), the loadout, the facing. In map_edit_mode, and
///   always in a tutorial session (session.tutorial_active), the request is reserve_only and the
///   result is false; with `after` k_close map_edit_mode ends and app_mode becomes k_playing, with
///   k_keep_open both are left as they are. Otherwise hold_until_release is `had_real_spawn`,
///   outside a tutorial, with a positive hold on the body; the slice is {point, direction} in local
///   play and context.active_slice otherwise; published_spawn is set to {point, direction}; the
///   result is true, for either `after`.
[[nodiscard]] bool publishRespawn(FunnelState& state, ScreenState& screen, FrameInputs const& in,
                                  FunnelContext const& context, bool had_real_spawn,
                                  Vec3d const& point, Vec3d const& direction, RequestState& ids,
                                  ShellRequests& requests, AfterPick after);

/// \brief Tells the server the loadout the next spawn uses without touching the body: issues one
///   reserve-only RespawnRequest at the remembered spot; returns whether one was issued.
/// \pre `in.view` and `in.session` are non-null.
/// \todo ISSUE 26-12-09-01 the `in` parameter and its \pre are unused
/// \detail Nothing happens (false) when ui::canRequestSpawn refuses the funnel or no spot is
///   remembered. Otherwise, with s = *remembered_spawn, the request has reserve_only true,
///   hold_until_release false, direction s.direction, loadout pending_loadout and initial_state
///   makeSpawnState(context.map, s.origin.x, s.origin.y, pending_loadout, context.respawn_hold);
///   its slice is left default. No spawn-pick check runs (the server places the spot), and
///   remembered_spawn, published_spawn, map_edit_mode and every other
///   funnel field are unchanged. The server records the request as the player's last spawn
///   request and moves its spawn marker; the body stays as it is.
[[nodiscard]] bool publishLoadoutReservation(FunnelState const& state, FrameInputs const& in,
                                             FunnelContext const& context, RequestState& ids,
                                             ShellRequests& requests);

/// \brief Ends the map screen's live spawn pick, its pan, map-edit mode, the spawn veil
///   (spawn_veil_at_ns), team_panel_open and reopen_with_spot.
void leaveSpawnPicks(FunnelState& state);

/// \brief The spawn screen opened: leaveSpawnPicks, the spawn-exit nag ends and the map view
///   reset is pending.
void noteSpawnScreenOpened(FunnelState& state);

/// \brief Returns and clears the pending app effects (published_spawn, map_view_reset_pending).
[[nodiscard]] FunnelAppEffects takeFunnelAppEffects(FunnelState& state);

}  // namespace unbound::shell
