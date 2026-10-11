#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/map_data.hpp"

// Pure region wall mesh builder for the 3D render path.
//
// Self-contained geometry kernel (no SDL, no ImGui, no mp-units, no I/O): every
// vertical face in the game is the extrusion of a region's own plan-view
// boundary loop (world/volume_sample.hpp's regionBoundaryLoop) between the
// interpolated heights of the two faces it connects -- exact at any curvature,
// because it is literally the same analytic curve the sim's solidIntervals/
// nearestBoundaries consume, tessellated once and shared with
// terrain_mesh.cpp's region surface clip. Output is in the same TerrainVertex
// layout terrain meshes use, so it uploads through the terrain pass. A region
// with a Region::style is built instead by buildStyledRegionWallMesh, in the
// StructureVertex layout, and drawn by the structure pass in that style.
//
// Orientation follows Region::sign: a k_void region (a shaft) has its rock
// OUTSIDE the footprint, so the visible face points INWARD (toward the loop's
// own interior); a k_solid region (a divider) has its rock AS the footprint,
// so the visible face points OUTWARD. Getting this backwards culls the wall
// from the side the player is actually on (see BoundaryLoopVertex's own normal
// convention: shape-outward).
//
// Winding is CCW as seen from the visible face's normal, one quad per
// consecutive loop segment (flat-shaded: all 4 vertices of a quad carry that
// segment's own normal, matching terrain_mesh's coincident-layer convention).
// Each quad vertex uses ITS OWN loop vertex's resolved z (never a value shared
// across the segment's two endpoints) -- a wall over undulating terrain
// follows it exactly instead of cutting a flat chord that gaps below the low
// end or clips into rock at the high one.
//
// A k_solid region's own top and/or bottom gets a fan-triangulated cap from
// the loop (over its centroid) wherever that face is floating rather than
// coinciding with a real layer surface terrain_mesh already draws -- a
// k_layer_gap solid needs neither (both ends ARE layer surfaces); a
// k_layer_offset solid needs a top always, a bottom only when z_min_mm != 0;
// a k_z_span solid needs both. Valid for any convex footprint (circle,
// wall/capsule); a concave polygon's fan could wind wrong on a reflex corner,
// the same known gap as polygon clipping end-to-end (ISSUE 26-08-03-00).

namespace unbound::render3d {

/// \brief A standalone vertical-wall mesh: vertex/index buffers in the shared TerrainVertex
///   layout, triangle-list indices (3 per triangle).
struct RegionWallMesh {
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;  // triangle list, 3 indices per triangle
};

/// \brief Builds the combined wall mesh for every region in `map.regions`, tessellated at
///   `arc_length_mm` (see regionBoundaryLoop).
/// \detail A region whose loop is unresolvable (a degenerate span somewhere on its boundary)
///   contributes no geometry. Regions with a `style` are drawn by buildStyledRegionWallMesh
///   instead and contribute nothing here. Returns an empty mesh when there are no unstyled
///   regions.
[[nodiscard]] RegionWallMesh buildRegionWallMesh(GameMap const& map, double arc_length_mm = 300.0);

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
///     cap triangle's boundary edge is a crease (slot 0), its fan spokes are not (slots 1-3,
///     `k_no_edge_mm`).
///   A region whose loop is unresolvable contributes no geometry and no batch; a styled region
///   whose loop resolves but whose every segment is degenerate keeps its batch with
///   `index_count` 0. Batches are contiguous and cover every index. No styled region -> an
///   empty mesh (no vertices, indices or batches). Pure.
[[nodiscard]] StructureMesh buildStyledRegionWallMesh(GameMap const& map,
                                                      double arc_length_mm = 300.0);

}  // namespace unbound::render3d
