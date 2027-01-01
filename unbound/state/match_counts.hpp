/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound {

/// \brief A player's counts that the match-end table shows beside kills, deaths, damage, captures,
///   returns and score.
/// \detail Each covers the time since the match last went live from warmup. midairs is
///   PlayerStats::midairs; the others are the MatchStatsRow fields of the same name, which count
///   in the live phase only and never in roam.
struct MatchCounts {
    std::int64_t midairs = 0;
    std::int64_t assists = 0;
    std::int64_t capture_assists = 0;
    std::int64_t grabs = 0;
    std::int64_t carrier_kills = 0;
    std::int64_t carrier_assists = 0;
    std::int64_t spotted_carriers = 0;
    [[nodiscard]] bool operator==(MatchCounts const&) const = default;
};

}  // namespace unbound
