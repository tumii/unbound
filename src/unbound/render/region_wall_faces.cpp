/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/region_wall_faces.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "src/unbound/world/region.hpp"
#include "src/unbound/world/terrain_square.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

namespace {

/// \brief Distance in millimetres from a wall segment's midpoint, along its perpendicular, of the
///   two plan points that decide whether a bounded pair's slab ends at the segment.
constexpr double k_wall_side_probe_mm = 1.0;

/// \brief Length in millimetres below which a segment has no usable perpendicular.
constexpr double k_min_side_segment_mm = 1e-6;

/// \brief Height in millimetres a void z-span wall must have at one end of its segment to be
///   emitted: rounding noise of a loop vertex placed where a layer crosses a span height.
constexpr double k_min_wall_height_mm = 1e-6;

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

/// \brief The shape-outward normal of the loop segment `a` -> `b` (before the sign flip of
///   visibleNormal).
/// \detail A polygon's loop vertex carries the normal of its outgoing edge, so the segment takes
///   `a`'s alone; a circle or wall shape takes the mean of both vertices' normals, which blends
///   smoothly around its tessellated curve.
std::array<double, 2> segmentShapeNormal(Region const& region, BoundaryLoopVertex const& a,
                                         BoundaryLoopVertex const& b) {
    if (region.shape == RegionShape::k_polygon) return {a.normal_x, a.normal_y};
    return {(a.normal_x + b.normal_x) * 0.5, (a.normal_y + b.normal_y) * 0.5};
}

// The height of a k_solid region's own flat/terrain-following cap face (top
// or bottom) at an INTERIOR point (x_mm, y_mm) -- what a cap's fan needs
// beyond the centroid, since regionBoundaryLoop only resolves the span AT
// BOUNDARY vertices. k_layer_gap needs no cap at all (both ends ARE a real
// layer's own surface, already meshed by terrain_mesh) so this only answers
// for k_layer_offset/k_z_span; nullopt there means an out-of-range layer.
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

/// \brief Twice the signed plan area of the triangle (a, b, c): positive when counter-clockwise.
double signedArea2(std::array<float, 3> const& a, std::array<float, 3> const& b,
                   std::array<float, 3> const& c) {
    return ((static_cast<double>(b[0]) - a[0]) * (static_cast<double>(c[1]) - a[1])) -
           ((static_cast<double>(b[1]) - a[1]) * (static_cast<double>(c[0]) - a[0]));
}

/// \brief Whether plan point `p` lies inside or on the triangle (a, b, c), which is
///   counter-clockwise.
bool inTriangleOrOnEdge(std::array<float, 3> const& p, std::array<float, 3> const& a,
                        std::array<float, 3> const& b, std::array<float, 3> const& c) {
    return signedArea2(a, b, p) >= 0.0 && signedArea2(b, c, p) >= 0.0 &&
           signedArea2(c, a, p) >= 0.0;
}

/// \brief Ear-clips the counter-clockwise plan polygon `points` into counter-clockwise index
///   triples.
/// \detail An ear is a strictly convex vertex whose triangle with its two neighbours holds no
///   other remaining vertex (inside or on an edge, plan positions equal to one of the three corners
///   excepted); the first ear in the remaining order is clipped each round. Collinear vertices
///   (resampled points on a straight side) are kept until a clip makes them convex. Should no ear
///   remain (a self-touching polygon), the rest is fanned from its first vertex.
std::vector<std::array<std::size_t, 3>> earClip(std::vector<std::array<float, 3>> const& points) {
    std::vector<std::size_t> remaining(points.size());
    for (std::size_t i = 0; i < remaining.size(); ++i) remaining[i] = i;
    std::vector<std::array<std::size_t, 3>> out;
    auto const same_plan = [&](std::size_t i, std::size_t j) {
        return points[i][0] == points[j][0] && points[i][1] == points[j][1];
    };
    while (remaining.size() > 3) {
        std::size_t const m = remaining.size();
        bool clipped = false;
        for (std::size_t k = 0; k < m && !clipped; ++k) {
            std::size_t const ia = remaining[(k + m - 1) % m];
            std::size_t const ib = remaining[k];
            std::size_t const ic = remaining[(k + 1) % m];
            if (signedArea2(points[ia], points[ib], points[ic]) <= 0.0) continue;
            bool const blocked = std::ranges::any_of(remaining, [&](std::size_t j) {
                if (same_plan(j, ia) || same_plan(j, ib) || same_plan(j, ic)) return false;
                return inTriangleOrOnEdge(points[j], points[ia], points[ib], points[ic]);
            });
            if (blocked) continue;
            out.push_back({ia, ib, ic});
            remaining.erase(remaining.begin() + static_cast<std::ptrdiff_t>(k));
            clipped = true;
        }
        if (!clipped) break;
    }
    for (std::size_t k = 1; k + 1 < remaining.size(); ++k) {
        out.push_back({remaining[0], remaining[k], remaining[k + 1]});
    }
    return out;
}

// Triangulates `loop` (already CCW in plan view, regionBoundaryLoop's own
// contract) into a horizontal cap at `top`'s resolved height, sharing the
// loop's own vertices (and hence their exact z) with the side wall so the cap
// meets it without a seam. When every triangle of the fan from the loop's
// vertex centroid is counter-clockwise in plan (any convex footprint: circle,
// wall/capsule, convex polygon), the cap is that fan, its centre at the cap's
// own height there; otherwise (a polygon with a reflex corner the centroid
// does not see) it is the loop ear-clipped, with no centre vertex.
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

    std::vector<std::array<float, 3>> boundary(n);
    for (std::size_t i = 0; i < n; ++i) {
        BoundaryLoopVertex const& p = loop[i];
        boundary[i] = loopPoint(p, (top ? p.z_top_mm : p.z_bottom_mm).numerical_value_in(mm));
    }
    std::array<float, 3> const center = {static_cast<float>(cx), static_cast<float>(cy),
                                         static_cast<float>(*center_z)};
    auto const push = [&](std::array<float, 3> const& a, std::array<float, 3> const& b,
                          std::array<float, 3> const& c) {
        CapTriangle t;
        t.nz = top ? 1.0f : -1.0f;
        t.position = top ? std::array{a, b, c} : std::array{a, c, b};
        out.push_back(t);
    };

    bool fan_ok = true;
    for (std::size_t i = 0; i < n && fan_ok; ++i) {
        std::array<float, 3> const& v0 = boundary[i];
        std::array<float, 3> const& v1 = boundary[(i + 1) % n];
        bool const degenerate_edge = v0[0] == v1[0] && v0[1] == v1[1];
        fan_ok = degenerate_edge || signedArea2(center, v0, v1) > 0.0;
    }
    if (fan_ok) {
        for (std::size_t i = 0; i < n; ++i) push(center, boundary[i], boundary[(i + 1) % n]);
        return;
    }
    for (std::array<std::size_t, 3> const& ear : earClip(boundary)) {
        push(boundary[ear[0]], boundary[ear[1]], boundary[ear[2]]);
    }
}

/// \brief Whether `region` is a k_void k_z_span region, whose faces are the rock outside its loop
///   and the floor and ceiling it opens (emitRegionFaces).
bool isVoidZSpan(Region const& region) {
    return region.sign == RegionSign::k_void && region.extent == RegionExtent::k_z_span;
}

/// \brief The heights at plan points `a` and `b` of one bound of a solid interval probed between
///   them: a layer face's `layerSurfaceAt` at each point, a region face's probed
///   height at both, `missing` at both for an absent bound.
std::array<double, 2> boundHeights(GameMap const& map, std::optional<IntervalBound> const& bound,
                                   double missing, XY a, XY b) {
    if (!bound.has_value()) return {missing, missing};
    double const probed = bound->height_mm.numerical_value_in(mm);
    if (bound->face.origin != FaceOrigin::k_layer) return {probed, probed};
    std::array<double, 2> out{};
    std::array<XY, 2> const at{a, b};
    for (std::size_t k = 0; k < 2; ++k) {
        out[k] = layerSurfaceAt(map, bound->face.index, at[k].x * mm, at[k].y * mm)
                     .height_mm.numerical_value_in(mm);
    }
    return out;
}

/// \brief Appends the walls of void z-span region `region_id` (span [`zlo`, `zhi`]) along closed
///   `loop` with distances `along`: per segment, one inward quad per solid interval of the column
///   composed without the region (solidIntervalsWithout) at the segment's midpoint, its bounds
///   taken at both ends (boundHeights) and clamped to the span, where the clamped interval has
///   height at one end or both.
void emitVoidSpanWalls(GameMap const& map, Region const& region, std::uint32_t region_id,
                       std::vector<BoundaryLoopVertex> const& loop,
                       std::vector<double> const& along, double zlo, double zhi,
                       std::vector<WallQuad>* out) {
    double const inf = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        BoundaryLoopVertex const& va = loop[i];
        BoundaryLoopVertex const& vb = loop[i + 1];
        XY const a{va.x_mm.numerical_value_in(mm), va.y_mm.numerical_value_in(mm)};
        XY const b{vb.x_mm.numerical_value_in(mm), vb.y_mm.numerical_value_in(mm)};
        if (std::hypot(b.x - a.x, b.y - a.y) <= k_min_side_segment_mm) continue;
        WallQuad q;
        std::array<double, 2> const shape_normal = segmentShapeNormal(region, va, vb);
        visibleNormal(region, shape_normal[0], shape_normal[1], &q.nx, &q.ny);
        q.along_mm = {along[i + 1], along[i], along[i], along[i + 1]};
        for (SolidInterval const& iv : solidIntervalsWithout(map, (a.x + b.x) * 0.5 * mm,
                                                             (a.y + b.y) * 0.5 * mm, region_id)) {
            std::array<double, 2> bottom = boundHeights(map, iv.lower, -inf, a, b);
            std::array<double, 2> top = boundHeights(map, iv.upper, inf, a, b);
            for (std::size_t k = 0; k < 2; ++k) {
                bottom[k] = std::clamp(bottom[k], zlo, zhi);
                top[k] = std::max(bottom[k], std::clamp(top[k], zlo, zhi));
            }
            if (!(top[0] - bottom[0] > k_min_wall_height_mm) &&
                !(top[1] - bottom[1] > k_min_wall_height_mm)) {
                continue;
            }
            q.position = {loopPoint(vb, bottom[1]), loopPoint(va, bottom[0]), loopPoint(va, top[0]),
                          loopPoint(vb, top[1])};
            out->push_back(q);
        }
    }
}

/// \brief The pieces of the polygon `poly` (a void z-span region's loop) within grid cell
///   (`ix`, `iy`) of layer 0, split by every same-grid layer's terrain diagonal there and by the
///   line on each of that layer's two triangles where its height is `z_mm`.
/// \detail The cell's square is split by every loop segment running through a piece's interior
///   (segmentCrossesInterior, splitPiece), and the pieces whose vertex average lies outside the
///   polygon (pointInLoop) are dropped. Every piece is convex and counter-clockwise.
std::vector<Piece> capPieces(GameMap const& map, LayerClip const& poly, std::uint32_t ix,
                             std::uint32_t iy, double z_mm) {
    MapLayer const& grid = map.layers[0];
    double const cell = map.cell_size_m * 1000.0;
    double const x0 = -map.width_m * 500.0 + ix * cell;
    double const y0 = -map.depth_m * 500.0 + iy * cell;
    double const x1 = x0 + cell;
    double const y1 = y0 + cell;
    std::vector<Piece> pieces{Piece{XY{x0, y0}, XY{x1, y0}, XY{x1, y1}, XY{x0, y1}}};
    for (std::size_t k = 0; k + 1 < poly.loop.size(); ++k) {
        XY const a = loopXY(poly, k);
        XY const b = loopXY(poly, k + 1);
        if (std::hypot(b.x - a.x, b.y - a.y) < k_clip_eps_mm) continue;
        if (std::max(a.x, b.x) < x0 || std::min(a.x, b.x) > x1 || std::max(a.y, b.y) < y0 ||
            std::min(a.y, b.y) > y1) {
            continue;
        }
        std::vector<Piece> next;
        next.reserve(pieces.size() + 1);
        for (Piece const& piece : pieces) {
            if (segmentCrossesInterior(piece, a, b)) {
                splitPiece(piece, a, b, &next);
            } else {
                next.push_back(piece);
            }
        }
        pieces = std::move(next);
    }
    std::vector<Piece> inside;
    for (Piece const& piece : pieces) {
        XY const c = pieceCenter(piece);
        if (pointInLoop(poly, c.x, c.y)) inside.push_back(piece);
    }
    pieces = std::move(inside);

    XY const bl{x0, y0};
    XY const br{x1, y0};
    XY const tr{x1, y1};
    XY const tl{x0, y1};
    for (MapLayer const& layer : map.layers) {
        if (layer.grid_width != grid.grid_width || layer.grid_height != grid.grid_height) continue;
        std::size_t const i00 = static_cast<std::size_t>(iy) * layer.grid_width + ix;
        std::size_t const i01 = i00 + layer.grid_width;
        std::array<double, 4> const h = {static_cast<double>(layer.heights_m[i00]) * 1000.0,
                                         static_cast<double>(layer.heights_m[i00 + 1]) * 1000.0,
                                         static_cast<double>(layer.heights_m[i01 + 1]) * 1000.0,
                                         static_cast<double>(layer.heights_m[i01]) * 1000.0};
        bool const split45 = terrainSquareSplit45(h[0], h[1], h[3], h[2]);
        XY const da = split45 ? bl : br;
        XY const db = split45 ? tr : tl;
        std::vector<Piece> halves;
        for (Piece const& piece : pieces) splitPiece(piece, da, db, &halves);
        std::vector<Piece> next;
        for (Piece const& piece : halves) {
            bool const left = cross2d(da, db, pieceCenter(piece)) > 0.0;
            std::array<XY, 3> tp{};
            std::array<double, 3> tz{};
            if (split45) {
                tp = left ? std::array<XY, 3>{bl, tr, tl} : std::array<XY, 3>{bl, br, tr};
                tz = left ? std::array<double, 3>{h[0], h[2], h[3]}
                          : std::array<double, 3>{h[0], h[1], h[2]};
            } else {
                tp = left ? std::array<XY, 3>{bl, br, tl} : std::array<XY, 3>{br, tr, tl};
                tz = left ? std::array<double, 3>{h[0], h[1], h[3]}
                          : std::array<double, 3>{h[1], h[2], h[3]};
            }
            std::vector<Piece> parts{piece};
            splitAtHeight(tp, tz, z_mm, &parts);
            next.insert(next.end(), parts.begin(), parts.end());
        }
        pieces = std::move(next);
    }
    return pieces;
}

/// \brief Appends the floor (`floor`, at `zlo`, facing up) or the ceiling (at `zhi`, facing down)
///   of void z-span region `region_id` with closed `loop`: every capPieces piece over the grid
///   cells the loop's bounds overlap with plan twice-area above k_min_clip_area2_mm2 whose vertex
///   average's column (solidIntervals) has an upper (floor) or lower (ceiling) bound of this
///   region, fanned from its first vertex.
void emitVoidSpanCap(GameMap const& map, Region const& region, std::uint32_t region_id,
                     std::vector<BoundaryLoopVertex> const& loop, double zlo, double zhi,
                     bool floor, std::vector<CapTriangle>* out) {
    if (map.layers.empty()) return;
    MapLayer const& grid = map.layers[0];
    double const cell = map.cell_size_m * 1000.0;
    if (grid.grid_width < 2 || grid.grid_height < 2 || !(cell > 0.0)) return;
    LayerClip poly{&region, loop};
    poly.min_x = poly.max_x = loop.front().x_mm.numerical_value_in(mm);
    poly.min_y = poly.max_y = loop.front().y_mm.numerical_value_in(mm);
    for (BoundaryLoopVertex const& v : loop) {
        poly.min_x = std::min(poly.min_x, v.x_mm.numerical_value_in(mm));
        poly.max_x = std::max(poly.max_x, v.x_mm.numerical_value_in(mm));
        poly.min_y = std::min(poly.min_y, v.y_mm.numerical_value_in(mm));
        poly.max_y = std::max(poly.max_y, v.y_mm.numerical_value_in(mm));
    }
    auto const cell_of = [&](double world, double origin, std::uint32_t samples) {
        double const pos = std::floor((world - origin) / cell);
        return static_cast<std::uint32_t>(std::clamp(pos, 0.0, static_cast<double>(samples - 2)));
    };
    double const ox = -map.width_m * 500.0;
    double const oy = -map.depth_m * 500.0;
    double const z = floor ? zlo : zhi;
    FaceId const own{FaceOrigin::k_region, region_id};
    for (std::uint32_t iy = cell_of(poly.min_y, oy, grid.grid_height);
         iy <= cell_of(poly.max_y, oy, grid.grid_height); ++iy) {
        for (std::uint32_t ix = cell_of(poly.min_x, ox, grid.grid_width);
             ix <= cell_of(poly.max_x, ox, grid.grid_width); ++ix) {
            for (Piece const& piece : capPieces(map, poly, ix, iy, z)) {
                if (pieceArea2(piece) <= k_min_clip_area2_mm2) continue;
                XY const c = pieceCenter(piece);
                bool opened = false;
                for (SolidInterval const& iv : solidIntervals(map, c.x * mm, c.y * mm)) {
                    std::optional<IntervalBound> const& bound = floor ? iv.upper : iv.lower;
                    if (bound.has_value() && bound->face == own) opened = true;
                }
                if (!opened) continue;
                auto const at = [&](XY p) {
                    return std::array<float, 3>{static_cast<float>(p.x), static_cast<float>(p.y),
                                                static_cast<float>(z)};
                };
                for (std::size_t k = 1; k + 1 < piece.size(); ++k) {
                    CapTriangle t;
                    t.nz = floor ? 1.0f : -1.0f;
                    t.position = floor ? std::array{at(piece[0]), at(piece[k]), at(piece[k + 1])}
                                       : std::array{at(piece[0]), at(piece[k + 1]), at(piece[k])};
                    out->push_back(t);
                }
            }
        }
    }
}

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
    if (isVoidZSpan(region)) {
        std::uint32_t const region_id = static_cast<std::uint32_t>(&region - map.regions.data());
        double const zlo = std::min(region.z_min_mm, region.z_max_mm);
        double const zhi = std::max(region.z_min_mm, region.z_max_mm);
        emitVoidSpanWalls(map, region, region_id, loop, along, zlo, zhi, &faces.quads);
        emitVoidSpanCap(map, region, region_id, loop, zlo, zhi, true, &faces.triangles);
        emitVoidSpanCap(map, region, region_id, loop, zlo, zhi, false, &faces.triangles);
        return faces;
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

        WallQuad q;
        std::array<double, 2> const shape_normal = segmentShapeNormal(region, a, b);
        visibleNormal(region, shape_normal[0], shape_normal[1], &q.nx, &q.ny);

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
