/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/visibility/round_knowledge.hpp"

#include <algorithm>
#include <optional>
#include <vector>

#include "src/unbound/visibility/knowledge.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/round_knowledge.hpp"

namespace unbound::visibility {
namespace {

/// \brief `p` in raw mm.
Vec3<double> toMm(Vec3Point<ExactLength> const& p) {
    return {static_cast<double>(toMillimeters(p.x)), static_cast<double>(toMillimeters(p.y)),
            static_cast<double>(toMillimeters(p.z))};
}

/// \brief The entry with `id` in `entries` (sorted by id), or nullptr.
ObjectKnowledge const* findEntry(std::vector<ObjectKnowledge> const& entries, std::uint64_t id) {
    auto const entry = std::ranges::lower_bound(entries, id, {}, &ObjectKnowledge::id);
    if (entry == entries.end() || entry->id != id) return nullptr;
    return &*entry;
}

/// \brief The agent of `world` with `agent_id`, or nullptr.
PlayerState const* findAgent(WorldState const& world, std::uint64_t agent_id) {
    auto const agent = std::ranges::find(world.agents, agent_id,
                                         [](PlayerState const& a) { return a.spawn.agent_id; });
    return agent == world.agents.end() ? nullptr : &*agent;
}

/// \brief Whether `owner` is known to `agents.side`: an alive agent of `world` that is not a
///   subject or has at least one information quarter.
bool ownerKnown(WorldState const& world, TeamKnowledge const& agents, std::uint64_t owner) {
    PlayerState const* const agent = findAgent(world, owner);
    if (agent == nullptr || agent->live.vitals.armor <= 0) return false;
    std::optional<AgentInfo> const info = infoFor(agents, *agent);
    return !info.has_value() || info->quarters >= 1;
}

/// \brief Sorts `entries` by id ascending.
void sortById(std::vector<ObjectKnowledge>& entries) {
    std::ranges::sort(entries, {}, &ObjectKnowledge::id);
}

/// \brief Appends to `out` every entry of `prev` whose id is not in `present` (sorted) and
///   whose `last_seen` is within `k_round_knowledge_retention` of `tick`.
void keepRetained(std::vector<ObjectKnowledge>& out, std::vector<ObjectKnowledge> const& prev,
                  std::vector<ObjectKnowledge> const& present, TickPoint tick) {
    for (ObjectKnowledge const& entry : prev) {
        if (findEntry(present, entry.id) != nullptr) continue;
        if (tick - entry.last_seen < k_round_knowledge_retention) out.push_back(entry);
    }
}

}  // namespace

RoundKnowledge stepRoundKnowledge(RoundKnowledge const& prev, WorldState const& world,
                                  TeamKnowledge const& agents,
                                  std::span<ExplosionEvent const> explosions) {
    KnowledgeSide const side = agents.side;
    bool const start_over = prev.side != side || world.tick < prev.updated_at;
    RoundKnowledge const empty{};
    RoundKnowledge const& before = start_over ? empty : prev;
    std::vector<PlacedSphere> const spheres = detectionSpheres(world, side);

    RoundKnowledge result{side, world.tick, {}, {}, {}};

    for (DeployableState const& deployable : world.deployables) {
        ObjectKnowledge entry{deployable.spawn.id,
                              deployable.spawn.owner,
                              deployable.spawn.team_id,
                              false,
                              false,
                              deployable.live.center,
                              world.tick};
        entry.subject = isObjectSubject(side, entry.owner, entry.team_id);
        ObjectKnowledge const* const old = findEntry(before.deployables, entry.id);
        bool const was_known = old != nullptr && old->known && old->owner == entry.owner &&
                               old->team_id == entry.team_id;
        Vec3<double> const centre = toMm(deployable.live.center);
        entry.known = !entry.subject || was_known || ownerKnown(world, agents, entry.owner) ||
                      segmentMeetsDetection(spheres, centre, centre);
        result.deployables.push_back(entry);
    }
    sortById(result.deployables);

    for (ProjectileState const& round : world.projectiles) {
        ObjectKnowledge entry{
            round.spawn.id,      round.spawn.owner, round.spawn.owner_team, false, false,
            round.live.position, world.tick};
        entry.subject = isObjectSubject(side, entry.owner, entry.team_id);
        ObjectKnowledge const* const old = findEntry(before.rounds, entry.id);
        bool turret_known = false;
        if ((entry.id & k_deployable_projectile_id_flag) != 0) {
            ObjectKnowledge const* const turret =
                findEntry(result.deployables, (entry.id & ~k_deployable_projectile_id_flag) >> 32);
            turret_known = turret != nullptr && turret->known;
        }
        Vec3<double> const from = toMm(old != nullptr ? old->last_position : round.spawn.origin);
        entry.known = !entry.subject || (old != nullptr && old->known) ||
                      ownerKnown(world, agents, entry.owner) || turret_known ||
                      segmentMeetsDetection(spheres, from, toMm(round.live.position));
        result.rounds.push_back(entry);
    }
    sortById(result.rounds);

    std::vector<ObjectKnowledge> const present_rounds = result.rounds;
    std::vector<ObjectKnowledge> const present_deployables = result.deployables;
    keepRetained(result.rounds, before.rounds, present_rounds, world.tick);
    keepRetained(result.deployables, before.deployables, present_deployables, world.tick);
    sortById(result.rounds);
    sortById(result.deployables);

    for (ExplosionEvent const& event : explosions) {
        ObjectKnowledge entry{event.projectile_id, event.owner, 0, false, false,
                              event.position,      event.tick};
        ObjectKnowledge const* linked = findEntry(result.rounds, event.projectile_id);
        if (linked == nullptr) {
            auto const mine =
                std::ranges::find_if(result.deployables, [&](ObjectKnowledge const& d) {
                    return deployableProjectileId(d.id, 0) == event.projectile_id;
                });
            if (mine != result.deployables.end()) linked = &*mine;
        }
        PlayerState const* const owner = findAgent(world, event.owner);
        if (linked != nullptr) {
            entry.team_id = linked->team_id;
            entry.subject = linked->subject;
        } else if (owner != nullptr) {
            entry.team_id = owner->spawn.team_id;
            entry.subject = isObjectSubject(side, entry.owner, entry.team_id);
        } else {
            entry.subject = true;
        }
        Vec3<double> const position = toMm(event.position);
        entry.known = !entry.subject || (linked != nullptr && linked->known) ||
                      ownerKnown(world, agents, entry.owner) ||
                      segmentMeetsDetection(spheres, position, position);
        std::erase_if(result.explosions,
                      [&](ObjectKnowledge const& e) { return e.id == entry.id; });
        result.explosions.push_back(entry);
    }
    sortById(result.explosions);
    std::vector<ObjectKnowledge> const fresh_explosions = result.explosions;
    keepRetained(result.explosions, before.explosions, fresh_explosions, world.tick);
    sortById(result.explosions);
    return result;
}

}  // namespace unbound::visibility
