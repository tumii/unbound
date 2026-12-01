/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/play_bounds.hpp"

// Pure play-area boundary mesh builder for the 3D render path.
//
// Self-contained geometry kernel (no SDL, no mp-units, no I/O): the vertical wall of a
// PlayBoundsMm rectangle or circle, in the same TerrainVertex layout terrain/structure/spawn-zone
// geometry already uses, so BoundsGridRenderer uploads it exactly like every other pass.

namespace unbound::render3d {

/// \brief A play-area boundary as drawable geometry (TerrainVertex layout, triangle list): a
///   rectangle's four vertical faces or a circle's k_bounds_circle_segments quads.
struct BoundsGridMesh {
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;
};

/// \brief Builds the vertical wall of `bounds` spanning z in [z_min_mm, z_max_mm].
/// \detail Rectangle: four faces, 16 vertices, 24 indices, face order min_x, max_x, min_y, max_y.
///   Each face's four vertices carry that face's inward unit normal (+x, -x, +y, -y
///   respectively); triangles wind CCW seen from inside the play area. Circle:
///   k_bounds_circle_segments (N) quads, 4 vertices and 6 indices each, the quad corners on the
///   circle at angles 2*pi*i/N from +x counter-clockwise (i and i + 1, the last quad closing at
///   angle 0); each vertex carries the inward unit radial normal at its own angle; triangles wind
///   CCW seen from inside. Vertex positions are exactly the shape's own coordinates -- no inset
///   here (the renderer shrinks the bounds it passes by k_bounds_wall_inset_mm).
/// \pre Rectangle: `bounds.min_x_mm < bounds.max_x_mm`, `bounds.min_y_mm < bounds.max_y_mm`.
///   Circle: `bounds.radius_mm > 0`. Both: `z_min_mm < z_max_mm`. Violated ->
///   std::invalid_argument.
[[nodiscard]] BoundsGridMesh buildBoundsGridMesh(PlayBoundsMm const& bounds, double z_min_mm,
                                                 double z_max_mm);

/// \brief `bounds` shrunk by `inset_mm`: a rectangle on every side, a circle's radius (centre
///   kept).
/// \pre `inset_mm >= 0`; less than half the rectangle's smaller side, or less than the circle's
///   radius. Violated -> std::invalid_argument.
[[nodiscard]] PlayBoundsMm insetBounds(PlayBoundsMm const& bounds, double inset_mm);

/// \brief The flat overview outline of `bounds` at z = z_mm, `ring_width_mm` wide, lying entirely
///   in that plane -- the map-select overview's own boundary geometry.
/// \detail A vertical wall is exactly edge-on (zero projected area) under the map-select camera's
///   true top-down orthographic view (render/view_tuning.hpp's k_map_cam_pitch), so it never
///   rasterizes there; a horizontal quad facing that camera does. Rectangle: four independent quads
///   (bottom, top, left, right), every vertex carrying the +z unit normal, CCW seen from +z; the
///   top/bottom strips span the full `bounds` width so the four corners are covered without
///   mitering. Circle: the annulus between radius - ring_width_mm and radius,
///   k_bounds_circle_segments quads at the same angles as buildBoundsGridMesh, every vertex normal
///   +z, CCW seen from +z. `BoundsGridRenderer` draws this only when its `overview` flag is set,
///   and `bounds_grid.frag` skips the periodic grid line/glow entirely in that case (a solid fill).
/// \pre Rectangle: `bounds.min_x_mm < bounds.max_x_mm`, `bounds.min_y_mm < bounds.max_y_mm`;
///   `ring_width_mm` in `(0, half the rectangle's smaller side]`. Circle: `ring_width_mm` in
///   `(0, bounds.radius_mm]`. Violated -> std::invalid_argument.
[[nodiscard]] BoundsGridMesh buildBoundsRingMesh(PlayBoundsMm const& bounds, double z_mm,
                                                 double ring_width_mm);

}  // namespace unbound::render3d
