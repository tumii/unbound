#pragma once

#include <cstdint>

#include "unbound/state/match.hpp"

namespace unbound {

/// \brief Whether `b` is an enemy of `a` on `match`: not the same id, and teamOf(match, a) !=
///   teamOf(match, b) or both are team 0. Pure.
/// \detail Team 0 is "no team" (FFA and spectators), so two team-0 agents are enemies of each
///   other and a team-0 agent is an enemy of every numbered team's agent.
[[nodiscard]] bool isEnemy(MatchState const& match, std::uint64_t a, std::uint64_t b);

}  // namespace unbound
