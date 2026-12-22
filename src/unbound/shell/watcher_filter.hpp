/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"

// What a team watcher (a player whose side plays on while it watches: under the death cam, waiting
// for its shootout turn or on the spawn map without a live body) sees of the world: only what its
// side knows of.
namespace unbound::shell {

/// \brief Whether a team watcher whose agent knowledge is `agents` sees `agent`'s body.
/// \detail True when `!isKnowledgeSubject(agents.side, agent)` (team-mate, self) or
///   `infoFor(agents, agent)->quarters >= 1` (at least one information bar; a tracked agent has
///   all of them); false for a subject with no entry or zero quarters. Pure.
[[nodiscard]] bool agentShownToWatcher(TeamKnowledge const& agents, PlayerState const& agent);

/// \brief What a team watcher's filter takes out of the drawn world although it exists.
struct WatcherWithheld {
    std::vector<PlayerState> agents;
    std::vector<std::uint64_t> deployables;  ///< DeployableSpawn::id
};

/// \brief The agents and deployables that `filterSceneForWatcher` with the same knowledge erases.
/// \pre `rounds.side == agents.side`.
/// \detail `agents`: every entry of `bots` without agentShownToWatcher, in order.
///   `deployables`: the `spawn.id` of every entry of `deployables` without
///   `deployableShown(rounds, d)`, in order. Pure.
[[nodiscard]] WatcherWithheld withheldFromWatcher(TeamKnowledge const& agents,
                                                  RoundKnowledge const& rounds,
                                                  std::span<PlayerState const> bots,
                                                  std::span<DeployableState const> deployables);

/// \brief Erases from each list what a team watcher of `agents.side` does not know of.
/// \pre `rounds.side == agents.side`; every pointer is non-null.
/// \detail Keeps, in order: `bots` with agentShownToWatcher; `projectiles` with
///   `roundShown(rounds, p)`; `ended_rounds` with `endedRoundShown(rounds, r)`; `deployables` with
///   `deployableShown(rounds, d)`; `explosions` with `explosionShown(rounds, e.projectile_id)` (an
///   explosion the round knowledge never saw is erased, an own one included; explosions with one
///   `projectile_id`, 0 included, share its verdict). Erases nothing else and reorders nothing;
///   reads nothing but its arguments.
void filterSceneForWatcher(TeamKnowledge const& agents, RoundKnowledge const& rounds,
                           std::vector<PlayerState>* bots,
                           std::vector<ProjectileState>* projectiles,
                           std::vector<EndedRound>* ended_rounds,
                           std::vector<DeployableState>* deployables,
                           std::vector<Explosion>* explosions);

}  // namespace unbound::shell
