#pragma once

#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::render3d {

/// \brief The walls of every region with a `style`, in the structure vertex layout, one batch
///   per styled region (map order) carrying that style.
/// \detail Geometry is exactly buildRegionWallMesh's for that region (same loop, same
///   orientation by sign, same per-vertex z, same caps, same triangles in the same order), as
///   StructureVertex quads/triangles:
///   - position and flat normal as there;
///   - `local_position` on a wall = (distance along the loop from its first vertex in mm, 0,
///     z - the loop's lowest bottom z), so structure.frag draws vertical lines every 1 m along
///     the wall and horizontal lines every 1 m up it; on a cap = (x - the loop's vertex centroid
///     x, y - centroid y, z - the loop's lowest bottom z);
///   - edge distances: a wall quad's bottom and top edges (the rims) are crease edges (slots 0
///     and 1: 0 on the vertices of that rim, the perpendicular distance to that rim's line on the
///     others); its two vertical edges are tessellation seams (slots 2 and 3, `k_no_edge_mm`); a
///     cap triangle's edge from corner 1 to corner 2 is a crease (slot 0), its other two edges
///     are not (slots 1-3, `k_no_edge_mm`). For a k_solid region's fan that edge is the loop's
///     boundary edge and the others are fan spokes; for a k_void k_z_span region's floor and
///     ceiling (whose corners are any three points of the cap, see CapTriangle) edge 1-2 may
///     equally be a grid cell edge, a terrain diagonal or a cut along a level line, and is still
///     drawn as a crease.
///   A region whose loop is unresolvable contributes no geometry and no batch; a styled region
///   whose loop resolves but whose every segment is degenerate keeps its batch with
///   `index_count` 0. Batches are contiguous and cover every index. No styled region -> an
///   empty mesh (no vertices, indices or batches). A k_layer_gap region on a bounded pair's ceiling
///   layer contributes only the wall segments where the pair's slab ends (emitRegionFaces with the
///   pair's clips). Pure.
///   Winding as buildRegionWallMesh: counter-clockwise seen from the stored normal's side, the
///   side open to air; StructureRenderer draws these triangles with the other side culled.
[[nodiscard]] StructureMesh buildStyledRegionWallMesh(GameMap const& map,
                                                      double arc_length_mm = 300.0);

}  // namespace unbound::render3d
