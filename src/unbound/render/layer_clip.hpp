#pragma once

#include <cstddef>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

// Plan-view clip polygons of the layers a shaft, a bounded pair's footprint or a void z-span region
// cuts, shared by the terrain mesh and the region wall builders. Pure; no SDL, no I/O.

namespace unbound::render3d {

/// \brief One region clipping one layer: its closed boundary loop and that loop's axis-aligned plan
///   bounds. A shaft (void, layer_gap) carves a hole in both slab faces it connects; a bounded
///   pair's footprint (`keep`) marks where the pair's two layers are drawn at all; a void z-span
///   region (`span`) cuts a layer only where its surface lies inside the region's z span.
// ISSUE 26-11-09-10 Terrain clip: Doxygen and test leftovers
struct LayerClip {
    Region const* region = nullptr;
    std::vector<BoundaryLoopVertex> loop;  // closed (front == back); empty if unresolvable
    double min_x = 0.0;
    double max_x = 0.0;
    double min_y = 0.0;
    double max_y = 0.0;
    bool keep = false;
    /// \brief A k_void k_z_span region: cuts the layer only where its surface lies strictly
    ///   inside the region's z span. Never set together with `keep`.
    bool span = false;
};

/// \brief Plan twice-area in mm^2 at or below which a clipped terrain piece, terrain triangle or
///   cap piece is not drawn.
inline constexpr double k_min_clip_area2_mm2 = 1.0;

/// \brief A plan point in world millimetres.
struct XY {
    double x = 0.0;
    double y = 0.0;
};

/// \brief The clips of every layer of `map`, indexed by layer.
/// \detail A region clips layers `base_layer` and `base_layer + 1` when it is a shaft (k_void and
///   k_layer_gap) or a bounded pair's footprint (isBoundedPairFootprint, which sets `keep`),
///   `base_layer + 1` is a layer, and `regionBoundaryLoop(map, region, arc_length_mm)`
///   is not empty; every other region clips nothing in this way. Such clips never have `span`.
///   In addition every k_void k_z_span region whose `regionBoundaryLoop(map, region,
///   arc_length_mm)` has at least 4 vertices gives EVERY layer one clip with `span == true` and
///   `keep == false`, appended after that layer's shaft and footprint clips, in `map.regions`
///   order. Pure.
[[nodiscard]] std::vector<std::vector<LayerClip>> buildLayerClips(GameMap const& map,
                                                                  double arc_length_mm);

/// \brief Plan position of loop vertex `i` of `clip`.
/// \pre `i < clip.loop.size()`.
[[nodiscard]] XY loopXY(LayerClip const& clip, std::size_t i);

/// \brief Whether plan point (`x`, `y`) lies inside the polygon of `clip`'s loop vertices.
/// \detail Even-odd crossing test over the loop's segments, after a reject by the loop's bounds.
///   A point on the polygon's edge may go either way.
[[nodiscard]] bool pointInLoop(LayerClip const& clip, double x, double y);

/// \brief Whether a layer with `clips` draws at plan point (`x`, `y`) (pointInLoop): false inside
///   any shaft polygon; otherwise true for an unbounded layer, and for a `bounded` one true only
///   inside at least one keep (footprint) polygon. Polygons are those of the loops'
///   vertices; a point on a polygon's edge may go either way. Clips with `span == true` are
///   ignored: the result is what it would be without them.
[[nodiscard]] bool drawnAt(std::vector<LayerClip> const& clips, bool bounded, double x, double y);

/// \brief Whether a layer with `clips` draws at plan point (`x`, `y`) where its surface has
///   height `z_mm`.
/// \detail `drawnAt(clips, bounded, x, y)`, and not inside (pointInLoop) any clip with
///   `span == true` whose region has min(z_min_mm, z_max_mm) < z_mm < max(z_min_mm, z_max_mm).
///   A height equal to either end of the span draws. A point on a polygon's edge may go either
///   way.
/// \pre Every clip's `region` points to a live Region.
[[nodiscard]] bool drawnAtHeight(std::vector<LayerClip> const& clips, bool bounded, double x,
                                 double y, double z_mm);

}  // namespace unbound::render3d
