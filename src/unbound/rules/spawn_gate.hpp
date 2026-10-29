#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "unbound/state/match.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief Why the server refuses to give an agent a body now.
enum class SpawnRefusalKind : std::uint8_t { k_no_lives };

/// \brief One refusal: its kind and the team it was asked for.
struct SpawnRefusal {
    SpawnRefusalKind kind = SpawnRefusalKind::k_no_lives;
    std::uint8_t team_id = 0;
    [[nodiscard]] bool operator==(SpawnRefusal const&) const = default;
};

/// \brief Whether `agent_id`, recorded on `team_id`, may not get a body now.
/// \detail k_no_lives (team_id = `team_id`) when all hold: match.rules.scoring ==
///   ScoringKind::k_lives, match.phase == MatchPhase::k_live, team_id in [1,
///   match.rules.team_count], match.team_scores[team_id] == 0, and `agent_id` has no body in
///   `world` (a living agent's re-spawn in place is never refused). Otherwise nullopt. Pure.
[[nodiscard]] std::optional<SpawnRefusal> spawnRefusal(MatchState const& match,
                                                       WorldState const& world,
                                                       std::uint64_t agent_id,
                                                       std::uint8_t team_id);

/// \brief The private line for a refusal: k_no_lives -> "no lives left for <TEAM>" with <TEAM>
///   = k_team_names[team_id] (world/team_palette.hpp; teamDisplayName past k_max_teams). Pure.
[[nodiscard]] std::string spawnRefusalLine(SpawnRefusal const& refusal);

}  // namespace unbound
