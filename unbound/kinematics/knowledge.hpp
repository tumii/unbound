/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/knowledge.hpp"

// The read-only lookups over a side's knowledge that the HUD, the overview and the previews share.
namespace unbound {

/// \brief The side a local viewer gathers for.
/// \detail `server_team` in 1..k_max_teams -> `{server_team, agent_id}` whatever `has_body`.
///   `server_team == 0` with `has_body` -> `{0, agent_id}`. Any other case (team 0 without a
///   body, `k_spectator_team`, any other value) -> nullopt. Pure.
[[nodiscard]] inline std::optional<KnowledgeSide> knowledgeSideFor(bool has_body,
                                                                   std::uint64_t agent_id,
                                                                   std::uint8_t server_team) {
    if (server_team >= 1 && server_team <= k_max_teams) {
        return KnowledgeSide{server_team, agent_id};
    }
    if (server_team == 0 && has_body) return KnowledgeSide{0, agent_id};
    return std::nullopt;
}

/// \brief Whether `agent` is an enemy whose HUD information `side` must gather.
/// \detail Numbered side: `agent.spawn.team_id != side.team_id`. Teamless side (`team_id == 0`):
///   `agent.spawn.agent_id != side.agent_id`. Pure.
[[nodiscard]] inline bool isKnowledgeSubject(KnowledgeSide side, PlayerState const& agent) {
    if (side.team_id == 0) return agent.spawn.agent_id != side.agent_id;
    return agent.spawn.team_id != side.team_id;
}

/// \brief What `knowledge` shows of `agent`.
/// \detail nullopt when `!isKnowledgeSubject(knowledge.side, agent)` (teammate or self: draw
///   unrestricted). Otherwise the entry with `agent.spawn.agent_id`: `tracked = tracked_until`
///   set and `> knowledge.updated_at`; `quarters = tracked ? k_info_quarters :
///   quartersOfGathered(gathered)`. A subject with no entry -> `{0, false}`. Pure.
[[nodiscard]] inline std::optional<AgentInfo> infoFor(TeamKnowledge const& knowledge,
                                                      PlayerState const& agent) {
    if (!isKnowledgeSubject(knowledge.side, agent)) return std::nullopt;
    auto const entry =
        std::ranges::find(knowledge.agents, agent.spawn.agent_id, &AgentKnowledge::agent_id);
    if (entry == knowledge.agents.end()) return AgentInfo{};
    bool const tracked =
        entry->tracked_until.has_value() && *entry->tracked_until > knowledge.updated_at;
    int const quarters = tracked ? k_info_quarters : quartersOfGathered(entry->gathered);
    return AgentInfo{static_cast<std::uint8_t>(quarters), tracked};
}

}  // namespace unbound
