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

}  // namespace unbound::render3d
