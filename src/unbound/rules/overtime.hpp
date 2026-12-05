/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>

#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief One carried flag, reduced to what the overtime rules read.
struct CarriedFlag {
    std::uint8_t flag_team = 0;     ///< FlagSpawn::team_id
    std::uint8_t carrier_team = 0;  ///< the holder's team id
};

/// \brief What a match does when a clock has run out (the regular live clock, or a timed sudden
///   death) or a deciding-flag extension ended.
struct OvertimeInputs {
    std::span<std::int64_t const> team_scores;
    std::uint8_t team_count = 0;
    std::span<CarriedFlag const> carried;
    std::int32_t overtime_min = 0;    ///< ModeRules::overtime_min
    bool sudden_death_spent = false;  ///< a sudden death already ran in this live phase
};

/// \brief Whether the highest score among teams 1..team_count is held by two or more teams.
/// \pre team_scores.size() > team_count (index = team id, index 0 is the FFA bucket and ignored).
/// \detail team_count < 2 -> false. Pure.
[[nodiscard]] bool scoresTied(std::span<std::int64_t const> team_scores, std::uint8_t team_count);

/// \brief Whether some carried flag is deciding: its capture would tie the carrier's team with, or
///   put it ahead of, every other team.
/// \pre team_scores.size() > team_count.
/// \detail A flag is deciding iff carrier_team is in [1, team_count], flag_team != carrier_team,
///   and, with `best_other` the highest score among the teams in [1, team_count] other than
///   carrier_team: best_other - 1 <= score(carrier_team) <= best_other. So in a 2-team match, the
///   trailing team one behind carrying, or either team carrying on a tie, decides. The leading
///   team carrying, or a team two or more behind carrying, does not. An empty `carried` -> false;
///   team_count < 2 -> false. Several carried flags -> true iff any one of them is deciding. Pure.
[[nodiscard]] bool decidingFlagHeld(std::span<std::int64_t const> team_scores,
                                    std::uint8_t team_count, std::span<CarriedFlag const> carried);

/// \brief k_none (the match ends now), k_sudden_death or k_flag_held.
/// \pre inputs.team_scores.size() > inputs.team_count.
/// \detail In this order: overtime_min == 0 -> k_none; scoresTied && !sudden_death_spent ->
///   k_sudden_death; decidingFlagHeld -> k_flag_held; else k_none. So a spent sudden death never
///   restarts, and the tie check wins over a held flag (a capture during sudden death decides
///   anyway). Any non-zero overtime_min (-1 or N > 0) gives the same verdict; the clock
///   difference lives in the server. Pure.
[[nodiscard]] OvertimeKind overtimeVerdict(OvertimeInputs const& inputs);

}  // namespace unbound
