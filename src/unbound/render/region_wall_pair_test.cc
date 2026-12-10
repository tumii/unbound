/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Region walls on a bounded pair (emitRegionFaces with `pair_clips`, buildRegionWallMesh,
// buildStyledRegionWallMesh): a wall segment is drawn where the pair's slab ends at it, not where
// the slab is absent on both sides or present on both. Segments within 10 mm of another loop of
// the pair are never classified (a slab sliver thinner than 1 mm is unspecified).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <set>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/layer_clip.hpp"
#include "src/unbound/render/region_wall_faces.hpp"
#include "src/unbound/render/region_wall_mesh.hpp"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/styled_region_wall_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound::render3d {
namespace {

using region_geometry_detail::pointInPolygonClosed;
using region_geometry_detail::segmentSegmentDistance;
using region_geometry_detail::Vec2;
using Poly = std::vector<RegionPoint>;

constexpr std::uint32_t k_n = 17;
constexpr double k_cell_mm = 2000.0;
constexpr double k_arc_mm = 300.0;
constexpr double k_clear_of_other_loops_mm = 10.0;
constexpr double k_side_mm = 8.0;

// Hilly ground, a hilly pair 1..2 (1.5 m slab about 3 m up), flagged bounded unless `bounded`
// is false; regions are added by the caller.
GameMap pairMap(bool bounded = true) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    auto const under = [](double x, double y) {
        return 3000.0 + 300.0 * std::sin(x / 2300.0) + 200.0 * std::cos(y / 1700.0);
    };
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell_mm, [](double x, double) { return 100.0 * std::sin(x / 3100.0); }));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, under));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell_mm, [under](double x, double y) { return under(x, y) + 1500.0; }));
    map.layers[1].pair_bounded = bounded;
    return map;
}

Region gap(RegionSign sign) {
    Region r;
    r.sign = sign;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 1;
    return r;
}

void addRect(GameMap* map, double x0, double y0, double x1, double y1, RegionSign sign) {
    Region r = gap(sign);
    r.shape = RegionShape::k_polygon;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = 4;
    map->region_points.push_back({x0, y0});
    map->region_points.push_back({x1, y0});
    map->region_points.push_back({x1, y1});
    map->region_points.push_back({x0, y1});
    map->regions.push_back(r);
    buildRegionIndex(map);
}

void addCircle(GameMap* map, double cx, double cy, double radius, RegionSign sign) {
    Region r = gap(sign);
    r.shape = RegionShape::k_circle;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius;
    map->regions.push_back(r);
    buildRegionIndex(map);
}

void addWall(GameMap* map, RegionSign sign) {
    Region r = gap(sign);
    r.shape = RegionShape::k_wall;
    r.ax_mm = -6000.0;
    r.ay_mm = -1000.0;
    r.bx_mm = 5000.0;
    r.by_mm = 2000.0;
    r.half_width_mm = 1700.0;
    map->regions.push_back(r);
    buildRegionIndex(map);
}

std::vector<BoundaryLoopVertex> loopOf(GameMap const& map, Region const& r) {
    return regionBoundaryLoop(map, r, k_arc_mm);
}

Poly polyOf(GameMap const& map, Region const& r) {
    std::vector<BoundaryLoopVertex> const loop = loopOf(map, r);
    Poly out;
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        out.push_back({loop[i].x_mm.numerical_value_in(mm), loop[i].y_mm.numerical_value_in(mm)});
    }
    return out;
}

double distanceToPoly(Vec2 p, Poly const& poly) {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < poly.size(); ++i) {
        Vec2 const a{poly[i].x_mm, poly[i].y_mm};
        Vec2 const b{poly[(i + 1) % poly.size()].x_mm, poly[(i + 1) % poly.size()].y_mm};
        best = std::min(best, segmentSegmentDistance(p, p, a, b));
    }
    return best;
}

std::vector<LayerClip> pairClips(GameMap const& map) { return buildLayerClips(map, k_arc_mm)[1]; }

RegionFaces clipped(GameMap const& map, Region const& r, std::vector<LayerClip> const& clips) {
    return emitRegionFaces(map, r, loopOf(map, r), &clips);
}

RegionFaces unclipped(GameMap const& map, Region const& r) {
    return emitRegionFaces(map, r, loopOf(map, r));
}

Vec2 midpoint(WallQuad const& q) {
    return {(static_cast<double>(q.position[0][0]) + q.position[1][0]) / 2.0,
            (static_cast<double>(q.position[0][1]) + q.position[1][1]) / 2.0};
}

bool sameQuad(WallQuad const& a, WallQuad const& b) {
    return a.position == b.position && a.along_mm == b.along_mm && a.nx == b.nx && a.ny == b.ny;
}

bool sameFaces(RegionFaces const& a, RegionFaces const& b) {
    if (a.quads.size() != b.quads.size() || a.triangles.size() != b.triangles.size()) return false;
    for (std::size_t i = 0; i < a.quads.size(); ++i) {
        if (!sameQuad(a.quads[i], b.quads[i])) return false;
    }
    for (std::size_t i = 0; i < a.triangles.size(); ++i) {
        if (a.triangles[i].position != b.triangles[i].position ||
            a.triangles[i].nz != b.triangles[i].nz) {
            return false;
        }
    }
    return true;
}

double segmentToPoly(Vec2 p0, Vec2 p1, Poly const& poly) {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < poly.size(); ++i) {
        Vec2 const a{poly[i].x_mm, poly[i].y_mm};
        Vec2 const b{poly[(i + 1) % poly.size()].x_mm, poly[(i + 1) % poly.size()].y_mm};
        best = std::min(best, segmentSegmentDistance(p0, p1, a, b));
    }
    return best;
}

Vec2 bottomCorner(WallQuad const& q, int k) {
    return {static_cast<double>(q.position[k][0]), static_cast<double>(q.position[k][1])};
}

// The parent of piece `g`: the index of the unclipped quad whose segment carries both of `g`'s
// bottom corners in the same direction, or -1.
int parentOf(WallQuad const& g, RegionFaces const& all) {
    for (std::size_t i = 0; i < all.quads.size(); ++i) {
        Vec2 const a = bottomCorner(all.quads[i], 0);
        Vec2 const b = bottomCorner(all.quads[i], 1);
        bool on = true;
        for (int k = 0; k < 2 && on; ++k) {
            Vec2 const c = bottomCorner(g, k);
            on = segmentSegmentDistance(c, c, a, b) <= 1e-2;
        }
        double const dx = bottomCorner(g, 1).x - bottomCorner(g, 0).x;
        double const dy = bottomCorner(g, 1).y - bottomCorner(g, 0).y;
        if (on && (b.x - a.x) * dx + (b.y - a.y) * dy > 0.0) return static_cast<int>(i);
    }
    return -1;
}

// Every emitted piece lies on one unclipped segment, in the same direction, with its normal;
// pieces come in loop order (parents non-decreasing, and along one parent from its first vertex
// to its second); a piece's corners at the parent's ends are the parent's own, the others linear
// blends of the parent's rim heights and along_mm.
void expectPiecesOfTheLoop(RegionFaces const& got, RegionFaces const& all) {
    int last_parent = -1;
    double last_along = 0.0;
    for (WallQuad const& g : got.quads) {
        int const pi = parentOf(g, all);
        ASSERT_GE(pi, 0) << "a piece on no loop segment";
        WallQuad const& q = all.quads[static_cast<std::size_t>(pi)];
        EXPECT_GE(pi, last_parent);
        if (pi == last_parent) {
            EXPECT_GE(g.along_mm[0], last_along - 1e-6);
        }
        last_parent = pi;
        last_along = g.along_mm[1];
        EXPECT_EQ(g.nx, q.nx);
        EXPECT_EQ(g.ny, q.ny);
        Vec2 const a = bottomCorner(q, 0);
        Vec2 const b = bottomCorner(q, 1);
        double const len2 = (b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y);
        for (int k = 0; k < 4; ++k) {
            bool const first_end = k == 0 || k == 3;  // corners 0 and 3 at loop vertex 0
            bool const bottom = k < 2;
            Vec2 const end = first_end ? a : b;
            Vec2 const c{g.position[k][0], g.position[k][1]};
            double const t = ((c.x - a.x) * (b.x - a.x) + (c.y - a.y) * (b.y - a.y)) / len2;
            double const za = q.position[bottom ? 0 : 3][2];
            double const zb = q.position[bottom ? 1 : 2][2];
            if (std::hypot(c.x - end.x, c.y - end.y) < 1e-3) {
                EXPECT_EQ(g.position[k], q.position[k]) << "corner " << k;
                EXPECT_EQ(g.along_mm[k], q.along_mm[k]) << "corner " << k;
            } else {
                EXPECT_NEAR(g.position[k][2], za + (zb - za) * t, 0.05) << "corner " << k;
                EXPECT_NEAR(g.along_mm[k], q.along_mm[0] + (q.along_mm[1] - q.along_mm[0]) * t,
                            1e-2)
                    << "corner " << k;
            }
        }
    }
}

// Points every 20 mm along every unclipped segment of region `ri`, farther than 10 mm from every
// other loop of the pair, lie on an emitted piece exactly when `want(point)` holds.
void expectCoveredWhere(GameMap const& map, std::size_t ri, std::function<bool(Vec2)> const& want) {
    std::vector<Poly> others;
    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        if (i != ri) others.push_back(polyOf(map, map.regions[i]));
    }
    RegionFaces const got = clipped(map, map.regions[ri], pairClips(map));
    RegionFaces const all = unclipped(map, map.regions[ri]);
    expectPiecesOfTheLoop(got, all);
    int sampled = 0;
    int failures = 0;
    for (WallQuad const& q : all.quads) {
        Vec2 const a = bottomCorner(q, 0);
        Vec2 const b = bottomCorner(q, 1);
        double const len = std::hypot(b.x - a.x, b.y - a.y);
        for (double s = 5.0; s < len - 5.0 && failures < 10; s += 20.0) {
            Vec2 const p{a.x + (b.x - a.x) * s / len, a.y + (b.y - a.y) * s / len};
            bool near = false;
            for (Poly const& poly : others)
                near = near || distanceToPoly(p, poly) <= k_clear_of_other_loops_mm;
            if (near) continue;
            ++sampled;
            bool const on = std::any_of(got.quads.begin(), got.quads.end(), [&](WallQuad const& g) {
                return segmentSegmentDistance(p, p, bottomCorner(g, 0), bottomCorner(g, 1)) <= 1e-2;
            });
            if (on != want(p)) ++failures;
            EXPECT_EQ(on, want(p)) << "region " << ri << " point " << p.x << "," << p.y;
        }
    }
    EXPECT_GT(sampled, 0);
}

// Every emitted quad whose midpoint lies farther than 10 mm from every other loop of the pair has
// `want(midpoint)`; every unclipped quad whose whole segment lies farther than 10 mm from every
// other loop (so it is not split) is emitted unchanged exactly when `want(midpoint)` holds.
void expectEmittedWhere(GameMap const& map, std::size_t region_index,
                        std::function<bool(Vec2)> const& want) {
    Region const& r = map.regions[region_index];
    std::vector<Poly> others;
    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        if (i != region_index) others.push_back(polyOf(map, map.regions[i]));
    }
    std::vector<LayerClip> const clips = pairClips(map);
    RegionFaces const got = clipped(map, r, clips);
    RegionFaces const all = unclipped(map, r);
    expectPiecesOfTheLoop(got, all);
    for (WallQuad const& g : got.quads) {
        Vec2 const m = midpoint(g);
        bool near = false;
        for (Poly const& poly : others)
            near = near || distanceToPoly(m, poly) <= k_clear_of_other_loops_mm;
        if (!near) EXPECT_TRUE(want(m)) << "emitted piece at " << m.x << "," << m.y;
    }
    int classified = 0;
    for (WallQuad const& q : all.quads) {
        Vec2 const m = midpoint(q);
        bool near = false;
        for (Poly const& poly : others) {
            near = near || segmentToPoly(bottomCorner(q, 0), bottomCorner(q, 1), poly) <=
                               k_clear_of_other_loops_mm;
        }
        if (near) continue;
        ++classified;
        bool const emitted = std::any_of(got.quads.begin(), got.quads.end(),
                                         [&](WallQuad const& g) { return sameQuad(g, q); });
        EXPECT_EQ(emitted, want(m)) << "segment at " << m.x << "," << m.y;
    }
    EXPECT_GT(classified, 0);
}

bool insideOf(GameMap const& map, std::size_t region_index, Vec2 p) {
    return pointInPolygonClosed(p, polyOf(map, map.regions[region_index]));
}

// --- emitRegionFaces
// ------------------------------------------------------------------------------

TEST(RegionWallPair, AFootprintAloneEmitsEverySegmentAsWithoutClips) {
    for (int shape = 0; shape < 3; ++shape) {
        SCOPED_TRACE(shape);
        GameMap map = pairMap();
        if (shape == 0) addRect(&map, -5300.0, -4700.0, 5100.0, 5300.0, RegionSign::k_solid);
        if (shape == 1) addCircle(&map, 700.0, -300.0, 5300.0, RegionSign::k_solid);
        if (shape == 2) addWall(&map, RegionSign::k_solid);
        Region const& r = map.regions[0];
        RegionFaces const all = unclipped(map, r);
        ASSERT_FALSE(all.quads.empty());
        EXPECT_TRUE(sameFaces(clipped(map, r, pairClips(map)), all));
    }
}

// Footprint square [-5000, 5000]^2 (region 0), shaft circle across its east border (region 1).
GameMap shaftAcrossBorder() {
    GameMap map = pairMap();
    addRect(&map, -5000.0, -5000.0, 5000.0, 5000.0, RegionSign::k_solid);
    addCircle(&map, 5000.0, 300.0, 2500.0, RegionSign::k_void);
    return map;
}

TEST(RegionWallPair, AShaftAcrossABorderHasItsWallOnlyInsideTheFootprint) {
    GameMap const map = shaftAcrossBorder();
    expectEmittedWhere(map, 1, [&](Vec2 m) { return insideOf(map, 0, m); });
}

TEST(RegionWallPair, AFootprintBorderIsNotDrawnAcrossAShaft) {
    GameMap const map = shaftAcrossBorder();
    expectEmittedWhere(map, 0, [&](Vec2 m) { return !insideOf(map, 1, m); });
}

TEST(RegionWallPair, AShaftWhollyInsideAFootprintKeepsEveryWall) {
    GameMap map = pairMap();
    addRect(&map, -5000.0, -5000.0, 5000.0, 5000.0, RegionSign::k_solid);
    addCircle(&map, 300.0, -200.0, 2500.0, RegionSign::k_void);
    std::vector<LayerClip> const clips = pairClips(map);
    for (Region const& r : map.regions) {
        RegionFaces const all = unclipped(map, r);
        ASSERT_FALSE(all.quads.empty());
        EXPECT_TRUE(sameFaces(clipped(map, r, clips), all));
    }
}

TEST(RegionWallPair, AShaftWhollyOutsideEveryFootprintHasNoWall) {
    GameMap map = pairMap();
    addRect(&map, -5000.0, -5000.0, 5000.0, 5000.0, RegionSign::k_solid);
    addCircle(&map, 10'000.0, 9000.0, 2500.0, RegionSign::k_void);
    ASSERT_FALSE(unclipped(map, map.regions[1]).quads.empty());
    EXPECT_TRUE(clipped(map, map.regions[1], pairClips(map)).quads.empty());
}

// Two overlapping footprints (regions 0 and 1).
GameMap overlappingFootprints() {
    GameMap map = pairMap();
    addRect(&map, -7300.0, -5300.0, 1300.0, 3300.0, RegionSign::k_solid);
    addCircle(&map, 2700.0, 1100.0, 4300.0, RegionSign::k_solid);
    return map;
}

TEST(RegionWallPair, OverlappingFootprintsDrawOnlyTheOutlineOfTheirUnion) {
    GameMap const map = overlappingFootprints();
    expectEmittedWhere(map, 0, [&](Vec2 m) { return !insideOf(map, 1, m); });
    expectEmittedWhere(map, 1, [&](Vec2 m) { return !insideOf(map, 0, m); });
}

// Every emitted quad farther than 10 mm from every other loop of the pair has the sim's slab on
// exactly one side, 8 mm either side of its midpoint at mid-height.
void expectSlabOnExactlyOneSide(GameMap const& map) {
    std::vector<LayerClip> const clips = pairClips(map);
    int checked = 0;
    for (std::size_t ri = 0; ri < map.regions.size(); ++ri) {
        std::vector<Poly> others;
        for (std::size_t i = 0; i < map.regions.size(); ++i) {
            if (i != ri) others.push_back(polyOf(map, map.regions[i]));
        }
        for (WallQuad const& q : clipped(map, map.regions[ri], clips).quads) {
            Vec2 const m = midpoint(q);
            bool near = false;
            for (Poly const& poly : others)
                near = near || distanceToPoly(m, poly) <= k_clear_of_other_loops_mm;
            if (near) continue;
            double z = 0.0;
            for (auto const& c : q.position) z += c[2] / 4.0;
            bool const a =
                pointInSolidColumn(map, milliMetersF64(m.x + q.nx * k_side_mm),
                                   milliMetersF64(m.y + q.ny * k_side_mm), milliMetersF64(z));
            bool const b =
                pointInSolidColumn(map, milliMetersF64(m.x - q.nx * k_side_mm),
                                   milliMetersF64(m.y - q.ny * k_side_mm), milliMetersF64(z));
            EXPECT_NE(a, b) << "region " << ri << " segment at " << m.x << "," << m.y;
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(RegionWallPair, EveryDrawnSegmentHasTheSlabOnExactlyOneSide) {
    {
        SCOPED_TRACE("shaft across a border");
        expectSlabOnExactlyOneSide(shaftAcrossBorder());
    }
    {
        SCOPED_TRACE("overlapping footprints");
        expectSlabOnExactlyOneSide(overlappingFootprints());
    }
    {
        SCOPED_TRACE("overlapping footprints and a shaft");
        GameMap map = overlappingFootprints();
        addCircle(&map, -7300.0, 0.0, 2100.0, RegionSign::k_void);
        expectSlabOnExactlyOneSide(map);
    }
}

// The testbed horn: a square footprint whose east edge runs on a lattice line, and a shaft
// circle crossing that edge at |y| = sqrt(6^2 - 3^2) m, so the slab ends at the edge only for
// 5.196 m < |y| < 6 m. 33 x 33 samples 2 m apart, a flat ground and a flat pair.
GameMap hornMap() {
    constexpr std::uint32_t k_horn_n = 33;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_horn_n, k_horn_n, k_cell_mm);
    for (double const h : {0.0, 3000.0, 4500.0}) {
        map.layers.push_back(map_fixtures_detail::buildLayer(k_horn_n, k_horn_n, k_cell_mm,
                                                             [h](double, double) { return h; }));
    }
    map.layers[1].pair_bounded = true;
    addRect(&map, -24'000.0, -6000.0, -12'000.0, 6000.0, RegionSign::k_solid);
    addCircle(&map, -15'000.0, 0.0, 6000.0, RegionSign::k_void);
    return map;
}

TEST(RegionWallPair, HornEndsOfTheSlabAreWalledOverTheirWholeLength) {
    GameMap const map = hornMap();
    RegionFaces const foot = clipped(map, map.regions[0], pairClips(map));
    double const y_cross = std::sqrt(6000.0 * 6000.0 - 3000.0 * 3000.0);
    for (double const sign : {1.0, -1.0}) {
        SCOPED_TRACE(sign);
        double covered = 0.0;
        for (WallQuad const& g : foot.quads) {
            Vec2 const a = bottomCorner(g, 0);
            Vec2 const b = bottomCorner(g, 1);
            if (std::abs(a.x + 12'000.0) > 1.0 || std::abs(b.x + 12'000.0) > 1.0) continue;
            double const hi_end = std::max(a.y * sign, b.y * sign);
            if (hi_end < 0.0) continue;  // the other horn
            double const lo = std::max(std::min(a.y * sign, b.y * sign), y_cross);
            double const hi = std::min(hi_end, 6000.0);
            if (hi > lo) covered += hi - lo;
            // No fin over the shaft: nothing on the east edge well inside the circle.
            EXPECT_GT(hi_end, y_cross - 20.0) << "piece " << a.y << ".." << b.y;
        }
        // The loop's chords lie inside the analytic circle by a few millimetres.
        EXPECT_NEAR(covered, 6000.0 - y_cross, 20.0);
    }
}

TEST(RegionWallPair, HornPiecesAreDrawnExactlyWhereTheSlabEnds) {
    GameMap const map = hornMap();
    expectCoveredWhere(map, 0, [&](Vec2 p) { return !insideOf(map, 1, p); });
    expectCoveredWhere(map, 1, [&](Vec2 p) { return insideOf(map, 0, p); });
    expectSlabOnExactlyOneSide(map);
}

TEST(RegionWallPair, SplitPiecesFollowTheSlabAcrossShaftsAndFootprints) {
    {
        SCOPED_TRACE("shaft across a border");
        GameMap const map = shaftAcrossBorder();
        expectCoveredWhere(map, 0, [&](Vec2 p) { return !insideOf(map, 1, p); });
        expectCoveredWhere(map, 1, [&](Vec2 p) { return insideOf(map, 0, p); });
    }
    {
        SCOPED_TRACE("crossing footprints");
        GameMap const map = overlappingFootprints();
        expectCoveredWhere(map, 0, [&](Vec2 p) { return !insideOf(map, 1, p); });
        expectCoveredWhere(map, 1, [&](Vec2 p) { return !insideOf(map, 0, p); });
    }
}

// A crossing at a segment's end does not split it: footprint B's edge passes exactly through
// footprint A's corner (5000, 5000), a loop vertex of A.
TEST(RegionWallPair, ACrossingAtASegmentsEndDoesNotSplitIt) {
    GameMap map = pairMap();
    addRect(&map, -5000.0, -5000.0, 5000.0, 5000.0, RegionSign::k_solid);
    Region b = gap(RegionSign::k_solid);
    b.shape = RegionShape::k_polygon;
    b.first_point = static_cast<std::uint32_t>(map.region_points.size());
    b.point_count = 3;
    map.region_points.push_back({3000.0, 7000.0});
    map.region_points.push_back({7000.0, 3000.0});
    map.region_points.push_back({9000.0, 9000.0});
    map.regions.push_back(b);
    buildRegionIndex(&map);
    RegionFaces const got = clipped(map, map.regions[0], pairClips(map));
    RegionFaces const all = unclipped(map, map.regions[0]);
    int at_corner = 0;
    for (WallQuad const& g : got.quads) {
        for (int k = 0; k < 2; ++k) {
            Vec2 const c = bottomCorner(g, k);
            if (std::hypot(c.x - 5000.0, c.y - 5000.0) > 1e-3) continue;
            ++at_corner;
            bool const whole = std::any_of(all.quads.begin(), all.quads.end(),
                                           [&](WallQuad const& q) { return sameQuad(q, g); });
            EXPECT_TRUE(whole) << "a segment ending on the crossing was split";
        }
    }
    EXPECT_GT(at_corner, 0);
}

TEST(RegionWallPair, NullPairClipsIsTheThreeArgumentCall) {
    GameMap const map = shaftAcrossBorder();
    for (Region const& r : map.regions) {
        std::vector<BoundaryLoopVertex> const loop = loopOf(map, r);
        EXPECT_TRUE(
            sameFaces(emitRegionFaces(map, r, loop, nullptr), emitRegionFaces(map, r, loop)));
    }
}

// --- the wall mesh builders ---------------------------------------------------------------------

using Pos = std::array<float, 3>;

// The corners the Doxygen says the builder's walls are made of: each region's faces, with the
// pair's clips for a k_layer_gap region on a bounded pair's ceiling layer and without otherwise.
std::set<Pos> expectedCorners(GameMap const& map) {
    std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, k_arc_mm);
    std::set<Pos> out;
    for (Region const& r : map.regions) {
        bool const on_pair = r.extent == RegionExtent::k_layer_gap &&
                             boundedPairCeiling(map, r.base_layer) == r.base_layer;
        RegionFaces const f = on_pair ? clipped(map, r, clips[r.base_layer]) : unclipped(map, r);
        for (WallQuad const& q : f.quads) out.insert(q.position.begin(), q.position.end());
        for (CapTriangle const& t : f.triangles) out.insert(t.position.begin(), t.position.end());
    }
    return out;
}

std::set<Pos> meshCorners(RegionWallMesh const& mesh) {
    std::set<Pos> out;
    for (std::uint32_t i : mesh.indices) out.insert(mesh.vertices[i].position);
    return out;
}

std::set<Pos> meshCorners(StructureMesh const& mesh) {
    std::set<Pos> out;
    for (std::uint32_t i : mesh.indices) out.insert(mesh.vertices[i].position);
    return out;
}

// Footprint, shaft across its border, plus a z-span void and a layer-offset solid region.
GameMap mixedRegions(bool bounded) {
    GameMap map = pairMap(bounded);
    addRect(&map, -5000.0, -5000.0, 5000.0, 5000.0, RegionSign::k_solid);
    addCircle(&map, 5000.0, 300.0, 2500.0, RegionSign::k_void);
    Region z = gap(RegionSign::k_void);
    z.extent = RegionExtent::k_z_span;
    z.shape = RegionShape::k_circle;
    z.center_x_mm = -9000.0;
    z.center_y_mm = 9000.0;
    z.radius_mm = 1500.0;
    z.z_min_mm = 500.0;
    z.z_max_mm = 2000.0;
    map.regions.push_back(z);
    Region o = gap(RegionSign::k_solid);
    o.extent = RegionExtent::k_layer_offset;
    o.shape = RegionShape::k_circle;
    o.center_x_mm = 9000.0;
    o.center_y_mm = -9000.0;
    o.radius_mm = 1500.0;
    o.z_min_mm = 0.0;
    o.z_max_mm = 800.0;
    map.regions.push_back(o);
    buildRegionIndex(&map);
    return map;
}

TEST(RegionWallPair, WallMeshDrawsBoundedPairWallsOnlyWhereTheSlabEnds) {
    for (bool const bounded : {true, false}) {
        SCOPED_TRACE(bounded ? "bounded" : "unbounded");
        GameMap const map = mixedRegions(bounded);
        EXPECT_EQ(meshCorners(buildRegionWallMesh(map, k_arc_mm)), expectedCorners(map));
    }
}

TEST(RegionWallPair, StyledWallMeshDrawsBoundedPairWallsOnlyWhereTheSlabEnds) {
    for (bool const bounded : {true, false}) {
        SCOPED_TRACE(bounded ? "bounded" : "unbounded");
        GameMap map = mixedRegions(bounded);
        for (Region& r : map.regions) r.style = StructureStyle{};
        EXPECT_EQ(meshCorners(buildStyledRegionWallMesh(map, k_arc_mm)), expectedCorners(map));
    }
}

TEST(RegionWallPair, BoundedWallMeshLeavesOutTheShaftWallOutsideTheFootprint) {
    GameMap const bounded = mixedRegions(true);
    GameMap const unbounded = mixedRegions(false);
    std::set<Pos> const a = meshCorners(buildRegionWallMesh(bounded, k_arc_mm));
    std::set<Pos> const b = meshCorners(buildRegionWallMesh(unbounded, k_arc_mm));
    EXPECT_LT(a.size(), b.size());
}

}  // namespace
}  // namespace unbound::render3d
