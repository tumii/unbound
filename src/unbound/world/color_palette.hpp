/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/color.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief The canonical triple of every team slot, `canonicalTeamColors(t)` as `ResolvedColors`
///   (index 0 is MERC).
[[nodiscard]] constexpr std::array<ResolvedColors, k_max_teams + 1> canonicalPaletteTeams() {
    std::array<ResolvedColors, k_max_teams + 1> teams{};
    for (std::size_t t = 0; t < teams.size(); ++t) {
        TeamColors const c = canonicalTeamColors(static_cast<std::uint8_t>(t));
        teams[t] = ResolvedColors{c.team, c.player, c.effect};
    }
    return teams;
}

/// \brief The frame's resolved colours for one viewer: everything a renderer, the HUD or ui needs
///   to colour a team-owned thing, an agent or a round without interpreting the scheme.
/// \detail `teams[t]` is `resolveTeamColors(settings, viewer, t)` for every `t` in
///   0..k_max_teams; `teams[0]` (MERC) also serves every id that is not numbered (the spectator
///   sentinel, out of range), which all resolve alike. A default-constructed palette equals
///   `buildColorPalette(ColorSettings{}, ColorViewer{})`: the canonical triples, no overrides.
struct ColorPalette {
    ColorSettings settings;  ///< the settings it was built from
    ColorViewer viewer;      ///< the viewer it was built for
    std::array<ResolvedColors, k_max_teams + 1> teams = canonicalPaletteTeams();  ///< per team
    friend bool operator==(ColorPalette const&, ColorPalette const&) = default;
};

/// \brief The palette `viewer` sees under `settings`.
[[nodiscard]] ColorPalette buildColorPalette(ColorSettings const& settings, ColorViewer viewer);

/// \brief Rebuilds `palette` as `buildColorPalette(settings, viewer)` when `settings` or `viewer`
///   differ from `palette.settings`/`palette.viewer`; otherwise leaves it untouched.
/// \return Whether it was rebuilt.
bool refreshColorPalette(ColorPalette& palette, ColorSettings const& settings, ColorViewer viewer);

/// \brief Team `team_id`'s resolved roles: `palette.teams[team_id]` for a numbered team, else
///   `palette.teams[0]` (MERC). Equals `resolveTeamColors(palette.settings, palette.viewer,
///   team_id)` for a palette built by `buildColorPalette`.
[[nodiscard]] ResolvedColors const& paletteTeam(ColorPalette const& palette, std::uint8_t team_id);

/// \brief `who`'s roles: `resolveAgentColors(palette.settings, palette.viewer, who)`.
[[nodiscard]] ResolvedColors paletteAgent(ColorPalette const& palette, ColorIdentity const& who);

/// \brief A round's draw colour: `resolveProjectileColor(palette.settings, palette.viewer,
///   owner_agent, owner_team, weapon_color)`.
[[nodiscard]] Color paletteProjectile(ColorPalette const& palette, std::uint64_t owner_agent,
                                      std::uint8_t owner_team, Color weapon_color);

}  // namespace unbound
