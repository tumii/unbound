#pragma once

#include <cstdint>

#include "src/unbound/world/game_mode.hpp"

namespace unbound {

// DATA + one pure function: the per-mode score formula that turns a player's raw stats
// (kills/damage/captures/returns) into the single SCORE column the scoreboard shows -- a
// dependency-free leaf beside game_mode, so the server, net and ui can all name a
// ScoreWeights/scoreFor without linking the algorithm that produces the stats themselves.

/// \brief The per-mode score weights: each field is the SCORE credited per unit of that stat.
/// \detail `per_100_damage` applies to `damage_dealt / 100` (integer division), not to raw
///   hitpoints -- so 99 damage credits nothing and 100 credits one unit.
struct ScoreWeights {
    std::int64_t per_kill = 0;
    std::int64_t per_100_damage = 0;
    std::int64_t per_capture = 0;
    std::int64_t per_return = 0;
};

/// \brief The score weights for `scoring`: `k_captures` (ctf, roughball) rewards the objective
///   (1000/capture, 100/return, 10/kill); every other kind uses the tdm-style formula (100/kill,
///   1 per 100 damage) -- developer decision 2026-09-15, "the tdm formula everywhere that is not
///   ctf". Pure, constexpr.
[[nodiscard]] constexpr ScoreWeights scoreWeightsFor(ScoringKind scoring) {
    if (scoring == ScoringKind::k_captures) return ScoreWeights{10, 0, 1000, 100};
    return ScoreWeights{100, 1, 0, 0};
}

/// \brief The SCORE column's value: `w.per_kill*kills + w.per_100_damage*(damage_dealt/100) +
///   w.per_capture*captures + w.per_return*returns`, integer arithmetic throughout
///   (`damage_dealt/100` truncates toward zero before the weight is applied).
/// \pre `kills`, `damage_dealt`, `captures`, `returns` are each >= 0 -- a negative input is a
///   programming error (no stat this is fed from can go negative).
[[nodiscard]] constexpr std::int64_t scoreFor(std::int64_t kills, std::int64_t damage_dealt,
                                              std::int64_t captures, std::int64_t returns,
                                              ScoreWeights w) {
    return w.per_kill * kills + w.per_100_damage * (damage_dealt / 100) + w.per_capture * captures +
           w.per_return * returns;
}

}  // namespace unbound
