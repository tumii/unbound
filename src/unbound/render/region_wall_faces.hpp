#pragma once

#include <array>
#include <vector>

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
///   height at one endpoint or both, then the top cap's triangles, then the bottom cap's (each only
///   where the region needs that cap).
/// \pre `loop` is a closed boundary loop from regionBoundaryLoop with at least 4 vertices (last
///   vertex == first).
/// \detail A segment whose both endpoints have a zero span (top <= bottom) emits nothing. A
///   segment with exactly one zero-span endpoint emits a quad whose two corners at that endpoint
///   coincide (corners 0 and 3, or corners 1 and 2), i.e. a triangle. Each corner's z is its own
///   loop vertex's z_bottom_mm or z_top_mm. A k_void region's walls face inward, a k_solid region's
///   outward. Caps exist only for k_solid regions: k_layer_gap none; k_layer_offset a top always
///   and a bottom when z_min_mm is not 0; k_z_span both. A cap whose centre height is unresolvable
///   is omitted. Pure.
/// \todo ISSUE 26-10-11-13 Polygon region walls shaded with the next edge's normal
/// \todo ISSUE 26-11-10-04 Bounded layer pair: region walls outside or inside its footprints still
/// drawn
[[nodiscard]] RegionFaces emitRegionFaces(GameMap const& map, Region const& region,
                                          std::vector<BoundaryLoopVertex> const& loop);

}  // namespace unbound::render3d
