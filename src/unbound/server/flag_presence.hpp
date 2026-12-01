/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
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

/// \brief Which flag layout a mode needs from its map.
enum class FlagModeNeed : std::uint8_t { k_none, k_one_flag, k_two_flag };

/// \brief Which of a map's flags a match seeds.
enum class FlagSeed : std::uint8_t { k_none, k_merc, k_numbered };

/// \brief The flag layout `rules` plays with: k_two_flag when `rules.kind` is ModeKind::k_ctf or
///   k_slice_wars; else k_one_flag when flagScoringOn(rules) (the rabbit and ftdm presets, or
///   any rules a setting turned that way); else k_none. Pure; total.
[[nodiscard]] FlagModeNeed flagModeNeed(ModeRules const& rules);

/// \brief Which flags a match under `rules` seeds: k_numbered for k_two_flag, k_merc for
///   k_one_flag; for k_none, k_numbered when `rules.kind` is ModeKind::k_roam (free play and the
///   tutorial keep the team flags), else k_none. Pure; total.
[[nodiscard]] FlagSeed flagSeedFor(ModeRules const& rules);

/// \brief The flags a match on `map` under `rules` starts with: initialFlags(map) filtered by
///   flagSeedFor(rules) -- k_numbered keeps flags whose team_id is not k_merc_team, k_merc keeps
///   only team-0 flags, k_none keeps none.
/// \detail Kept flags are at home, in initialFlags(map)'s order. A map with no stands gives an
///   empty vector. `map.flag_modes` is not consulted (a map without the mode's stands simply
///   seeds nothing of that kind). Pure.
[[nodiscard]] std::vector<FlagState> seededFlags(GameMap const& map, ModeRules const& rules);

}  // namespace unbound
