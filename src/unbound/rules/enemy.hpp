/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/state/match.hpp"

namespace unbound {

/// \brief Whether `b` is an enemy of `a` on `match`: not the same id, and teamOf(match, a) !=
///   teamOf(match, b) or both are team 0. Pure.
/// \detail Team 0 is the teamless bucket (FFA), so two distinct team-0 agents are enemies of each
///   other. Any other team id, k_spectator_team included, is compared by equality only: two
///   agents on the same non-zero id (two spectators too) are not enemies, two agents on
///   different ids (a spectator and a team-1 agent, a team-0 and a team-1 agent) are.
[[nodiscard]] bool isEnemy(MatchState const& match, std::uint64_t a, std::uint64_t b);

}  // namespace unbound
