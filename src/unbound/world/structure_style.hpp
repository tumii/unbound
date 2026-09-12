#pragma once

#include "src/unbound/world/layer_style.hpp"

namespace unbound {

/// \brief How one structure primitive is drawn by the 3D structure pass: a fill blended over the
///   height palette by its alpha, a world-x/y grid colour whose alpha is the line strength, and a
///   crease-edge outline colour whose alpha is the line strength (0 = no outline).
/// \detail Defaults are the developer's request: bright grey fill (0.80, alpha 1 -- the height
///   palette is fully replaced), a faintly darker grey grid (0.66, alpha 1) and no outline. Read by
///   render only; the sim never sees it. Every StructurePrimitive carries its effective style and
///   GameMap::structure_style is the map default that bakeMap resolved it from.
struct StructureStyle {
    LayerRgba fill_color{0.80f, 0.80f, 0.80f, 1.0f};
    LayerRgba grid_color{0.66f, 0.66f, 0.66f, 1.0f};
    LayerRgba outline_color{0.0f, 0.0f, 0.0f, 0.0f};
    [[nodiscard]] constexpr bool operator==(StructureStyle const&) const = default;
};

}  // namespace unbound
