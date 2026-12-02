/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/overtime.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>

namespace unbound {

bool scoresTied(std::span<std::int64_t const> team_scores, std::uint8_t team_count) {
    if (team_count < 2) return false;
    std::int64_t best = std::numeric_limits<std::int64_t>::min();
    int holders = 0;
    for (std::size_t team = 1; team <= team_count; ++team) {
        std::int64_t const score = team_scores[team];
        if (score > best) {
            best = score;
            holders = 1;
        } else if (score == best) {
            ++holders;
        }
    }
    return holders >= 2;
}

bool decidingFlagHeld(std::span<std::int64_t const> team_scores, std::uint8_t team_count,
                      std::span<CarriedFlag const> carried) {
    if (team_count < 2) return false;
    return std::ranges::any_of(carried, [&](CarriedFlag const& flag) {
        if (flag.carrier_team < 1 || flag.carrier_team > team_count) return false;
        if (flag.flag_team == flag.carrier_team) return false;
        std::int64_t best_other = std::numeric_limits<std::int64_t>::min();
        for (std::size_t team = 1; team <= team_count; ++team) {
            if (team == flag.carrier_team) continue;
            best_other = std::max(best_other, team_scores[team]);
        }
        std::int64_t const own = team_scores[flag.carrier_team];
        return best_other - 1 <= own && own <= best_other;
    });
}

OvertimeKind overtimeVerdict(OvertimeInputs const& inputs) {
    if (inputs.overtime_min == 0) return OvertimeKind::k_none;
    if (scoresTied(inputs.team_scores, inputs.team_count) && !inputs.sudden_death_spent) {
        return OvertimeKind::k_sudden_death;
    }
    if (decidingFlagHeld(inputs.team_scores, inputs.team_count, inputs.carried)) {
        return OvertimeKind::k_flag_held;
    }
    return OvertimeKind::k_none;
}

}  // namespace unbound
