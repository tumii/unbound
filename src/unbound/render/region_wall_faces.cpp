#include "src/unbound/render/region_wall_faces.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

namespace {

/// \brief Distance in millimetres from a wall segment's midpoint, along its perpendicular, of the
///   two plan points that decide whether a bounded pair's slab ends at the segment.
constexpr double k_wall_side_probe_mm = 1.0;

/// \brief Length in millimetres below which a segment has no usable perpendicular.
constexpr double k_min_side_segment_mm = 1e-6;

/// \brief Whether the slab of the bounded pair with `pair_clips` is drawn on exactly one side of
///   plan segment (`ax`, `ay`)->(`bx`, `by`) (drawnAt 1 mm either side of its midpoint); false for
///   a segment shorter than k_min_side_segment_mm.
bool slabEndsAt(std::vector<LayerClip> const& pair_clips, double ax, double ay, double bx,
                double by) {
    double const dx = bx - ax;
    double const dy = by - ay;
    double const len = std::hypot(dx, dy);
    if (len < k_min_side_segment_mm) return false;
    double const mx = ax + dx * 0.5;
    double const my = ay + dy * 0.5;
    double const nx = -dy / len * k_wall_side_probe_mm;
    double const ny = dx / len * k_wall_side_probe_mm;
    return drawnAt(pair_clips, true, mx - nx, my - ny) !=
           drawnAt(pair_clips, true, mx + nx, my + ny);
}

/// \brief The sorted parameters `t` in (0, 1) along plan segment (`ax`, `ay`)->(`bx`, `by`) where
///   it crosses a loop segment of `pair_clips`, framed by 0 and 1.
/// \detail A crossing counts when the two segments are not parallel, it lies on the other
///   segment (its parameter there in [0, 1]), and it is farther than k_min_side_segment_mm from
///   both ends of `a`->`b`; so the loop's own segments, which meet `a`->`b` only at its ends, add
///   nothing.
std::vector<double> crossingParams(std::vector<LayerClip> const& pair_clips, double ax, double ay,
                                   double bx, double by) {
    std::vector<double> ts{0.0, 1.0};
    double const dx = bx - ax;
    double const dy = by - ay;
    double const len = std::hypot(dx, dy);
    if (len < k_min_side_segment_mm) return ts;
    double const t_margin = k_min_side_segment_mm / len;
    for (LayerClip const& clip : pair_clips) {
        if (clip.span) continue;
        if (clip.max_x < std::min(ax, bx) || clip.min_x > std::max(ax, bx) ||
            clip.max_y < std::min(ay, by) || clip.min_y > std::max(ay, by)) {
            continue;
        }
        for (std::size_t k = 0; k + 1 < clip.loop.size(); ++k) {
            XY const c = loopXY(clip, k);
            XY const d = loopXY(clip, k + 1);
            double const ex = d.x - c.x;
            double const ey = d.y - c.y;
            double const denom = dx * ey - dy * ex;
            if (denom == 0.0) continue;
            double const t = ((c.x - ax) * ey - (c.y - ay) * ex) / denom;
            double const u = ((c.x - ax) * dy - (c.y - ay) * dx) / denom;
            if (u < 0.0 || u > 1.0 || t <= t_margin || t >= 1.0 - t_margin) continue;
            ts.push_back(t);
        }
    }
    std::sort(ts.begin(), ts.end());
    return ts;
}

// The visible-face normal for a segment: the loop's own shape-outward normal,
// flipped inward for a k_void region (rock outside, wall faces the interior)
// and left as-is for a k_solid region (rock is the footprint, wall faces out).
void visibleNormal(Region const& region, double shape_nx, double shape_ny, float* out_x,
                   float* out_y) {
    double const sign = region.sign == RegionSign::k_solid ? 1.0 : -1.0;
    *out_x = static_cast<float>(sign * shape_nx);
    *out_y = static_cast<float>(sign * shape_ny);
}

// The height of a k_solid region's own flat/terrain-following cap face (top
// or bottom) at an INTERIOR point (x_mm, y_mm) -- what a cap's fan needs
// beyond the centroid, since regionBoundaryLoop only resolves the span AT
// BOUNDARY vertices. k_layer_gap needs no cap at all (both ends ARE a real
// layer's own surface, already meshed by terrain_mesh) so this only answers
// for k_layer_offset/k_z_span; nullopt there means an out-of-range layer or a
// non-finite height, same as resolveRegionSpan's own invalidity.
//
// This recomputes the vertical-OFFSET arithmetic only (Region's own public
// z_min_mm/z_max_mm/base_layer plus the exported layerSurfaceAt) -- never the
// shape's plan-view boundary curve, which stays exclusively
// world/volume_sample.cpp's (see that file's header: a second implementation
// of the curve is what the region rework deleted).
std::optional<double> capHeightMm(GameMap const& map, Region const& region, double x_mm,
                                  double y_mm, bool top) {
    switch (region.extent) {
        case RegionExtent::k_layer_gap:
            return std::nullopt;
        case RegionExtent::k_layer_offset: {
            if (region.base_layer >= map.layers.size()) return std::nullopt;
            LayerSurface const s = layerSurfaceAt(map, region.base_layer, x_mm * mm, y_mm * mm);
            double const h = s.height_mm.numerical_value_in(mm);
            if (!std::isfinite(h)) return std::nullopt;
            return h + (top ? region.z_max_mm : region.z_min_mm);
        }
        case RegionExtent::k_z_span:
            return top ? region.z_max_mm : region.z_min_mm;
    }
    return std::nullopt;
}

// Whether closing the volume needs a cap on this face at all: a k_layer_gap
// solid's top/bottom already ARE real layer surfaces (terrain_mesh draws
// them); a k_layer_offset bottom resting exactly on its base layer
// (z_min_mm == 0, the ordinary "rises from the floor" case) needs none
// either. Every other solid face is floating and must be closed.
bool needsCap(Region const& region, bool top) {
    if (region.sign != RegionSign::k_solid) return false;
    switch (region.extent) {
        case RegionExtent::k_layer_gap:
            return false;
        case RegionExtent::k_layer_offset:
            return top || region.z_min_mm != 0.0;
        case RegionExtent::k_z_span:
            return true;
    }
    return false;
}

/// \brief The loop vertex p in plan view at height z, as a float world position (mm).
std::array<float, 3> loopPoint(BoundaryLoopVertex const& p, double z) {
    return {static_cast<float>(p.x_mm.numerical_value_in(mm)),
            static_cast<float>(p.y_mm.numerical_value_in(mm)), static_cast<float>(z)};
}

/// \brief One end of a wall piece: plan position, rim heights and distance along the loop.
struct PieceEnd {
    double x = 0.0;
    double y = 0.0;
    double bottom = 0.0;
    double top = 0.0;
    double along = 0.0;
};

/// \brief Corner position of `e` at height `z`.
std::array<float, 3> piecePoint(PieceEnd const& e, double z) {
    return {static_cast<float>(e.x), static_cast<float>(e.y), static_cast<float>(z)};
}

// Fan-triangulates `loop` (already CCW in plan view, regionBoundaryLoop's own
// contract) from its centroid into a horizontal cap at `top`'s resolved
// height, sharing the loop's own vertices (and hence its exact z) with the
// side wall so the cap meets it without a seam. Valid for any convex
// footprint (circle, wall/capsule) -- a concave polygon's fan could wind
// wrong on its reflex corners, the same known gap as polygon clipping
// end-to-end (ISSUE 26-08-03-00).
void emitCap(GameMap const& map, Region const& region, std::vector<BoundaryLoopVertex> const& loop,
             bool top, std::vector<CapTriangle>& out) {
    std::size_t const n = loop.size() - 1;
    if (n < 3) return;

    double cx = 0.0, cy = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        cx += loop[i].x_mm.numerical_value_in(mm);
        cy += loop[i].y_mm.numerical_value_in(mm);
    }
    cx /= static_cast<double>(n);
    cy /= static_cast<double>(n);
    std::optional<double> const center_z = capHeightMm(map, region, cx, cy, top);
    if (!center_z.has_value()) return;

    auto const boundary_point = [&](BoundaryLoopVertex const& p) {
        return loopPoint(p, (top ? p.z_top_mm : p.z_bottom_mm).numerical_value_in(mm));
    };
    std::array<float, 3> const center = {static_cast<float>(cx), static_cast<float>(cy),
                                         static_cast<float>(*center_z)};

    for (std::size_t i = 0; i < n; ++i) {
        std::array<float, 3> const v0 = boundary_point(loop[i]);
        std::array<float, 3> const v1 = boundary_point(loop[(i + 1) % n]);
        // CCW winding for the top cap follows the loop's own CCW order
        // directly; the bottom cap (visible from -z) reverses it.
        CapTriangle t;
        t.nz = top ? 1.0f : -1.0f;
        t.position = top ? std::array{center, v0, v1} : std::array{center, v1, v0};
        out.push_back(t);
    }
}

// Every face of one region's walls and caps, in emission order: one WallQuad per loop segment
// with height at one endpoint or both, then the top cap's triangles, then the bottom cap's (each
// when needsCap).
// `loop` is closed (last vertex == first), so it has loop.size() - 1 unique vertices.
}  // namespace

RegionFaces emitRegionFaces(GameMap const& map, Region const& region,
                            std::vector<BoundaryLoopVertex> const& loop,
                            std::vector<LayerClip> const* pair_clips) {
    RegionFaces faces;
    std::size_t const n = loop.size() - 1;
    std::vector<double> along(n + 1, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        double const dx = (loop[i + 1].x_mm - loop[i].x_mm).numerical_value_in(mm);
        double const dy = (loop[i + 1].y_mm - loop[i].y_mm).numerical_value_in(mm);
        along[i + 1] = along[i] + std::hypot(dx, dy);
    }
    for (std::size_t i = 0; i < n; ++i) {
        BoundaryLoopVertex const& a = loop[i];
        BoundaryLoopVertex const& b = loop[(i + 1) % n];
        double const a_bottom = a.z_bottom_mm.numerical_value_in(mm);
        double const a_top = a.z_top_mm.numerical_value_in(mm);
        double const b_bottom = b.z_bottom_mm.numerical_value_in(mm);
        double const b_top = b.z_top_mm.numerical_value_in(mm);
        // Each loop vertex's span was resolved AT THAT EXACT point (see
        // regionBoundaryLoop) -- every quad vertex uses ITS OWN endpoint's
        // z, never a value shared/flattened across the segment, so a wall
        // over undulating terrain follows it instead of cutting a flat
        // chord that gaps below the low end or clips above the high one.
        if (!(a_top > a_bottom) && !(b_top > b_bottom)) continue;  // no height at either endpoint

        // Flat-shaded: both vertices of this quad share one segment normal
        // (the average of the two loop vertices' shape normals, which agree
        // exactly for a circle/wall's own tessellation and differ only at a
        // polygon's authored corners).
        WallQuad q;
        visibleNormal(region, (a.normal_x + b.normal_x) * 0.5, (a.normal_y + b.normal_y) * 0.5,
                      &q.nx, &q.ny);

        // Wound CCW seen from +normal (matches terrain_mesh's wall quad
        // convention). The stored normal flips with Region::sign, so the
        // vertex traversal direction (a->b vs b->a) must flip with it too,
        // or the winding-based front face would disagree with the normal
        // the shading uses.
        if (pair_clips == nullptr) {
            if (region.sign == RegionSign::k_solid) {
                q.position = {loopPoint(a, a_bottom), loopPoint(b, b_bottom), loopPoint(b, b_top),
                              loopPoint(a, a_top)};
                q.along_mm = {along[i], along[i + 1], along[i + 1], along[i]};
            } else {
                q.position = {loopPoint(b, b_bottom), loopPoint(a, a_bottom), loopPoint(a, a_top),
                              loopPoint(b, b_top)};
                q.along_mm = {along[i + 1], along[i], along[i], along[i + 1]};
            }
            faces.quads.push_back(q);
            continue;
        }

        // A bounded pair's wall: split at every crossing with another loop of the pair, keep
        // each piece where the slab ends, heights linear along the segment.
        PieceEnd const pa{a.x_mm.numerical_value_in(mm), a.y_mm.numerical_value_in(mm), a_bottom,
                          a_top, along[i]};
        PieceEnd const pb{b.x_mm.numerical_value_in(mm), b.y_mm.numerical_value_in(mm), b_bottom,
                          b_top, along[i + 1]};
        auto const at = [&](double t) {
            if (t <= 0.0) return pa;
            if (t >= 1.0) return pb;
            return PieceEnd{pa.x + (pb.x - pa.x) * t, pa.y + (pb.y - pa.y) * t,
                            pa.bottom + (pb.bottom - pa.bottom) * t, pa.top + (pb.top - pa.top) * t,
                            pa.along + (pb.along - pa.along) * t};
        };
        std::vector<double> const ts = crossingParams(*pair_clips, pa.x, pa.y, pb.x, pb.y);
        for (std::size_t k = 0; k + 1 < ts.size(); ++k) {
            PieceEnd const e0 = at(ts[k]);
            PieceEnd const e1 = at(ts[k + 1]);
            if (!slabEndsAt(*pair_clips, e0.x, e0.y, e1.x, e1.y)) continue;
            if (!(e0.top > e0.bottom) && !(e1.top > e1.bottom)) continue;
            if (region.sign == RegionSign::k_solid) {
                q.position = {piecePoint(e0, e0.bottom), piecePoint(e1, e1.bottom),
                              piecePoint(e1, e1.top), piecePoint(e0, e0.top)};
                q.along_mm = {e0.along, e1.along, e1.along, e0.along};
            } else {
                q.position = {piecePoint(e1, e1.bottom), piecePoint(e0, e0.bottom),
                              piecePoint(e0, e0.top), piecePoint(e1, e1.top)};
                q.along_mm = {e1.along, e0.along, e0.along, e1.along};
            }
            faces.quads.push_back(q);
        }
    }

    if (needsCap(region, true)) emitCap(map, region, loop, true, faces.triangles);
    if (needsCap(region, false)) emitCap(map, region, loop, false, faces.triangles);
    return faces;
}

}  // namespace unbound::render3d
