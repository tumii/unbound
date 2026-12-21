/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/knowledge.hpp"

// What a side knows of enemy rounds, deployables and explosions, as pure data. The update is in
// src/unbound/visibility/round_knowledge.hpp, the lookups in
// unbound/kinematics/round_knowledge.hpp.
namespace unbound {

/// \brief What a side knows of one round, deployable or explosion.
/// \detail `id`: the round's `spawn.id`, the deployable's `spawn.id`, or the explosion's
///   `projectile_id`. `team_id`: the object's team as the subject test reads it (0 when unknown
///   for an explosion). `subject`: an enemy's object. `known`: a subject the side knows of (always
///   true for a non-subject). `last_position`: the round's `live.position`, the deployable's
///   `live.center` or the explosion's `position` when last seen. `last_seen`: the world tick it was
///   last present, or the explosion's event tick.
struct ObjectKnowledge {
    std::uint64_t id = 0;
    std::uint64_t owner = 0;
    std::uint8_t team_id = 0;
    bool subject = false;
    bool known = false;
    Vec3Point<ExactLength> last_position;
    TickPoint last_seen = tickFromNanos(0);
    friend bool operator==(ObjectKnowledge const&, ObjectKnowledge const&) = default;
};

/// \brief A side's knowledge of rounds, deployables and explosions, as of `updated_at`.
/// \detail Each vector is sorted by `id` ascending, one entry per id.
struct RoundKnowledge {
    KnowledgeSide side;
    TickPoint updated_at = tickFromNanos(0);
    std::vector<ObjectKnowledge> rounds;
    std::vector<ObjectKnowledge> deployables;
    std::vector<ObjectKnowledge> explosions;
    friend bool operator==(RoundKnowledge const&, RoundKnowledge const&) = default;
};

}  // namespace unbound
