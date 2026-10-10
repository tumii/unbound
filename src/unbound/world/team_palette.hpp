#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/world/game_mode.hpp"

// The one team palette, SDL-free so the dedicated server and the browser
// panel can name the same colours the renderers draw without linking SDL.
// render/visuals.hpp's teamColor / k_spawn_zone_unbound_color derive from
// this -- never a second table.

namespace unbound {

/// \brief One team hue as linear RGB in [0, 1], SDL-free so the dedicated server and the browser
///   panel can name the same colour the renderers draw.
/// \todo ISSUE 26-09-30-19 Palette/Hue cleanup and colour doc nits
struct TeamHue {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    friend bool operator==(TeamHue const&, TeamHue const&) = default;
};

/// \brief The hue an overview symbol / spawn zone / capsule uses for "no team" (team 0) --
///   neutral slate, deliberately not a fifth team colour.
inline constexpr TeamHue k_no_team_hue{0.78f, 0.80f, 0.86f};

/// \brief `team_id`'s hue from the one team palette: 1 red, 2 blue, 3 gold, 4 green; nullopt for
///   0 ("no team"), for `k_spectator_team`, and for any other value.
/// \detail THE palette: render/visuals.hpp's `teamColor` is this converted to SDL_FColor, never a
///   second table.
[[nodiscard]] constexpr std::optional<TeamHue> teamHue(std::uint8_t team_id) {
    switch (team_id) {
        case 1:
            return TeamHue{0.95f, 0.30f, 0.25f};  // red
        case 2:
            return TeamHue{0.25f, 0.55f, 1.00f};  // blue
        case 3:
            return TeamHue{0.95f, 0.80f, 0.20f};  // gold
        case 4:
            return TeamHue{0.35f, 0.85f, 0.45f};  // green
        default:
            return std::nullopt;
    }
}
static_assert(k_max_teams == 4, "the team palette must cover every numbered team");

/// \brief The colour word of each numbered team's hue, indexed by team id (0 = "", the
///   "no team" sentinel), for HUD text such as "has the blue flag". Named from `teamHue`'s own
///   table -- the one source of which team is which colour.
inline constexpr std::array<char const*, k_max_teams + 1> k_team_names = {"", "red", "blue", "gold",
                                                                          "green"};

}  // namespace unbound
