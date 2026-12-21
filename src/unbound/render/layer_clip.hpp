/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

// Plan-view clip polygons of the layers a shaft, a bounded pair's footprint or a void z-span region
// cuts, and the convex plan pieces they are cut with, shared by the terrain mesh and the region
// wall builders. Pure; no SDL, no I/O.

namespace unbound::render3d {

/// \brief One region clipping one layer: its closed boundary loop and that loop's axis-aligned plan
///   bounds. A shaft (void, layer_gap) carves a hole in both slab faces it connects; a bounded
///   pair's footprint (`keep`) marks where the pair's two layers are drawn at all; a solid
///   layer_gap refill (`refill`) gives back what earlier shafts carved; a void z-span region
///   (`span`) cuts a layer only where its surface lies inside the region's z span.
struct LayerClip {
    Region const* region = nullptr;
    /// \brief The closed boundary loop (front == back); buildLayerClips stores only loops of at
    ///   least 4 vertices.
    std::vector<BoundaryLoopVertex> loop;
    double min_x = 0.0;
    double max_x = 0.0;
    double min_y = 0.0;
    double max_y = 0.0;
    bool keep = false;
    /// \brief A k_void k_z_span region: cuts the layer only where its surface lies strictly
    ///   inside the region's z span. Never set together with `keep`.
    bool span = false;
    /// \brief A solid layer_gap refill: gives back, inside its loop, the drawn area that shafts
    ///   listed before it in the same layer's clips took away. Never set together with `keep` or
    ///   `span`.
    bool refill = false;
};

/// \brief Plan twice-area in mm^2 at or below which a clipped terrain piece, terrain triangle or
///   cap piece is not drawn.
inline constexpr double k_min_clip_area2_mm2 = 1.0;

/// \brief A plan point in world millimetres.
struct XY {
    double x = 0.0;
    double y = 0.0;
};

/// \brief Geometric tolerance in millimetres of the plan clip: double rounding noise at map scale.
inline constexpr double k_clip_eps_mm = 1e-6;

/// \brief A convex plan polygon, counter-clockwise: a part of a terrain triangle or of a grid cell.
using Piece = std::vector<XY>;

/// \brief Twice the signed plan area of triangle (`a`, `b`, `p`): positive when `p` lies left of
///   the directed line `a`->`b`.
[[nodiscard]] double cross2d(XY a, XY b, XY p);

/// \brief Twice the signed plan area of `piece` (shoelace), positive for counter-clockwise.
[[nodiscard]] double pieceArea2(Piece const& piece);

/// \brief Whether segment `a`->`b` runs through the interior of the convex CCW `piece`.
/// \detail True when the part of the segment inside the piece is longer than k_clip_eps_mm and its
///   midpoint lies more than k_clip_eps_mm inside every edge of the piece. A segment that only
///   touches the piece, runs along one of its edges, or ends at its boundary is false. Edges
///   shorter than k_clip_eps_mm are ignored.
[[nodiscard]] bool segmentCrossesInterior(Piece const& piece, XY a, XY b);

/// \brief Splits the convex CCW `piece` by the infinite line through `a` and `b`, appending the
///   parts to `*out`.
/// \detail A vertex within k_clip_eps_mm of the line goes to both parts; an edge crossing the line
///   adds its intersection point to both. When no vertex lies more than k_clip_eps_mm on one of
///   the two sides, `piece` is appended unchanged. A part with fewer than 3 vertices is dropped.
///   Both parts stay convex and counter-clockwise.
/// \pre `a` and `b` are at least k_clip_eps_mm apart.
void splitPiece(Piece const& piece, XY a, XY b, std::vector<Piece>* out);

/// \brief The vertex average of `piece`.
/// \pre `piece` is not empty.
[[nodiscard]] XY pieceCenter(Piece const& piece);

/// \brief Splits every piece of `*pieces` by the line on which the plane of the triangle with
///   plan corners `tp` and heights `tz` has height `z_mm`.
/// \detail The line is given by the points of the triangle's boundary at that height (a corner at
///   it, or a point on an edge whose ends lie on opposite sides). Fewer than two such points at
///   least k_clip_eps_mm apart (the triangle does not reach that height, touches it at one corner
///   only, or is level) split nothing.
void splitAtHeight(std::array<XY, 3> const& tp, std::array<double, 3> const& tz, double z_mm,
                   std::vector<Piece>* pieces);

/// \brief The clips of every layer of `map`, indexed by layer.
/// \detail A region clips layers `base_layer` and `base_layer + 1` when it is a shaft (k_void and
///   k_layer_gap) or a bounded pair's footprint (isBoundedPairFootprint, which sets `keep`),
///   `base_layer + 1` is a layer, and `regionBoundaryLoop(map, region, arc_length_mm)`
///   is not empty. A k_solid k_layer_gap region that is not a bounded pair's footprint and that
///   comes in `map.regions` after at least one k_void k_layer_gap region with the same
///   `base_layer` clips layers `base_layer` and `base_layer + 1` with `refill == true` when
///   `base_layer + 1` is a layer and its loop has at least 4 vertices; a solid layer_gap region
///   before every void one on its base, or on a base no void layer_gap region has, gives no clip.
///   Every other region clips nothing in this way. Such clips never have `span`. Shaft, footprint
///   and refill clips of a layer keep `map.regions` order. In addition every k_void k_z_span
///   region whose `regionBoundaryLoop(map, region, arc_length_mm)` has at least 4 vertices gives
///   EVERY layer one clip with `span == true`, `keep == false` and `refill == false`, appended
///   after that layer's shaft, footprint and refill clips, in `map.regions` order. Pure.
[[nodiscard]] std::vector<std::vector<LayerClip>> buildLayerClips(GameMap const& map,
                                                                  double arc_length_mm);

/// \brief Plan position of loop vertex `i` of `clip`.
/// \pre `i < clip.loop.size()`.
[[nodiscard]] XY loopXY(LayerClip const& clip, std::size_t i);

/// \brief Whether plan point (`x`, `y`) lies inside the polygon of `clip`'s loop vertices.
/// \detail Even-odd crossing test over the loop's segments, after a reject by the loop's bounds.
///   A point on the polygon's edge may go either way.
[[nodiscard]] bool pointInLoop(LayerClip const& clip, double x, double y);

/// \brief Whether a layer with `clips` draws at plan point (`x`, `y`) (pointInLoop).
/// \detail Ignoring clips with `span == true`, walk `clips` in order: a shaft clip (neither `keep`
///   nor `refill`) containing the point cuts it, a refill clip containing it uncuts it, a keep
///   clip containing it marks it kept. The result is: not cut after the walk, and, for a
///   `bounded` layer, kept by at least one keep (footprint) clip. Without refill clips this is:
///   false inside any shaft polygon; otherwise true for an unbounded layer, and for a bounded one
///   true only inside at least one footprint polygon. Polygons are those of the loops' vertices;
///   a point on a polygon's edge may go either way.
/// \todo ISSUE 26-12-21-13 A shaft listed after a lower refill would cut that floor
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
