#pragma once

#include <array>
#include <cstdint>
#include <optional>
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

/// \brief The colours of anything without a numbered team (team 0, the spectator sentinel, any
///   out-of-range id): a neutral grey triple, distinct from every numbered team's in each role.
inline constexpr TeamColors k_no_team_colors{Color{74, 78, 87, 255}, Color{179, 179, 199, 255},
                                             Color{153, 153, 173, 255}};

/// \brief `team_id`'s canonical colours: CORE (1), DEEP (2), placeholders for 3 and 4; nullopt
///   for 0, `k_spectator_team` and every other value.
/// \detail Every numbered team's `effect` differs from every other numbered team's `effect` and
///   from `k_no_team_colors.effect`; teams 1 and 2 differ in every role; all alphas are 255.
[[nodiscard]] constexpr std::optional<TeamColors> canonicalTeamColors(std::uint8_t team_id) {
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
            return std::nullopt;
    }
}
static_assert(k_max_teams == 4, "the team palette must cover every numbered team");

/// \brief Display name per team id: index 0 is "" ("no team"), 1..k_max_teams non-empty and
///   pairwise distinct ("CORE", "DEEP", "team 3", "team 4"). Every text naming a team reads it.
inline constexpr std::array<std::string_view, k_max_teams + 1> k_team_names = {"", "CORE", "DEEP",
                                                                               "team 3", "team 4"};

/// \brief Whether `team_id` is a numbered team, `1..k_max_teams` (not 0, not the spectator
///   sentinel).
[[nodiscard]] constexpr bool isNumberedTeam(std::uint8_t team_id) {
    return team_id >= 1 && team_id <= k_max_teams;
}

/// \brief One team hue as linear RGB in [0, 1].
/// \todo ISSUE 26-09-30-19 Palette/Hue cleanup and colour doc nits
struct TeamHue {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    friend bool operator==(TeamHue const&, TeamHue const&) = default;
};

/// \brief `k_no_team_colors.effect` as a float hue.
inline constexpr TeamHue k_no_team_hue{static_cast<float>(k_no_team_colors.effect.r) / 255.0f,
                                       static_cast<float>(k_no_team_colors.effect.g) / 255.0f,
                                       static_cast<float>(k_no_team_colors.effect.b) / 255.0f};

/// \brief `canonicalTeamColors(team_id)->effect` as a float hue; nullopt where
///   `canonicalTeamColors` is.
[[nodiscard]] constexpr std::optional<TeamHue> teamHue(std::uint8_t team_id) {
    std::optional<TeamColors> const colors = canonicalTeamColors(team_id);
    if (!colors) {
        return std::nullopt;
    }
    return TeamHue{static_cast<float>(colors->effect.r) / 255.0f,
                   static_cast<float>(colors->effect.g) / 255.0f,
                   static_cast<float>(colors->effect.b) / 255.0f};
}

}  // namespace unbound
