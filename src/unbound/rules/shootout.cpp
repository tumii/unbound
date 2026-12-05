/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/shootout.hpp"

#include <algorithm>
#include <cstddef>
#include <tuple>
#include <utility>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/round_roster.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief splitmix64's finaliser of `x`.
std::uint64_t splitmix64(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31U);
}

/// \brief Sign of num_a / max(den_a, 1) − num_b / max(den_b, 1), compared exactly: −1, 0 or 1.
int compareRatio(std::int64_t num_a, std::int64_t den_a, std::int64_t num_b, std::int64_t den_b) {
    __int128 const lhs = static_cast<__int128>(num_a) * std::max<std::int64_t>(den_b, 1);
    __int128 const rhs = static_cast<__int128>(num_b) * std::max<std::int64_t>(den_a, 1);
    if (lhs < rhs) {
        return -1;
    }
    return lhs > rhs ? 1 : 0;
}

}  // namespace

std::vector<std::uint64_t> shootoutDraw(std::span<std::uint64_t const> members,
                                        std::uint64_t seed) {
    std::vector<std::pair<std::uint64_t, std::uint64_t>> keyed;
    keyed.reserve(members.size());
    for (std::uint64_t const id : members) {
        keyed.emplace_back(splitmix64(id ^ seed), id);
    }
    std::ranges::sort(keyed);
    std::vector<std::uint64_t> out;
    out.reserve(keyed.size());
    for (auto const& entry : keyed) {
        out.push_back(entry.second);
    }
    return out;
}

std::vector<std::uint64_t> shootoutLineOrder(std::span<std::uint64_t const> members,
                                             StatsTable const& stats,
                                             std::span<std::uint64_t const> draw) {
    auto const stats_of = [&stats](std::uint64_t id) {
        auto const it = stats.find(id);
        return it == stats.end() ? PlayerStats{} : it->second;
    };
    auto const draw_rank = [&draw](std::uint64_t id) {
        auto const it = std::ranges::find(draw, id);
        return static_cast<std::size_t>(it - draw.begin());
    };
    std::vector<std::uint64_t> out(members.begin(), members.end());
    std::ranges::sort(out, [&](std::uint64_t a, std::uint64_t b) {
        PlayerStats const sa = stats_of(a);
        PlayerStats const sb = stats_of(b);
        if (int const kd = compareRatio(sa.kills, sa.deaths, sb.kills, sb.deaths); kd != 0) {
            return kd < 0;
        }
        if (int const dr =
                compareRatio(sa.damage_dealt, sa.damage_taken, sb.damage_dealt, sb.damage_taken);
            dr != 0) {
            return dr < 0;
        }
        return std::tuple{draw_rank(a), a} < std::tuple{draw_rank(b), b};
    });
    return out;
}

std::int32_t shootoutDrainStep(std::int32_t max_armor, std::int64_t drain_tick) {
    if (drain_tick <= 0 || max_armor <= 0) {
        return 0;
    }
    std::int64_t const ticks_per_second = 1'000'000'000 / k_physics_tick_ns;
    std::int64_t const denominator = 100 * ticks_per_second;
    auto const cumulative = [&](std::int64_t e) {
        return static_cast<std::int64_t>(max_armor) * k_shootout_drain_percent_per_s * e /
               denominator;
    };
    return static_cast<std::int32_t>(cumulative(drain_tick) - cumulative(drain_tick - 1));
}

std::vector<std::uint64_t> shootoutLine(MatchState const& match, std::uint8_t team) {
    std::vector<std::uint64_t> out;
    if (match.rules.kind != ModeKind::k_shootout || team < 1 || team > match.rules.team_count) {
        return out;
    }
    for (std::uint64_t const id : match.shootout_line) {
        auto const rec = match.teams.find(id);
        if (rec == match.teams.end() || rec->second != team) {
            continue;
        }
        if (std::ranges::find(match.queue, id) == match.queue.end() ||
            std::ranges::find(match.eliminated, id) != match.eliminated.end()) {
            continue;
        }
        out.push_back(id);
    }
    return out;
}

std::vector<std::uint64_t> shootoutMembers(MatchState const& match) {
    std::vector<std::uint64_t> members;
    for (std::uint64_t const id : match.queue) {
        auto const rec = match.teams.find(id);
        if (rec != match.teams.end() && (rec->second == 1 || rec->second == 2)) {
            members.push_back(id);
        }
    }
    return members;
}

std::vector<std::uint64_t> shootoutNextLine(MatchState const& match, StatsTable const& stats) {
    std::vector<std::uint64_t> const members = shootoutMembers(match);
    return shootoutLineOrder(members, stats, match.shootout_draw);
}

std::vector<std::uint64_t> shootoutShownLine(MatchState const& match, StatsTable const& stats,
                                             std::uint8_t team) {
    std::vector<std::uint64_t> out;
    if (match.rules.kind != ModeKind::k_shootout || (team != 1 && team != 2)) {
        return out;
    }
    if (match.phase == MatchPhase::k_live) {
        return shootoutLine(match, team);
    }
    if (match.phase != MatchPhase::k_intermission || match.match_over) {
        return out;
    }
    for (std::uint64_t const id : shootoutNextLine(match, stats)) {
        auto const rec = match.teams.find(id);
        if (rec != match.teams.end() && rec->second == team) {
            out.push_back(id);
        }
    }
    return out;
}

std::optional<std::uint64_t> shootoutFighter(MatchState const& match, std::uint8_t team) {
    if (match.rules.kind != ModeKind::k_shootout || team < 1 || team > k_max_teams) {
        return std::nullopt;
    }
    return match.shootout_fighters[team];
}

bool shootoutBodyAllowed(MatchState const& match, std::uint64_t agent_id) {
    return !shootoutRoundRunning(match.rules.kind, match.phase) ||
           shootoutFighter(match, 1) == agent_id || shootoutFighter(match, 2) == agent_id;
}

}  // namespace unbound
