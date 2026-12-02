/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "unbound/structure/layer_style.hpp"

namespace unbound {

/// The most paints whose layer mask holds any one layer; the 3D terrain pass sizes its uniform
/// arrays from it, and bakeMap rejects a map over it.
inline constexpr std::uint32_t k_max_terrain_paints_per_layer = 8;
/// The most outline vertices (= edges), summed over the paints of any one layer; bakeMap rejects a
/// map over it.
inline constexpr std::uint32_t k_max_terrain_paint_edges_per_layer = 96;
/// The highest layer index a paint can name (layer_mask is 32 bits).
inline constexpr std::uint32_t k_max_terrain_paint_layer = 31;

/// \brief One vertex of a terrain paint's outline, in world millimetres, and the edge that leaves
///   it.
/// \detail The edge runs to the next vertex (the last vertex's edge to the first). `sweep_deg == 0`
///   is a straight edge; otherwise the edge is a circular arc turning through `sweep_deg` degrees,
///   positive counter-clockwise seen from +z, which puts the arc to the right of the directed chord
///   (paint_outline.hpp has the geometry). Field-wise equality.
struct PaintVertex {
    double x_mm = 0.0;
    double y_mm = 0.0;
    double sweep_deg = 0.0;
    friend bool operator==(PaintVertex const&, PaintVertex const&) = default;
};

/// \brief A plan-view area that gives the terrain surfaces of chosen layers its own fill and grid
///   colour (render only, never in the sim).
/// \detail `outline` is the closed boundary (paint_outline.hpp: even-odd inside rule). Bit k of
///   `layer_mask` set = the paint applies to layer k's surface. `fill_color` and `grid_color` take
///   the place of the layer style's fill and grid colour inside the outline; the layer's
///   height-line colour stays. Later paints in `GameMap::terrain_paints` lie over earlier ones.
///   Field-wise equality.
struct TerrainPaint {
    std::vector<PaintVertex> outline;
    std::uint32_t layer_mask = 0;
    LayerRgba fill_color;
    LayerRgba grid_color;
    friend bool operator==(TerrainPaint const&, TerrainPaint const&) = default;
};

}  // namespace unbound
