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

/// \brief One cap fan triangle: corner 0 the loop's centroid, 1-2 the boundary edge, wound CCW
///   seen from the cap's normal (0, 0, nz).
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
///   cap).
/// \param pair_clips Null, or the clips of layer `region.base_layer` (buildLayerClips at the arc
///   length `loop` was built with) for a k_layer_gap region whose base layer is the ceiling of a
///   bounded pair.
/// \pre `loop` is a closed boundary loop from regionBoundaryLoop with at least 4 vertices (last
///   vertex == first).
/// \detail A segment whose both endpoints have a zero span (top <= bottom) emits nothing. A
///   segment with exactly one zero-span endpoint emits a quad whose two corners at that endpoint
///   coincide (corners 0 and 3, or corners 1 and 2), i.e. a triangle. Each corner's z is its own
///   loop vertex's z_bottom_mm or z_top_mm. A k_void region's walls face inward, a k_solid region's
///   outward. Caps exist only for k_solid regions: k_layer_gap none; k_layer_offset a top always
///   and a bottom when z_min_mm is not 0; k_z_span both. A cap whose centre height is unresolvable
///   is omitted.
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
///   segment with height emits. Pure.
/// \todo ISSUE 26-10-11-13 Polygon region walls shaded with the next edge's normal
[[nodiscard]] RegionFaces emitRegionFaces(GameMap const& map, Region const& region,
                                          std::vector<BoundaryLoopVertex> const& loop,
                                          std::vector<LayerClip> const* pair_clips = nullptr);

}  // namespace unbound::render3d
