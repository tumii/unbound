/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/rules.hpp"

namespace unbound::app {

/// \brief Local play's ego (re)spawn in place: the match, the clock, every other agent and the
///   rest of the world go on unchanged; only the ego's body and the session constraint change.
/// \pre Between ticks. `respawn.reserve_only` is false and server.teamOf(k_ego_agent_id) is not
///   k_spectator_team (the session swallows both requests before calling).
/// \detail In order:
///   1. refusal = server.spawnRefusalFor(k_ego_agent_id, server.teamOf(k_ego_agent_id),
///      respawn.initial_state.spawn.suit_type). With a value it is returned and nothing changes
///      (no body, constraint untouched).
///   2. server.setConstraint(constraint).
///   3. (x, y) = respawn.initial_state.live.body.position in mm; point = selectSpawn(server.map(),
///      server.teamOf(k_ego_agent_id), server.zoneOwners(), x, y, {} (no reservations), 0.0,
///      constraint.plane).
///   4. spawn = respawn.initial_state when point equals (x, y), else makeSpawnState(server.map(),
///      point.x_mm, point.y_mm, respawn.loadout, spawn_hold); either way
///      spawn.spawn.hold_until_release = respawn.hold_until_release.
///   5. server.resetAgent(k_ego_agent_id, spawn), with all of resetAgent's rules: the pouch
///      record carried, the team applied, an eliminated ego (round-based) left without a body.
///   Returns nullopt from step 2 on. Never touches another agent, the match state, flags or
///   deployables (resetAgent's own mine rule aside), and never builds a new GameServer.
[[nodiscard]] std::optional<SpawnRefusal> respawnLocalEgo(GameServer& server,
                                                          RespawnRequest const& respawn,
                                                          MovementConstraint const& constraint,
                                                          NanosecondI64 spawn_hold);

/// \brief What the current zone owners took from local play's ego.
enum class LocalSpawnLoss : std::uint8_t {
    k_none,       ///< nothing
    k_request,    ///< only the remembered request's spot
    k_held_body,  ///< the body in its spawn hold (whether or not the request's spot is lost too)
};

/// \brief Judges the ego's body and `last_respawn` with spawnSpotLost under server.map(),
///   server.teamOf(k_ego_agent_id) and server.zoneOwners().
/// \detail k_held_body when the ego has a body with `vitals.spawn_hold_remaining_ns > 0` whose
///   position is lost; else k_request when `last_respawn` is set and the position of its
///   initial_state is lost; else k_none. Positions are judged in whole mm. Changes nothing.
/// \pre Between ticks.
[[nodiscard]] LocalSpawnLoss localSpawnLoss(GameServer const& server,
                                            std::optional<RespawnRequest> const& last_respawn);

}  // namespace unbound::app
