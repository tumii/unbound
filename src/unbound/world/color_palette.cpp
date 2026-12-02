/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/color_palette.hpp"

#include "src/unbound/world/color_resolve.hpp"

namespace unbound {

ColorPalette buildColorPalette(ColorSettings const& settings, ColorViewer viewer) {
    ColorPalette palette{settings, viewer, {}};
    for (std::size_t t = 0; t < palette.teams.size(); ++t) {
        palette.teams[t] = resolveTeamColors(settings, viewer, static_cast<std::uint8_t>(t));
    }
    return palette;
}

bool refreshColorPalette(ColorPalette& palette, ColorSettings const& settings, ColorViewer viewer) {
    if (palette.settings == settings && palette.viewer == viewer) return false;
    palette = buildColorPalette(settings, viewer);
    return true;
}

ResolvedColors const& paletteTeam(ColorPalette const& palette, std::uint8_t team_id) {
    return palette.teams[isNumberedTeam(team_id) ? team_id : 0];
}

ResolvedColors paletteAgent(ColorPalette const& palette, ColorIdentity const& who) {
    return resolveAgentColors(palette.settings, palette.viewer, who);
}

Color paletteProjectile(ColorPalette const& palette, std::uint64_t owner_agent,
                        std::uint8_t owner_team, Color weapon_color) {
    return resolveProjectileColor(palette.settings, palette.viewer, owner_agent, owner_team,
                                  weapon_color);
}

}  // namespace unbound
