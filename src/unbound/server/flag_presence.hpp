#pragma once

#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/flag.hpp"

namespace unbound {

/// \brief Whether a flag changes the score under `rules`, the condition under which a MERC
///   (team 0) flag is in play.
/// \detail True when `rules.scoring` is ScoringKind::k_kills or k_lives and
///   `rules.flag_kill_holder != rules.flag_kill_others` (a kill's worth then depends on carrying,
///   flagKillMultiplier in rules/match.hpp), or when `rules.scoring` is k_kills,
///   `rules.team_count == 0` and `rules.flag_hold_score > 0` (stepMatch's hold score). False
///   otherwise, whatever the flag numbers, for every other scoring kind (k_none, k_rounds,
///   k_captures). Pure; total.
[[nodiscard]] bool flagScoringOn(ModeRules const& rules);

/// \brief The flags a match on `map` under `rules` starts with: `initialFlags(map)` without its
///   team-0 flags when `!flagScoringOn(rules)`.
/// \detail Flags of numbered teams are always kept. Kept flags are at home, in
///   `initialFlags(map)`'s order. A map with no stands gives an empty vector. Pure.
[[nodiscard]] std::vector<FlagState> seededFlags(GameMap const& map, ModeRules const& rules);

}  // namespace unbound
