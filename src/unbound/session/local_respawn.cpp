/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_respawn.hpp"

#include <algorithm>
#include <cstdint>
#include <span>
#include <utility>

#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {

std::optional<SpawnRefusal> respawnLocalEgo(GameServer& server, RespawnRequest const& respawn,
                                            MovementConstraint const& constraint,
                                            NanosecondI64 spawn_hold) {
    std::uint8_t const team = server.teamOf(k_ego_agent_id);
    if (std::optional<SpawnRefusal> const refusal =
            server.spawnRefusalFor(k_ego_agent_id, team, respawn.initial_state.spawn.suit_type)) {
        return refusal;
    }
    server.setConstraint(constraint);
    double const x_mm =
        static_cast<double>(toMillimeters(respawn.initial_state.live.body.position.x));
    double const y_mm =
        static_cast<double>(toMillimeters(respawn.initial_state.live.body.position.y));
    SpawnPoint const point = selectSpawn(server.map(), team, server.zoneOwners(), x_mm, y_mm,
                                         std::span<SpawnPoint const>{}, 0.0, constraint.plane);
    PlayerState spawn =
        point.x_mm == x_mm && point.y_mm == y_mm
            ? respawn.initial_state
            : makeSpawnState(server.map(), point.x_mm, point.y_mm, respawn.loadout, spawn_hold);
    spawn.spawn.hold_until_release = respawn.hold_until_release;
    server.resetAgent(k_ego_agent_id, std::move(spawn));
    return std::nullopt;
}

LocalSpawnLoss localSpawnLoss(GameServer const& server,
                              std::optional<RespawnRequest> const& last_respawn) {
    auto const lost = [&](PlayerState const& state) {
        return spawnSpotLost(server.map(), server.teamOf(k_ego_agent_id), server.zoneOwners(),
                             static_cast<double>(toMillimeters(state.live.body.position.x)),
                             static_cast<double>(toMillimeters(state.live.body.position.y)));
    };
    bool const held_body_lost =
        std::ranges::any_of(server.state().agents, [&](PlayerState const& agent) {
            return agent.spawn.agent_id == k_ego_agent_id &&
                   agent.live.vitals.spawn_hold_remaining_ns > 0 * ns && lost(agent);
        });
    if (held_body_lost) return LocalSpawnLoss::k_held_body;
    if (last_respawn && lost(last_respawn->initial_state)) return LocalSpawnLoss::k_request;
    return LocalSpawnLoss::k_none;
}

}  // namespace unbound::app
