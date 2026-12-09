/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <vector>

#include "src/unbound/render/layer_clip.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

// Pure face emitter shared by the unstyled and styled region wall builders: turns one region's
// plan-view boundary loop (world/volume_sample.hpp's regionBoundaryLoop) into wall quads and cap
// triangles, independent of any vertex layout. No SDL, no ImGui, no I/O.

namespace unbound::render3d {

/// \brief One wall quad of a region: corners 0 and 1 on the bottom rim, 2 and 3 on the top rim,
///   wound CCW seen from the visible face; corners 0 and 3 share one loop vertex, 1 and 2 the
///   other.
/// \detail `along_mm` is each corner's loop vertex's distance along the loop from its first
///   vertex. `nx`/`ny` is the flat segment normal (z is 0).
struct WallQuad {
    std::array<std::array<float, 3>, 4> position{};
    std::array<double, 4> along_mm{};
    float nx = 0.0f;
    float ny = 0.0f;
};

/// \brief One cap triangle, wound CCW seen from the cap's normal (0, 0, nz).
/// \detail For a k_solid region's cap fanned from the loop's vertex centroid, corner 0 is that
///   centroid and 1-2 the boundary edge; for an ear-clipped cap all three corners are loop
///   vertices (see emitRegionFaces). For a k_void k_z_span region's floor or ceiling the corners
///   are any three points of the cap.
struct CapTriangle {
    std::array<std::array<float, 3>, 3> position{};
    float nz = 1.0f;
};

/// \brief The faces of one region in emission order.
struct RegionFaces {
    std::vector<WallQuad> quads;
    std::vector<CapTriangle> triangles;
};

/// \brief Every face of one region's walls and caps: one WallQuad per loop segment that has
///   height at one endpoint or both (with `pair_clips`, only those where the pair's slab ends),
///   then the top cap's triangles, then the bottom cap's (each only where the region needs that
///   cap). A k_void k_z_span region emits the walls of the rock outside it and the floor and
///   ceiling it opens instead (see below).
/// \param pair_clips Null, or the clips of layer `region.base_layer` (buildLayerClips at the arc
///   length `loop` was built with) for a k_layer_gap region whose base layer is the ceiling of a
///   bounded pair.
/// \pre `loop` is a closed boundary loop from regionBoundaryLoop with at least 4 vertices (last
///   vertex == first). For a k_void k_z_span region: `region` is an element of `map.regions`,
///   `buildRegionIndex` has run, and `loop` is `regionBoundaryLoop(map, region, arc)`.
/// \detail A segment whose both endpoints have a zero span (top <= bottom) emits nothing. A
///   segment with exactly one zero-span endpoint emits a quad whose two corners at that endpoint
///   coincide (corners 0 and 3, or corners 1 and 2), i.e. a triangle. Each corner's z is its own
///   loop vertex's z_bottom_mm or z_top_mm. A k_void region's walls face inward, a k_solid region's
///   outward. Caps exist only for k_solid regions: k_layer_gap none; k_layer_offset a top always
///   and a bottom when z_min_mm is not 0; k_z_span both. A cap whose centre height (at the
///   loop's vertex centroid) is unresolvable is omitted. Each loop vertex appears in a cap at its
///   own z_top_mm (top) or z_bottom_mm (bottom). When every triangle (centroid, loop[i],
///   loop[i + 1]) is counter-clockwise in plan view (or has two coinciding loop vertices), the cap
///   is that fan, its centroid at the cap's height there, one triangle per loop segment;
///   otherwise (a polygon with a reflex corner) the cap is the loop ear-clipped: n - 2 triangles
///   of loop vertices only, counter-clockwise in plan, covering exactly the polygon. A top cap's
///   triangles wind counter-clockwise seen from above, a bottom cap's seen from below.
///   A k_polygon region's wall quad carries the normal of its own loop segment (the outgoing edge
///   normal of the segment's first loop vertex); a k_circle or k_wall region's carries the mean of
///   its two loop vertices' normals.
///   With `pair_clips`, each segment with height is first split at every point where it crosses
///   a loop segment of `pair_clips` (another loop of the pair: a shaft or another footprint;
///   crossings within 1e-6 mm of the segment's ends do not split). Each piece emits a quad only
///   when exactly one of the two plan points 1 mm either side of the piece's midpoint, along its
///   perpendicular, lies in the pair's drawn area (`drawnAt(*pair_clips, true, ...)`): the wall
///   is drawn where the pair's slab ends at it, and not where the slab is absent on both sides
///   (a shaft's wall outside every footprint, a footprint's border across a shaft) or present on
///   both (a footprint's border inside another footprint). A kept piece's corners at a split
///   point have the plan position, rim heights and `along_mm` interpolated linearly between the
///   segment's two loop vertices; corners at the segment's ends are the loop vertices' own. A
///   piece with no height at either end, or shorter than 1e-6 mm, emits nothing, and a slab
///   sliver thinner than 1 mm between two loops is unspecified. Pieces of one segment are
///   emitted in order from its first loop vertex to its second. Without `pair_clips` every
///   segment with height emits.
///   A k_void k_z_span region (zlo, zhi as its smaller and larger z) emits instead:
///   - Walls. For each loop segment a -> b longer than 1e-6 mm, the rock outside it is the column
///     at the segment's midpoint composed without this region (`solidIntervalsWithout`, the column
///     nearestBoundaries judges an open void's wall by). Each of its solid intervals is taken with
///     these heights at a and at b: a bound whose face is a layer has `layerSurfaceAt` of that
///     layer at the vertex; a bound whose face is a region has the probed height at both; a
///     missing bound is unbounded. Each height is clamped to [zlo, zhi], a top below its bottom
///     raised to it. An interval whose clamped top exceeds its clamped bottom by more than 1e-6 mm
///     at a or at b emits one WallQuad with those four heights (two coinciding corners at an end
///     where it does not), wound and facing as a k_void wall. Intervals are emitted bottom to top,
///     segments in loop order. So a wall stands exactly where rock stands outside the loop within
///     the span: none in open air, its top at the terrain's height at each rim vertex, and the
///     faces do not depend on zhi while zhi lies above every layer on the loop.
///   - Caps, after all walls: floor triangles at z == zlo with nz == +1, then ceiling triangles
///     at z == zhi with nz == -1. Per grid cell of layer 0 the polygon's bounds overlap, the part
///     of the cell inside the polygon is split by the terrain diagonal of every layer with layer
///     0's grid size and by the line on each of that layer's two triangles where its height is
///     zlo (floor pass) or zhi (ceiling pass). A piece with plan twice-area above
///     `k_min_clip_area2_mm2` is emitted, fanned from its first vertex, when `solidIntervals` at
///     its vertex average has an `upper` bound (floor) or a `lower` bound (ceiling) whose face is
///     this region. So the floor covers the polygon where the column below zlo is solid and this
///     region opened it, and nothing where the terrain already lay at or below zlo; total floor
///     area equals that part of the polygon's area within 1 mm^2 per piece.
///     A boundary of another region crossing the polygon is not a split line: a piece it crosses
///     is decided whole at its vertex average.
///   `pair_clips` is ignored for such a region. Pure.
/// \pre Every layer height of `map` is finite (MapLayer).
[[nodiscard]] RegionFaces emitRegionFaces(GameMap const& map, Region const& region,
                                          std::vector<BoundaryLoopVertex> const& loop,
                                          std::vector<LayerClip> const* pair_clips = nullptr);

}  // namespace unbound::render3d
