/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "unbound/game/accuracy.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/match_stats.hpp"

// Awards read from summary rows.
namespace unbound {

/// \brief The awards of a map summary for `mode`, from `rows`, in AwardKind order.
/// \pre Every row's base and stats are from the same table.
/// \detail Candidate kinds: for ModeKind::k_ctf: k_fastest_grab, k_slowest_grab,
///   k_quickest_conversion, k_longest_conversion, k_longest_pass, k_closest_flag_denial,
///   k_closest_clutch_return, k_longest_midair_kill, k_longest_midair_hit, k_most_midairs,
///   k_best_damage_window; for every other mode: k_closest_flag_denial, k_closest_clutch_return,
///   k_longest_midair_kill, k_longest_midair_hit, k_most_midairs, k_best_accuracy,
///   k_most_efficient, k_hardest_to_kill. Per kind, among the rows that qualify, the best wins;
///   ties go to the earlier `moment.tick` (highlight kinds), then the lower agent id. A kind no row
///   qualifies for gives no award. Per kind (value; qualifies; best):
///   - highlight kinds (fastest_grab mm/s, slowest_grab mm/s, quickest_conversion ns,
///     longest_conversion ns, longest_pass ns, closest_flag_denial ns, closest_clutch_return ns,
///     longest_midair_kill mm, longest_midair_hit mm, best_damage_window hitpoints): the
///     highlight's value with `moment` = the highlight; qualifies when set; best = largest, except
///     slowest_grab, quickest_conversion, closest_flag_denial and closest_clutch_return =
///     smallest.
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
