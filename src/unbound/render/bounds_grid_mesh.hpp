#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/play_bounds.hpp"

// Pure play-area boundary mesh builder for the 3D render path (PLAN-out-of-bounds-grid).
//
// Self-contained geometry kernel (no SDL, no mp-units, no I/O): the four vertical faces of a
// PlayBoundsMm rectangle, in the same TerrainVertex layout terrain/structure/spawn-zone geometry
// already uses, so BoundsGridRenderer uploads it exactly like every other pass.

namespace unbound::render3d {

/// \brief The four vertical faces of a play-area rectangle as drawable geometry (TerrainVertex
///   layout, triangle list).
struct BoundsGridMesh {
    std::vector<TerrainVertex> vertices;  // 16: 4 per face
    std::vector<std::uint32_t> indices;   // 24: 2 triangles per face
};

/// \brief Builds the four faces of `bounds` spanning z in [z_min_mm, z_max_mm].
/// \detail Face order: min_x, max_x, min_y, max_y. Each face's four vertices carry that face's
///   inward unit normal (+x, -x, +y, -y respectively); triangles wind CCW seen from inside the
///   play area. Vertex positions are exactly the rectangle's plane coordinates -- no inset here
///   (the renderer shrinks the rectangle it passes by k_bounds_wall_inset_mm).
/// \pre `bounds.min_x_mm < bounds.max_x_mm`, `bounds.min_y_mm < bounds.max_y_mm`,
///   `z_min_mm < z_max_mm`; violated -> std::invalid_argument.
[[nodiscard]] BoundsGridMesh buildBoundsGridMesh(PlayBoundsMm const& bounds, double z_min_mm,
                                                 double z_max_mm);

/// \brief `bounds` shrunk by `inset_mm` on every side.
/// \pre `inset_mm >= 0` and less than half the rectangle's smaller side; violated ->
///   std::invalid_argument.
[[nodiscard]] PlayBoundsMm insetBounds(PlayBoundsMm const& bounds, double inset_mm);

/// \brief A flat rectangular picture-frame outline of `bounds`, `ring_width_mm` wide, lying
///   entirely in the world plane `z = z_mm` -- the map-select overview's own boundary geometry.
/// \detail A vertical wall is exactly edge-on (zero projected area) under the map-select camera's
///   true top-down orthographic view (render/view_tuning.hpp's k_map_cam_pitch), so it never
///   rasterizes there (art-critic fix round 1); a horizontal quad facing that camera does. Four
///   independent quads (bottom, top, left, right), every vertex carrying the +z unit normal, CCW
///   seen from +z; the top/bottom strips span the full `bounds` width so the four corners are
///   covered without mitering. `BoundsGridRenderer` draws this only when its `overview` flag is
///   set, and `bounds_grid.frag` skips the periodic grid line/glow entirely in that case (a solid
///   fill), so the exact vertex count/winding here is a rendering-only concern -- not pinned by
///   the same per-triangle-normal test `buildBoundsGridMesh` is.
/// \pre `bounds.min_x_mm < bounds.max_x_mm`, `bounds.min_y_mm < bounds.max_y_mm`; `ring_width_mm`
///   in `(0, half the rectangle's smaller side]`; violated -> std::invalid_argument.
[[nodiscard]] BoundsGridMesh buildBoundsRingMesh(PlayBoundsMm const& bounds, double z_mm,
                                                 double ring_width_mm);

}  // namespace unbound::render3d
