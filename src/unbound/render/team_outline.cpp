/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/team_outline.hpp"

#include "unbound/common/color.hpp"
#include "unbound/structure/layer_style.hpp"

namespace unbound::render {

StructureStyle drawnStructureStyle(StructureStyle const& style,
                                   std::span<std::uint8_t const> spawn_zone_teams,
                                   ColorPalette const& palette) {
    std::uint8_t const team = outlineTeam(style, spawn_zone_teams);
    if (team == 0) return style;
    ColorF32 const effect = toFloat(paletteTeam(palette, team).effect);
    StructureStyle drawn = style;
    drawn.outline_color = LayerRgba{effect.r, effect.g, effect.b, 1.0f};
    return drawn;
}

}  // namespace unbound::render
