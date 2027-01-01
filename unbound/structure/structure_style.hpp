/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/structure/layer_style.hpp"

namespace unbound {

/// \brief StructureStyle::outline_spawn_zone of a structure that no base's team colours.
inline constexpr std::int32_t k_no_outline_spawn_zone = -1;

/// \brief How one structure primitive is drawn by the 3D structure pass: a fill blended over the
///   height palette by its alpha, a structure-local grid colour (structure.frag grids each
///   structure's own local x/y/z, not world x/y) whose alpha is the line strength, and a
///   crease-edge outline colour whose alpha is the line strength (0 = no outline).
/// \detail Defaults: bright grey fill (0.80, alpha 1 -- the height
///   palette is fully replaced) and a barely-darker grey grid (0.744, alpha 1 -- about 7% darker
///   than the fill, so the two are "very small" apart up close and the grid's own distance fade
///   (structure.frag's k_grid_fade_start) makes it disappear well before it could wash a distant
///   face gray) and no outline. Read by render only; the sim never sees it. Every
///   StructurePrimitive carries its effective style and GameMap::structure_style is the map default
///   that bakeMap resolved it from.
struct StructureStyle {
    LayerRgba fill_color{0.80f, 0.80f, 0.80f, 1.0f};
    LayerRgba grid_color{0.744f, 0.744f, 0.744f, 1.0f};
    LayerRgba outline_color{0.0f, 0.0f, 0.0f, 0.0f};
    /// \brief Index into `GameMap::spawn_zones` of the base whose team colours this structure's
    ///   outline, or k_no_outline_spawn_zone (then `outline_color` is always the outline). Set by
    ///   the bake for a structure authored with "outline_color": "team"; always
    ///   k_no_outline_spawn_zone in GameMap::structure_style, in a region's style and in a feature
    ///   block's.
    std::int32_t outline_spawn_zone = k_no_outline_spawn_zone;
    [[nodiscard]] constexpr bool operator==(StructureStyle const&) const = default;
};

}  // namespace unbound
