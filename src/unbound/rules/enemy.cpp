/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/enemy.hpp"

#include <cstdint>

#include "src/unbound/rules/match.hpp"

namespace unbound {

bool isEnemy(MatchState const& match, std::uint64_t a, std::uint64_t b) {
    if (a == b) return false;
    std::uint8_t const team_a = teamOf(match, a);
    std::uint8_t const team_b = teamOf(match, b);
    return team_a != team_b || team_a == 0;
}

}  // namespace unbound
