/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/units.hpp"

// What a side knows of its enemies, as pure data. The rules are in unbound/game/knowledge.hpp,
// the lookups in unbound/kinematics/knowledge.hpp and the update in
// src/unbound/visibility/knowledge.hpp.
namespace unbound {

/// \brief Whose knowledge: a numbered team (`team_id` in 1..k_max_teams, `agent_id` the local
///   player, unused by the rules), or a teamless player (`team_id == 0`, `agent_id` is the side).
struct KnowledgeSide {
    std::uint8_t team_id = 0;
    std::uint64_t agent_id = 0;
    friend bool operator==(KnowledgeSide const&, KnowledgeSide const&) = default;
};

/// \brief What a side knows of one enemy.
/// \detail `gathered` in `[0, k_info_gathered_max]`. `tracked_until`: the enemy reads as tracked
///   while it is later than the knowledge's `updated_at`. `seen`: the last vision verdict, kept
///   when the ray budget skipped this enemy.
struct AgentKnowledge {
    std::uint64_t agent_id = 0;
    NanosecondI64 gathered = 0 * ns;
    std::optional<TickPoint> tracked_until;
    bool seen = false;
    friend bool operator==(AgentKnowledge const&, AgentKnowledge const&) = default;
};

/// \brief A side's knowledge of every enemy, as of `updated_at`.
/// \detail `agents` is sorted by `agent_id`, one entry per enemy present at the last update.
///   `vision_cursor`: the agent id after which the next update's vision round-robin starts (0 =
///   from the lowest id).
struct TeamKnowledge {
    KnowledgeSide side;
    TickPoint updated_at = tickFromNanos(0);
    std::vector<AgentKnowledge> agents;
    std::uint64_t vision_cursor = 0;
    friend bool operator==(TeamKnowledge const&, TeamKnowledge const&) = default;
};

/// \brief What the HUD shows of one enemy: `quarters` in `[0, k_info_quarters]`; `tracked`
///   implies `quarters == k_info_quarters`.
struct AgentInfo {
    std::uint8_t quarters = 0;
    bool tracked = false;
    friend bool operator==(AgentInfo const&, AgentInfo const&) = default;
};

}  // namespace unbound
