/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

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
// with a Region::style is built instead by buildStyledRegionWallMesh
// (styled_region_wall_mesh.hpp), in the StructureVertex layout, and drawn by the structure pass in
// that style.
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
// segment's own normal, matching terrain_mesh's coincident-layer convention;
// a polygon's segment takes its edge's normal, a circle's or wall shape's the
// mean of its two vertices' normals).
// Each quad vertex uses ITS OWN loop vertex's resolved z (never a value shared
// across the segment's two endpoints) -- a wall over undulating terrain
// follows it exactly instead of cutting a flat chord that gaps below the low
// end or clips into rock at the high one.
//
// A k_solid region's own top and/or bottom gets a cap from the loop wherever
// that face is floating rather than coinciding with a real layer surface
// terrain_mesh already draws -- a k_layer_gap solid needs neither (both ends
// ARE layer surfaces); a k_layer_offset solid needs a top always, a bottom
// only when z_min_mm != 0; a k_z_span solid needs both. The cap is a fan over
// the loop's centroid where that centroid sees every segment (any convex
// footprint), else the loop ear-clipped (a concave polygon).
//
// A k_void k_z_span region (a cut into the terrain) contributes the walls of the rock standing
// outside its loop within its span, its floor where it opens solid ground (facing up) and its
// ceiling where it opens rock above it (facing down); see emitRegionFaces.

namespace unbound::render3d {

/// \brief A standalone vertical-wall mesh: vertex/index buffers in the shared TerrainVertex
///   layout, triangle-list indices (3 per triangle).
struct RegionWallMesh {
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;  // triangle list, 3 indices per triangle
};

/// \brief Builds the combined wall mesh for every region in `map.regions`, tessellated at
///   `arc_length_mm` (see regionBoundaryLoop).
/// \detail A region whose loop is unresolvable (an unresolvable span somewhere on its boundary)
///   contributes no geometry. Regions with a `style` are drawn by buildStyledRegionWallMesh
///   (styled_region_wall_mesh.hpp) instead and contribute nothing here. Returns an empty mesh when
///   there are no unstyled regions. A k_layer_gap region on a bounded pair's ceiling layer
///   contributes only the wall segments where the pair's slab ends (emitRegionFaces with the pair's
///   clips). A k_void k_z_span region contributes the walls, floor and ceiling of emitRegionFaces:
///   walls only where rock stands outside its loop within its span, the floor facing up and the
///   ceiling facing down.
///   Winding: every triangle with area is counter-clockwise seen from the side its vertices'
///   stored normal points to, and that side is the one open to air: a k_void region's walls face
///   its interior, a k_solid region's walls face outward, a top cap faces up, a bottom cap down.
///   This holds for a polygon region authored in either orientation. The renderers draw region
///   walls and caps with the other side culled, so a triangle wound against its normal is not
///   seen. A concave polygon region is no exception: its caps cover exactly its footprint.
/// \todo ISSUE 26-12-01-11 Region walls missing where void z_span loops overlap
[[nodiscard]] RegionWallMesh buildRegionWallMesh(GameMap const& map, double arc_length_mm = 300.0);

}  // namespace unbound::render3d
