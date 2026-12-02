/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/terrain_paint_uniforms.hpp"

#include <cstdint>
#include <numbers>

#include "src/unbound/world/paint_outline.hpp"

namespace unbound::render3d {

namespace {

/// \brief Writes `c` into `out` as r, g, b, a.
void storeRgba(float (&out)[4], LayerRgba const& c) {
    out[0] = c.r;
    out[1] = c.g;
    out[2] = c.b;
    out[3] = c.a;
}

}  // namespace

TerrainPaintFragUniforms makeTerrainPaintFragUniforms(std::span<TerrainPaint const> paints,
                                                      std::size_t layer, bool overview) {
    TerrainPaintFragUniforms u{};
    if (layer > k_max_terrain_paint_layer) return u;
    std::uint32_t const bit = std::uint32_t{1} << layer;
    std::size_t count = 0;
    std::size_t edges = 0;
    for (TerrainPaint const& paint : paints) {
        if ((paint.layer_mask & bit) == 0) continue;
        std::size_t const n = paint.outline.size();
        if (count + 1 > k_max_terrain_paints_per_layer ||
            edges + n > k_max_terrain_paint_edges_per_layer) {
            break;
        }
        PaintBoundsMm const b = paintOutlineBounds(paint.outline);
        u.bounds[count][0] = static_cast<float>(b.min_x_mm);
        u.bounds[count][1] = static_cast<float>(b.min_y_mm);
        u.bounds[count][2] = static_cast<float>(b.max_x_mm);
        u.bounds[count][3] = static_cast<float>(b.max_y_mm);
        storeRgba(u.fill[count], paint.fill_color);
        storeRgba(u.grid[count], paint.grid_color);
        if (overview) u.grid[count][3] = 0.0f;
        u.range[count][0] = static_cast<float>(edges);
        u.range[count][1] = static_cast<float>(n);
        for (std::size_t i = 0; i < n; ++i) {
            PaintVertex const& from = paint.outline[i];
            PaintVertex const& to = paint.outline[(i + 1) % n];
            float (&ends)[4] = u.edge_ends[edges + i];
            ends[0] = static_cast<float>(from.x_mm);
            ends[1] = static_cast<float>(from.y_mm);
            ends[2] = static_cast<float>(to.x_mm);
            ends[3] = static_cast<float>(to.y_mm);
            if (from.sweep_deg == 0.0) continue;
            PaintArcCircle const arc = paintEdgeArc(from, to);
            float (&a)[4] = u.edge_arc[edges + i];
            a[0] = static_cast<float>(arc.center_x_mm);
            a[1] = static_cast<float>(arc.center_y_mm);
            a[2] = static_cast<float>(arc.radius_mm);
            a[3] = static_cast<float>(from.sweep_deg * std::numbers::pi / 180.0);
        }
        edges += n;
        ++count;
    }
    u.params[0] = static_cast<float>(count);
    return u;
}

}  // namespace unbound::render3d
