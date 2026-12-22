/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>

#include "unbound/common/units.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/world.hpp"

// The update of what a side knows of enemy rounds, deployables and explosions: through their
// owner's knowledge or the side's detection spheres. Pure; stepped once per world handed to it.
namespace unbound::visibility {

/// \brief How long an entry outlives its object's absence from the world (and an explosion entry
///   its event tick): the longest an ended round is drawn, `k_trail_history_retention_ns`.
inline constexpr NanosecondI64 k_round_knowledge_retention =
    std::int64_t{k_trail_history_retention_ns} * ns;

/// \brief One update of what `agents.side` knows of enemy rounds, deployables and explosions in
///   `world`.
/// \pre `agents` is the side's agent knowledge for `world` (its `side` is the side stepped);
///   every agent's `spawn.suit_type` valid; `explosions` are the explosion events of the ticks
///   since the previous call, in event order (an event already passed is judged again and
///   replaces its entry); `world.projectiles` and `world.deployables` each hold one element per id.
/// \detail Start over (`prev` read as empty) when `prev.side != agents.side` or `world.tick <
///   prev.updated_at`. Result: `side = agents.side`, `updated_at = world.tick`. Spheres:
///   `detectionSpheres(world, side)`. Owner known: an agent of `world.agents` with that
///   `agent_id` and `armor > 0` that is not a subject (`isKnowledgeSubject`) or has
///   `infoFor(agents, agent)->quarters >= 1`; absent or dead is not known.
///   1. Deployables: one entry per `world.deployables` element: `id = spawn.id`, `owner`,
///      `team_id = spawn.team_id`, `subject = isObjectSubject(side, owner, team_id)`, `known =
///      !subject || prev entry known (one with the same id, owner and team_id; an id may be given
///      out again) || owner known || segmentMeetsDetection(spheres, live.center, live.center)`,
///      `last_position = live.center`, `last_seen = world.tick`.
///   2. Rounds: one entry per `world.projectiles` element: `id = spawn.id`, `owner`, `team_id =
///      spawn.owner_team`, `subject` likewise, `known = !subject || prev entry known || owner
///      known || (id & k_deployable_projectile_id_flag and the step-1 deployable entry with id
///      `(id & ~k_deployable_projectile_id_flag) >> 32` is known) ||
///      segmentMeetsDetection(spheres, from, live.position)` with `from` the prev entry's
///      `last_position`, else `spawn.origin`; `last_position = live.position`, `last_seen =
///      world.tick`.
///   3. Kept: every prev round or deployable entry whose id is not in the world and with
///      `world.tick - last_seen < k_round_knowledge_retention`, unchanged; others are dropped.
///   4. Explosions: one entry per event, `id = projectile_id`, `owner`, `last_position =
///      position`, `last_seen = tick`. Linked object: the round entry (after 2 and 3) with that
///      id, else the deployable entry (after 1 and 3) with `deployableProjectileId(entry.id, 0) ==
///      projectile_id`. `team_id` = the linked entry's, else the owner agent's `spawn.team_id`
///      when `owner` is in `world.agents`, else 0. `subject` = the linked entry's `subject`, else
///      `isObjectSubject(side, owner, team_id)` with an owner in `world.agents`, else true.
///      `known = !subject || linked entry known || owner known ||
///      segmentMeetsDetection(spheres, position, position)`. Several events with one id: the
///      last in `explosions` order gives the entry. Prev explosion entries whose id no event
///      names are kept, unchanged, while `world.tick - last_seen < k_round_knowledge_retention`.
///   Each vector is sorted by id. Pure; deterministic for equal inputs.
[[nodiscard]] RoundKnowledge stepRoundKnowledge(RoundKnowledge const& prev, WorldState const& world,
                                                TeamKnowledge const& agents,
                                                std::span<ExplosionEvent const> explosions);

}  // namespace unbound::visibility
