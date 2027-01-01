/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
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

/// \brief Which of a map's flags that capture no zone a match seeds (the zones' flags:
///   seedsZoneFlags).
enum class FlagSeed : std::uint8_t { k_none, k_merc, k_numbered };

/// \brief The flag layout `rules` plays with: k_two_flag when `rules.kind` is ModeKind::k_ctf or
///   k_slice_wars; else k_one_flag when flagScoringOn(rules) (the rabbit and ftdm presets, or
///   any rules a setting turned that way); else k_none. Pure; total.
[[nodiscard]] FlagModeNeed flagModeNeed(ModeRules const& rules);

/// \brief Why a match under `rules` cannot run on a map offering `offered`, as the line the
///   sender (or the start-up console) reads; nullopt when it can.
/// \detail flagModeNeed(rules) == k_two_flag and !offered.two_flag: "<mode_name> needs a
///   two-flag map; <map_stem> is not one". k_one_flag and !offered.one_flag: "<mode_name> needs
///   a one-flag map; <map_stem> is not one". k_none, or the needed flag set offered: nullopt.
///   The other flag set being offered or not never matters. `mode_name` and `map_stem` are
///   copied unchanged. THE predicate both command executors and both start paths use. Pure.
[[nodiscard]] std::optional<std::string> flagModeRefusal(ModeRules const& rules,
                                                         std::string_view mode_name,
                                                         MapFlagModes offered,
                                                         std::string_view map_stem);

/// \brief Which flags that capture no zone a match under `rules` seeds: k_numbered for k_two_flag,
///   k_merc for k_one_flag; for k_none, k_numbered when `rules.kind` is ModeKind::k_roam (free play
///   and the tutorial keep the team flags), else k_none. Pure; total.
[[nodiscard]] FlagSeed flagSeedFor(ModeRules const& rules);

/// \brief Whether a match under `rules` puts the zones' flags in play:
///   modePlaysZoneFlags(rules.kind) (rules/zone_flag_mode.hpp). Pure; total.
[[nodiscard]] bool seedsZoneFlags(ModeRules const& rules);

/// \brief Whether seededFlags(map, to) keeps other stands than seededFlags(map, from) by rule:
///   flagSeedFor differs, or seedsZoneFlags differs and `map` has a flag stand linked to a zone
///   (`MapObjective::zone_index >= 0`).
/// \detail On a map without a linked stand it is exactly `flagSeedFor(from) != flagSeedFor(to)`,
///   also when neither seeds any flag of that map. Pure.
[[nodiscard]] bool flagSeedChanges(GameMap const& map, ModeRules const& from, ModeRules const& to);

/// \brief The flags a match on `map` under `rules` starts with: initialFlags(map), zone flags
///   (isZoneFlag, kinematics/flag.hpp) kept exactly when seedsZoneFlags(rules), every other flag
///   filtered by flagSeedFor(rules) -- k_numbered keeps flags whose team_id is not k_merc_team,
///   k_merc keeps only team-0 flags, k_none keeps none.
/// \detail Every kept flag is at home and owned by nobody (`owner_team` 0), in initialFlags(map)'s
///   order. A map with no stands gives an
///   empty vector. `map.flag_modes` is not consulted (a map without the mode's stands simply
///   seeds nothing of that kind). Pure.
[[nodiscard]] std::vector<FlagState> seededFlags(GameMap const& map, ModeRules const& rules);

}  // namespace unbound
