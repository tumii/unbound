/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/structure/structure_style.hpp"

// The outline of a structure that is marked to follow its base's team
// (StructureStyle::outline_spawn_zone): one rule for every view that draws authored outlines.

namespace unbound::render {

/// \brief The numbered team whose colour outlines a structure of `style`, or 0 for its own
///   outline.
/// \detail `spawn_zone_teams[style.outline_spawn_zone]` when that index lies inside the list and
///   the entry is a numbered team (isNumberedTeam), else 0: an unmarked structure
///   (k_no_outline_spawn_zone, or any negative index), an index at or past the list's size, and an
///   entry 0, k_zone_neutral or k_zone_closed all give 0. An empty list gives 0. Pure.
[[nodiscard]] constexpr std::uint8_t outlineTeam(StructureStyle const& style,
                                                 std::span<std::uint8_t const> spawn_zone_teams) {
    if (style.outline_spawn_zone < 0) return 0;
    auto const zone = static_cast<std::size_t>(style.outline_spawn_zone);
    if (zone >= spawn_zone_teams.size()) return 0;
    return isNumberedTeam(spawn_zone_teams[zone]) ? spawn_zone_teams[zone] : std::uint8_t{0};
}

/// \brief The style a structure draws in now: `style`, with `outline_color` replaced by
///   `paletteTeam(palette, t).effect` (each of r, g, b the byte / 255) at alpha 1 when
///   `t = outlineTeam(style, spawn_zone_teams)` is not 0.
/// \detail `spawn_zone_teams` is FrameScene::spawn_zone_effective_teams. Everything else in the
///   style is unchanged, and with `t` 0 all of it is. The alpha is 1 whatever the style's own
///   outline alpha is, so a marked structure shows its team also where its own outline is off.
///   Pure.
[[nodiscard]] StructureStyle drawnStructureStyle(StructureStyle const& style,
                                                 std::span<std::uint8_t const> spawn_zone_teams,
                                                 ColorPalette const& palette);

}  // namespace unbound::render
