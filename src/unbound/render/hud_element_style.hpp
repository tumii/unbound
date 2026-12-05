/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/world/color_palette.hpp"

namespace unbound::render {

/// \brief An element's border colour: `paletteTeam(palette, team).effect`'s RGB at `e.color`'s
///   alpha when `e.team_border`, else `e.color`. Team 0 and any team paletteTeam accepts resolve
///   as paletteTeam does. Pure.
[[nodiscard]] HudColor hudElementBorderColor(HudElement const& e, ColorPalette const& palette,
                                             std::uint8_t team);

/// \brief An element's background colour: `paletteTeam(palette, team).team`'s RGB at `e.bg`'s
///   alpha when `e.team_bg`, else `e.bg`. Team 0 and any team paletteTeam accepts resolve as
///   paletteTeam does. Pure.
[[nodiscard]] HudColor hudElementBgColor(HudElement const& e, ColorPalette const& palette,
                                         std::uint8_t team);

/// \brief How the voice-menu box (and the poll panel drawn in the same element) draws.
struct VoiceBoxStyle {
    std::optional<HudColor> fill;  ///< box background; nullopt: the HUD panel plate
    float border_px = 0.0f;        ///< outline width; 0: the default window border
    HudColor border;               ///< outline colour when border_px > 0
    HudColor key;                  ///< the "[K]" accent
    HudColor cell;                 ///< backdrop of a cell holding a row
    HudColor empty_cell;           ///< backdrop of an empty cell
    bool operator==(VoiceBoxStyle const&) const = default;
};

/// \brief The style of a voice_menu element `e` for the viewer's `team`. Pure.
/// \detail fill = hudElementBgColor when e.bg.a > 0 or e.team_bg, else nullopt. border_px =
///   e.border_px; border = hudElementBorderColor. key = e.color unless it is {255,255,255,255}
///   (the absent token), then {255,191,64,255}. cell = e.fill when e.fill.a > 0, else
///   {0,0,0,120}. empty_cell = cell's RGB with alpha cell.a / 3 (integer division). Team 0 and
///   any team paletteTeam accepts resolve as paletteTeam does.
[[nodiscard]] VoiceBoxStyle voiceBoxStyle(HudElement const& e, ColorPalette const& palette,
                                          std::uint8_t team);

}  // namespace unbound::render
