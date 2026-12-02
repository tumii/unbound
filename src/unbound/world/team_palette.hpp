/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "unbound/common/color.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief A team's three colour roles: `team` (armour, deployables, HUD backgrounds), `effect`
///   (thrusters, shields, flag, outlines, team marks), `player` (emissives, lasers, names).
struct TeamColors {
    Color team;    ///< armour base, deployable base, HUD backgrounds
    Color effect;  ///< thrusters, shields, flag cloth, outlines, every "which team is this" mark
    Color player;  ///< emissives, lasers, names
    friend bool operator==(TeamColors const&, TeamColors const&) = default;
};

/// \brief MERC's three roles: team #F3EADF, effect #B82132, player #F05252, every alpha 255.
///   Also the colours of every id that is not a numbered team (the spectator sentinel, any
///   out-of-range id): there is no other "no team" triple.
inline constexpr TeamColors k_merc_colors{Color{243, 234, 223, 255}, Color{184, 33, 50, 255},
                                          Color{240, 82, 82, 255}};

/// \brief `team_id`'s canonical colours: CORE (1), DEEP (2), placeholders for 3 and 4, and
///   `k_merc_colors` for every other value (`k_merc_team`, `k_spectator_team`, out of range).
/// \detail Total: every input yields a triple. Every numbered team's `effect` differs from every
///   other numbered team's `effect` and from `k_merc_colors.effect`; teams 1, 2 and MERC differ
///   pairwise in every role; all alphas are 255.
[[nodiscard]] constexpr TeamColors canonicalTeamColors(std::uint8_t team_id) {
    switch (team_id) {
        case 1:
            return TeamColors{Color{48, 62, 85, 255}, Color{53, 182, 164, 255},
                              Color{85, 205, 235, 255}};
        case 2:
            return TeamColors{Color{56, 59, 64, 255}, Color{242, 193, 78, 255},
                              Color{240, 120, 60, 255}};
        case 3:
            return TeamColors{Color{58, 58, 58, 255}, Color{242, 204, 51, 255},
                              Color{248, 229, 153, 255}};
        case 4:
            return TeamColors{Color{58, 58, 58, 255}, Color{89, 217, 115, 255},
                              Color{172, 236, 185, 255}};
        default:
            return k_merc_colors;
    }
}
static_assert(k_max_teams == 4, "the team palette must cover every numbered team");

/// \brief Display name per team id 0..k_max_teams: "MERC", "CORE", "DEEP", "team 3", "team 4";
///   every entry non-empty and pairwise distinct. Every text naming a team reads it.
inline constexpr std::array<std::string_view, k_max_teams + 1> k_team_names = {
    "MERC", "CORE", "DEEP", "team 3", "team 4"};

/// \brief Whether `team_id` is a numbered team, `1..k_max_teams` (not MERC (0), not the spectator
///   sentinel).
[[nodiscard]] constexpr bool isNumberedTeam(std::uint8_t team_id) {
    return team_id >= 1 && team_id <= k_max_teams;
}

/// \brief The text naming team `team_id`: `k_team_names[team_id]` for `team_id <= k_max_teams`
///   (so `k_merc_team` reads "MERC"), else "team <team_id>" (decimal; e.g. the spectator
///   sentinel reads "team 255").
[[nodiscard]] inline std::string teamDisplayName(std::uint8_t team_id) {
    if (team_id <= k_max_teams) return std::string(k_team_names[team_id]);
    return "team " + std::to_string(team_id);
}

}  // namespace unbound
