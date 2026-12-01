/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_respawn.hpp"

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

}  // namespace unbound::app
