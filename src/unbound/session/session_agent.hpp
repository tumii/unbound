/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/duel_spawn.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// What every session thread main reads about its local agent: whether it has a body, whether its
// remembered spawn pick is still usable, the spawn decision a duel promotion leaves to it, and its
// identity as an AgentIdentity. Pure, SDL-free.
namespace unbound {

/// \brief Whether some agent of `world` has `agent_id` (a body is present).
[[nodiscard]] bool worldHasAgent(WorldState const& world, std::uint64_t agent_id);

/// \brief Whether a pick at world point (x, y) can still be replayed for `local_team`:
///   !spawnSpotLost(map, local_team, owners, x, y), with `owners` = `state.zone_owners` when it has
///   one entry per map zone, else empty (the authored owners).
/// \detail What a session thread passes on as `has_confirmed_spawn` of a pick it holds. Pure.
[[nodiscard]] bool pickStillUsable(GameMap const& map, MatchStateData const& state,
                                   std::uint8_t local_team, double x_mm, double y_mm);

/// \brief The spawn decision the ladder's promotion leaves to the client (ui/duel_spawn.hpp),
///   from the state each session thread holds: `{round-based life of state.mode, local_team,
///   has_body, state.phase, state.round_index, has_confirmed_spawn,
///   shootoutRoundRunning(state.mode, state.phase)}`.
/// \detail `has_confirmed_spawn` is whether the caller holds a funnel-confirmed spawn that is still
///   usable (pickStillUsable), not just any default (see DuelSpawnState). "Round-based" is
///   `rulesFor(state.mode).life == LifeKind::k_round_based`.
[[nodiscard]] ui::DuelSpawnState duelSpawnState(MatchStateData const& state,
                                                std::uint8_t local_team, bool has_body,
                                                bool has_confirmed_spawn);

/// \brief The bodiless kind a session thread publishes for its local player.
/// \detail In order:
///   - k_watching when local_team == k_spectator_team and watching_by_choice;
///   - k_waiting_turn when has_id, !has_body, local_team is 1 or 2 and
///     shootoutRoundRunning(state.mode, state.phase);
///   - otherwise k_owed (also whenever has_body, where no consumer reads it).
///   `has_id` is whether the server has minted the local player an agent id: a joiner before its
///   first Welcome with an id has none and walks the join funnel (k_owed). Pure.
[[nodiscard]] ui::BodilessKind sessionBodilessKind(MatchStateData const& state,
                                                   std::uint8_t local_team, bool has_id,
                                                   bool has_body, bool watching_by_choice);

/// \brief `identity` (int 0-255 channels) as the `AgentIdentity` of `agent_id`: name, both
///   colours (each channel cast to a byte, alpha 255), uid and gender. Shared by every site that
///   hands an identity to GameHost::setLocalIdentity, encodePlayerInfo or the roster.
[[nodiscard]] AgentIdentity toAgentIdentity(PlayerIdentity const& identity, std::uint64_t agent_id);

}  // namespace unbound
