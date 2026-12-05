/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_element_style.hpp"

#include "unbound/common/color.hpp"

namespace unbound::render {

HudColor hudElementBorderColor(HudElement const& e, ColorPalette const& palette,
                               std::uint8_t team) {
    if (!e.team_border) return e.color;
    Color const c = paletteTeam(palette, team).effect;
    return HudColor{c.r, c.g, c.b, e.color.a};
}

HudColor hudElementBgColor(HudElement const& e, ColorPalette const& palette, std::uint8_t team) {
    if (!e.team_bg) return e.bg;
    Color const c = paletteTeam(palette, team).team;
    return HudColor{c.r, c.g, c.b, e.bg.a};
}

VoiceBoxStyle voiceBoxStyle(HudElement const& e, ColorPalette const& palette, std::uint8_t team) {
    constexpr HudColor k_absent_color{255, 255, 255, 255};
    constexpr HudColor k_default_key{255, 191, 64, 255};
    constexpr HudColor k_default_cell{0, 0, 0, 120};
    VoiceBoxStyle style;
    if (e.bg.a > 0 || e.team_bg) style.fill = hudElementBgColor(e, palette, team);
    style.border_px = e.border_px;
    style.border = hudElementBorderColor(e, palette, team);
    style.key = e.color == k_absent_color ? k_default_key : e.color;
    style.cell = e.fill.a > 0 ? e.fill : k_default_cell;
    style.empty_cell = HudColor{style.cell.r, style.cell.g, style.cell.b,
                                static_cast<std::uint8_t>(style.cell.a / 3)};
    return style;
}

}  // namespace unbound::render
