/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/funnel_state.hpp"

#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"

namespace unbound::shell {

FunnelState makeFunnelState(ShellSession const& session, GameConfig const& config) {
    FunnelState state;
    if (session.replay_mode) ui::pickWatch(&state.join_funnel);
    state.client_respawn_delay_s = config.respawn_delay_s;
    state.launch_respawn_delay_s = config.respawn_delay_s;
    state.client_reservation_distance_m = config.spawn_reservation_distance_m;
    return state;
}

double sessionRespawnDelayS(FunnelState const& state, ShellSession const& session) {
    if (session.net_mode == ShellNetMode::k_joined_client) return state.client_respawn_delay_s;
    return state.launch_respawn_delay_s;
}

double sessionReservationDistanceMm(FunnelState const& state, ShellSession const& session,
                                    GameConfig const& config) {
    double const metres = session.net_mode == ShellNetMode::k_joined_client
                              ? state.client_reservation_distance_m
                              : config.spawn_reservation_distance_m;
    return metres * 1000.0;
}

std::uint8_t pickingTeam(FunnelState const& state) {
    return state.join_funnel.team.value_or(state.server_team);
}

std::span<std::uint8_t const> zoneOwnersForMap(SessionView const& view, GameMap const& map) {
    if (view.match.zone_owners.size() != map.zones.size()) return {};
    return view.match.zone_owners;
}

bool acceptSpawnPick(FunnelState& state, FrameInputs const& in, FunnelContext const& context,
                     Vec3d const& point) {
    SessionView const& view = *in.view;
    std::vector<SpawnPoint> reservations;
    reservations.reserve(view.spawn_markers->size());
    for (SpawnMarkerTag const& m : *view.spawn_markers) {
        if (view.local.agent_id && m.agent_id == *view.local.agent_id) continue;
        reservations.push_back(SpawnPoint{m.origin.x, m.origin.y, m.team_id});
    }
    state.spawn_pick_refused = spawnPickRefusal(
        context.map, pickingTeam(state), zoneOwnersForMap(view, context.map), point.x, point.y,
        reservations, sessionReservationDistanceMm(state, *in.session, *in.config));
    return state.spawn_pick_refused == SpawnPickRefusal::k_none;
}

bool publishRespawn(FunnelState& state, ScreenState& screen, FrameInputs const& in,
                    FunnelContext const& context, bool had_real_spawn, Vec3d const& point,
                    Vec3d const& direction, RequestState& ids, ShellRequests& requests,
                    AfterPick after) {
    if (!ui::canRequestSpawn(state.join_funnel)) return false;
    if (!acceptSpawnPick(state, in, context, point)) return false;
    state.remembered_spawn = Slice{point, direction};

    RespawnRequest respawn;
    respawn.direction = direction;
    respawn.initial_state =
        makeSpawnState(context.map, point.x, point.y, state.pending_loadout, context.respawn_hold);
    respawn.loadout = state.pending_loadout;

    if (state.map_edit_mode || in.session->tutorial_active) {
        respawn.reserve_only = true;
        issue(ids, requests, std::move(respawn));
        if (after == AfterPick::k_close) {
            state.map_edit_mode = false;
            screen.app_mode = AppMode::k_playing;
        }
        return false;
    }
    respawn.hold_until_release = had_real_spawn && !in.session->tutorial_active &&
                                 respawn.initial_state.live.vitals.spawn_hold_remaining_ns > 0 * ns;
    respawn.slice = in.session->net_mode == ShellNetMode::k_local ? Slice{point, direction}
                                                                  : context.active_slice;
    issue(ids, requests, std::move(respawn));
    state.published_spawn = Slice{point, direction};
    return true;
}

bool publishLoadoutReservation(FunnelState const& state, FrameInputs const& /*in*/,
                               FunnelContext const& context, RequestState& ids,
                               ShellRequests& requests) {
    if (!ui::canRequestSpawn(state.join_funnel)) return false;
    if (!state.remembered_spawn) return false;
    Slice const& spot = *state.remembered_spawn;
    RespawnRequest respawn;
    respawn.direction = spot.direction;
    respawn.initial_state = makeSpawnState(context.map, spot.origin.x, spot.origin.y,
                                           state.pending_loadout, context.respawn_hold);
    respawn.loadout = state.pending_loadout;
    respawn.reserve_only = true;
    respawn.hold_until_release = false;
    issue(ids, requests, std::move(respawn));
    return true;
}

void leaveSpawnPicks(FunnelState& state) {
    state.have_live_pick = false;
    state.map_pan_active = false;
    state.map_edit_mode = false;
    state.spawn_veil_at_ns.reset();
    state.team_panel_open = false;
    state.reopen_with_spot = false;
}

void noteSpawnScreenOpened(FunnelState& state) {
    leaveSpawnPicks(state);
    state.spawn_exit_refused_at_ns.reset();
    state.map_view_reset_pending = true;
}

FunnelAppEffects takeFunnelAppEffects(FunnelState& state) {
    FunnelAppEffects effects;
    effects.published_spawn = std::exchange(state.published_spawn, std::nullopt);
    effects.reset_map_view = std::exchange(state.map_view_reset_pending, false);
    return effects;
}

}  // namespace unbound::shell
