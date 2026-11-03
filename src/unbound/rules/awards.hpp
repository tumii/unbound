#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "unbound/game/accuracy.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/match_stats.hpp"

// Roles and awards read from summary rows.
namespace unbound {

/// \brief The role a row reads as, from three pairs: (damage_on_defense, damage_on_offense),
///   (kills_near_enemy_flag, kills_near_own_flag), (kills_after_own_grab,
///   kills_after_enemy_grab). The first of a pair larger -> an offense pair, the second larger
///   -> a defense pair, equal -> neither. More offense pairs -> k_offense, more defense pairs ->
///   k_defense, else k_flex. Pure.
[[nodiscard]] PlayerRole roleOf(MatchStatsRow const& row);

/// \brief The awards of a map summary for `mode`, from `rows`, in AwardKind order.
/// \pre Every row's base and stats are from the same table.
/// \detail Candidate kinds: for ModeKind::k_ctf: k_fastest_grab, k_slowest_grab,
///   k_quickest_conversion, k_longest_conversion, k_longest_pass, k_longest_midair_kill,
///   k_longest_midair_hit, k_most_midairs, k_best_damage_window; for every other mode:
///   k_best_accuracy, k_longest_midair_kill, k_longest_midair_hit, k_most_midairs,
///   k_most_efficient, k_hardest_to_kill. Per kind, among the rows that qualify, the best wins;
///   ties go to the earlier `moment.tick` (highlight kinds), then the lower agent id. A kind no row
///   qualifies for gives no award. Per kind (value; qualifies; best):
///   - highlight kinds (fastest_grab mm/s, slowest_grab mm/s, quickest_conversion ns,
///     longest_conversion ns, longest_pass ns, longest_midair_kill mm, longest_midair_hit mm,
///     best_damage_window hitpoints): the highlight's value with `moment` = the highlight;
///     qualifies when set; best = largest, except slowest_grab and quickest_conversion = smallest.
///   - k_longest_midair_hit is dropped afterwards unless its value is larger than the
///     k_longest_midair_kill award's value (or there is no such award).
///   - k_most_midairs: base.midairs; qualifies when > 0; largest.
///   - k_best_accuracy: per mille, sum(hit) * 1000 / sum(fired) over `stats.accuracy`, integer
///     division; qualifies when sum(fired) >= k_accuracy_min_rounds; largest.
///   - k_most_efficient: base.damage_dealt / base.kills, integer division; qualifies when
///     base.kills > 0; smallest.
///   - k_hardest_to_kill: base.damage_taken / max(base.deaths, 1), integer division; qualifies
///     when base.damage_taken > 0; largest.
///   `moment` is unset for the last four. Pure.
[[nodiscard]] std::vector<Award> pickAwards(ModeKind mode, std::span<SummaryRow const> rows);

}  // namespace unbound
