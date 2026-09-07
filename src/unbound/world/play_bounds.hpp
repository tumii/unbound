#pragma once

#include "src/unbound/world/layer_style.hpp"

namespace unbound {

/// \brief The axis-aligned play area in world millimetres: a suit's body centre is confined to
///   [min_x_mm, max_x_mm] x [min_y_mm, max_y_mm]; projectiles ignore it.
/// \detail World (0, 0) is the map's horizontal centre, as everywhere in GameMap. A well-formed
///   value has min < max on both axes (bake enforces it); nothing here checks it.
struct PlayBoundsMm {
    double min_x_mm = 0.0;
    double max_x_mm = 0.0;
    double min_y_mm = 0.0;
    double max_y_mm = 0.0;
    [[nodiscard]] constexpr bool operator==(PlayBoundsMm const&) const = default;
};

/// \brief How the play-area boundary is drawn: the grid line colour (alpha = line strength) and
///   the line spacing on the vertical faces, both on the x/y tangent and on z.
/// \detail Defaults are the developer's request: bright yellow (1, 0.85, 0, 1) at 1 m. Read by
///   render only; the sim never sees it.
struct BoundsStyle {
    LayerRgba color{1.0f, 0.85f, 0.0f, 1.0f};
    double grid_spacing_mm = 1000.0;
    [[nodiscard]] constexpr bool operator==(BoundsStyle const&) const = default;
};

/// \brief True when (x, y) lies inside `bounds`, edges inclusive.
[[nodiscard]] constexpr bool boundsContain(PlayBoundsMm const& bounds, double x_mm, double y_mm) {
    return x_mm >= bounds.min_x_mm && x_mm <= bounds.max_x_mm && y_mm >= bounds.min_y_mm &&
           y_mm <= bounds.max_y_mm;
}

}  // namespace unbound
