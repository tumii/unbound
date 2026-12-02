/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <span>

#include "src/unbound/world/terrain_paint.hpp"

namespace unbound::render3d {

/// \brief The terrain fragment uniform block at slot 2 (terrain.frag `PaintParams`), std140:
///   per paint its bounds, fill, grid and edge range; per edge its ends and arc; then the count.
/// \detail `bounds[k]` = (min x, min y, max x, max y) mm from paintOutlineBounds; `fill[k]`,
///   `grid[k]` straight rgba; `range[k]` = (first edge index, edge count, 0, 0); `edge_ends[e]` =
///   (start x, start y, end x, end y) mm, the end being the next vertex of the same outline (the
///   last vertex's edge ends at the outline's first); `edge_arc[e]` = (centre x, centre y, radius,
///   sweep in radians) from paintEdgeArc for an arc edge, (0, 0, 0, 0) for a straight one; `params`
///   = (paint count, 0, 0, 0). Every entry at or past the packed count is 0. Indices are stored as
///   exact float integers. The array sizes are k_max_terrain_paints_per_layer and
///   k_max_terrain_paint_edges_per_layer; the GLSL declaration repeats them as literals.
struct TerrainPaintFragUniforms {
    float bounds[k_max_terrain_paints_per_layer][4];
    float fill[k_max_terrain_paints_per_layer][4];
    float grid[k_max_terrain_paints_per_layer][4];
    float range[k_max_terrain_paints_per_layer][4];
    float edge_ends[k_max_terrain_paint_edges_per_layer][4];
    float edge_arc[k_max_terrain_paint_edges_per_layer][4];
    float params[4];
};
static_assert(sizeof(TerrainPaintFragUniforms) ==
              16 * (4 * k_max_terrain_paints_per_layer + 2 * k_max_terrain_paint_edges_per_layer +
                    1));
static_assert(sizeof(TerrainPaintFragUniforms) <= 4096);

/// \brief Packs the paints of `paints` whose `layer_mask` holds bit `layer`, in their order.
/// \pre Every paint's outline passes paintOutlineError (bakeMap guarantees it). Violated:
///   unspecified values for that paint, no crash.
/// \detail Selection: paint p is packed when `layer < 32` and `p.layer_mask` has bit `layer` set;
///   `layer >= 32` packs nothing. Packing stops at the first selected paint that would make the
///   count exceed k_max_terrain_paints_per_layer or the edge total exceed
///   k_max_terrain_paint_edges_per_layer; it and every later paint are left out (bakeMap rejects
///   such maps, so only hand-built maps reach this). Edges of paint k occupy indices
///   [range[k].x, range[k].x + range[k].y), packed back to back from 0 in paint order. `overview`
///   writes `grid[k][3] = 0` for every packed paint (rgb still copied), as makeTerrainFragUniforms
///   does for the layer grid; fill is unaffected. An empty span or no selected paint gives count 0
///   and an all-zero block. Pure.
[[nodiscard]] TerrainPaintFragUniforms makeTerrainPaintFragUniforms(
    std::span<TerrainPaint const> paints, std::size_t layer, bool overview);

}  // namespace unbound::render3d
