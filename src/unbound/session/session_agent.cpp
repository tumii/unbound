/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_agent.hpp"

#include <algorithm>
#include <span>

#include "src/unbound/rules/spawn_select.hpp"
#include "unbound/common/color.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/round_roster.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

namespace {

/// \brief An opaque identity colour from 0-255 int channels (each cast to a byte).
Color identityColor(int red, int green, int blue) {
    return Color{static_cast<std::uint8_t>(red), static_cast<std::uint8_t>(green),
                 static_cast<std::uint8_t>(blue), 255};
}

}  // namespace

bool worldHasAgent(WorldState const& world, std::uint64_t agent_id) {
    return std::any_of(world.agents.begin(), world.agents.end(),
                       [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
}

bool pickStillUsable(GameMap const& map, MatchStateData const& state, std::uint8_t local_team,
                     double x_mm, double y_mm) {
    std::span<std::uint8_t const> const owners = state.zone_owners.size() == map.zones.size()
                                                     ? std::span(state.zone_owners)
                                                     : std::span<std::uint8_t const>{};
    return !spawnSpotLost(map, local_team, owners, x_mm, y_mm);
}

ui::DuelSpawnState duelSpawnState(MatchStateData const& state, std::uint8_t local_team,
                                  bool has_body, bool has_confirmed_spawn) {
    return ui::DuelSpawnState{rulesFor(state.mode).life == LifeKind::k_round_based,
                              local_team,
                              has_body,
                              state.phase,
                              state.round_index,
                              has_confirmed_spawn,
                              shootoutRoundRunning(state.mode, state.phase)};
}

ui::BodilessKind sessionBodilessKind(MatchStateData const& state, std::uint8_t local_team,
                                     bool has_id, bool has_body, bool watching_by_choice) {
    if (local_team == k_spectator_team && watching_by_choice) {
        return ui::BodilessKind::k_watching;
    }
    if (has_id && !has_body && (local_team == 1 || local_team == 2) &&
        shootoutRoundRunning(state.mode, state.phase)) {
        return ui::BodilessKind::k_waiting_turn;
    }
    return ui::BodilessKind::k_owed;
}

AgentIdentity toAgentIdentity(PlayerIdentity const& identity, std::uint64_t agent_id) {
    return AgentIdentity{
        .agent_id = agent_id,
        .name = identity.name,
        .body_color = identityColor(identity.color_r, identity.color_g, identity.color_b),
        .effect_color = identityColor(identity.effect_r, identity.effect_g, identity.effect_b),
        .uid = identity.uid,
        .gender = identity.gender};
}

}  // namespace unbound
