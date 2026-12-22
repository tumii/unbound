/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"

// The read-only lookups over a side's knowledge of enemy rounds, deployables and explosions that
// the presentation shares. The update is in src/unbound/visibility/round_knowledge.hpp.
namespace unbound {

/// \brief Whether an object of `owner` on `team_id` is an enemy's for `side`.
/// \detail Numbered side (`side.team_id != 0`): `team_id != side.team_id`. Teamless side:
///   `owner != side.agent_id`. Pure.
[[nodiscard]] inline bool isObjectSubject(KnowledgeSide side, std::uint64_t owner,
                                          std::uint8_t team_id) {
    if (side.team_id == 0) return owner != side.agent_id;
    return team_id != side.team_id;
}

/// \brief The `known` of the entry with `id` in `entries`, false without one. Pure.
/// \pre `entries` sorted by id.
[[nodiscard]] inline bool entryKnown(std::vector<ObjectKnowledge> const& entries,
                                     std::uint64_t id) {
    auto const entry = std::ranges::lower_bound(entries, id, {}, &ObjectKnowledge::id);
    return entry != entries.end() && entry->id == id && entry->known;
}

/// \brief Whether `knowledge` lets its side see `round`.
/// \detail true when `!isObjectSubject(knowledge.side, round.spawn.owner, round.spawn.owner_team)`;
///   otherwise the `known` of the `rounds` entry with `round.spawn.id`, false without one. Pure.
[[nodiscard]] inline bool roundShown(RoundKnowledge const& knowledge,
                                     ProjectileState const& round) {
    if (!isObjectSubject(knowledge.side, round.spawn.owner, round.spawn.owner_team)) return true;
    return entryKnown(knowledge.rounds, round.spawn.id);
}

/// \brief `roundShown`'s twin for an ended round (`id`, `owner`, `owner_team`): true for a
///   non-subject, else the `known` of the `rounds` entry with `id`, false without one. Pure.
[[nodiscard]] inline bool endedRoundShown(RoundKnowledge const& knowledge,
                                          EndedRound const& round) {
    if (!isObjectSubject(knowledge.side, round.owner, round.owner_team)) return true;
    return entryKnown(knowledge.rounds, round.id);
}

/// \brief Whether `knowledge` lets its side see `deployable`.
/// \detail true when `!isObjectSubject(knowledge.side, spawn.owner, spawn.team_id)`; otherwise
///   the `known` of the `deployables` entry with `spawn.id`, false without one. Pure.
[[nodiscard]] inline bool deployableShown(RoundKnowledge const& knowledge,
                                          DeployableState const& deployable) {
    if (!isObjectSubject(knowledge.side, deployable.spawn.owner, deployable.spawn.team_id)) {
        return true;
    }
    return entryKnown(knowledge.deployables, deployable.spawn.id);
}

/// \brief Whether `knowledge` lets its side see the explosion of `projectile_id`.
/// \detail The `known` of the `explosions` entry with that id (true for a non-subject entry);
///   false without an entry: an explosion the update never saw is not shown. Pure.
[[nodiscard]] inline bool explosionShown(RoundKnowledge const& knowledge,
                                         std::uint64_t projectile_id) {
    return entryKnown(knowledge.explosions, projectile_id);
}

}  // namespace unbound
