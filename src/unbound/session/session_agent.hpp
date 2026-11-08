#pragma once

#include <cstdint>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/ui/duel_spawn.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// What every session thread main reads about its local agent: whether it has a body, the spawn
// decision a duel promotion leaves to it, and its identity as an AgentIdentity. Pure, SDL-free.
namespace unbound {

/// \brief Whether some agent of `world` has `agent_id` (a body is present).
[[nodiscard]] bool worldHasAgent(WorldState const& world, std::uint64_t agent_id);

/// \brief The spawn decision the ladder's promotion leaves to the client (ui/duel_spawn.hpp),
///   from the state each session thread holds: `{round-based life of state.mode, local_team,
///   has_body, state.phase, state.round_index, has_confirmed_spawn,
///   shootoutRoundRunning(state.mode, state.phase)}`.
/// \detail `has_confirmed_spawn` is whether the join funnel has ever produced a real spawn this
///   session (see DuelSpawnState): whether the caller holds a funnel-confirmed spawn to replay,
///   not just any default. "Round-based" is `rulesFor(state.mode).life == LifeKind::k_round_based`.
[[nodiscard]] ui::DuelSpawnState duelSpawnState(MatchStateData const& state,
                                                std::uint8_t local_team, bool has_body,
                                                bool has_confirmed_spawn);

/// \brief `identity` (int 0-255 channels) as the `AgentIdentity` of `agent_id`: name, both
///   colours (each channel cast to a byte, alpha 255) and uid. Shared by every site that hands an
///   identity to GameHost::setLocalIdentity, encodePlayerInfo or the roster.
[[nodiscard]] AgentIdentity toAgentIdentity(PlayerIdentity const& identity, std::uint64_t agent_id);

}  // namespace unbound
