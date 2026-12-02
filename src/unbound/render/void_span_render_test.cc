/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A void z-span region cut into the terrain: its layer clips, the terrain's span cut, the rock
// walls and caps it opens, and the seam between floor, walls and terrain.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/layer_clip.hpp"
#include "src/unbound/render/region_wall_faces.hpp"
#include "src/unbound/render/region_wall_mesh.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {
namespace {

constexpr std::uint32_t k_n = 9;
constexpr double k_cell_mm = 2000.0;
constexpr double k_arc_mm = 300.0;
constexpr double k_slope = 0.25;
constexpr double k_offset_mm = 1000.0;

// The sloped layer: a plane rising along +x, so its height inside every cell is exact for either
// diagonal and its level lines are lines of constant x.
double slopeMm(double x_mm) { return k_slope * x_mm + k_offset_mm; }
double xAtHeight(double z_mm) { return (z_mm - k_offset_mm) / k_slope; }
double highestTerrainMm() { return slopeMm(static_cast<double>(k_n - 1) * k_cell_mm / 2.0); }

using Poly = std::vector<XY>;

// A counter-clockwise quadrilateral off the lattice, spanning x from about -3 m to +3.3 m.
Poly pitPolygon() {
    return {{-3100.0, -2900.0}, {3300.0, -3100.0}, {2900.0, 3100.0}, {-3000.0, 3300.0}};
}

void addSpanPolygon(GameMap* map, Poly const& poly, double z_min_mm, double z_max_mm,
                    RegionSign sign = RegionSign::k_void,
                    RegionExtent extent = RegionExtent::k_z_span) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = sign;
    r.extent = extent;
    r.z_min_mm = z_min_mm;
    r.z_max_mm = z_max_mm;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = static_cast<std::uint32_t>(poly.size());
    for (XY const& p : poly) map->region_points.push_back({p.x, p.y});
    map->regions.push_back(r);
}

// `coinciding` coinciding copies of the sloped plane, with a void z-span polygon `poly` of span
// [z_min_mm, z_max_mm] when `with_region`.
GameMap slopedPitMap(double z_min_mm, double z_max_mm, bool with_region = true,
                     Poly const& poly = pitPolygon(), int coinciding = 1) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (int i = 0; i < coinciding; ++i) {
        map.layers.push_back(map_fixtures_detail::buildLayer(
            k_n, k_n, k_cell_mm, [](double x, double) { return slopeMm(x); }));
    }
    if (with_region) addSpanPolygon(&map, poly, z_min_mm, z_max_mm);
    buildRegionIndex(&map);
    return map;
}

double shoelace2(Poly const& p) {
    double a = 0.0;
    for (std::size_t i = 0; i < p.size(); ++i) {
        XY const u = p[i];
        XY const v = p[(i + 1) % p.size()];
        a += u.x * v.y - v.x * u.y;
    }
    return a;
}

// The part of `p` with x >= x0 (keep_greater) or x <= x0.
Poly clipX(Poly const& p, double x0, bool keep_greater) {
    Poly out;
    auto inside = [&](XY q) { return keep_greater ? q.x >= x0 : q.x <= x0; };
    for (std::size_t i = 0; i < p.size(); ++i) {
        XY const a = p[i];
        XY const b = p[(i + 1) % p.size()];
        if (inside(a)) out.push_back(a);
        if (inside(a) != inside(b)) {
            double const t = (x0 - a.x) / (b.x - a.x);
            out.push_back({x0, a.y + t * (b.y - a.y)});
        }
    }
    return out;
}

// Plan area of the part of `poly` where the sloped plane lies strictly between lo and hi.
double areaBetween(Poly const& poly, double lo_mm, double hi_mm) {
    Poly const p = clipX(clipX(poly, xAtHeight(lo_mm), true), xAtHeight(hi_mm), false);
    return p.size() < 3 ? 0.0 : shoelace2(p) / 2.0;
}

double inf() { return std::numeric_limits<double>::infinity(); }

// Distance from p into the convex CCW polygon (negative outside).
double depthInside(XY p, Poly const& poly) {
    double depth = inf();
    for (std::size_t i = 0; i < poly.size(); ++i) {
        XY const a = poly[i];
        XY const b = poly[(i + 1) % poly.size()];
        double const len = std::hypot(b.x - a.x, b.y - a.y);
        depth = std::min(depth, cross2d(a, b, p) / len);
    }
    return depth;
}

using Tri = std::array<std::array<float, 3>, 3>;

std::vector<Tri> layerTriangles(std::vector<TerrainChunk> const& chunks, std::size_t layer) {
    std::vector<Tri> out;
    for (TerrainChunk const& c : chunks) {
        if (c.layer != layer) continue;
        for (std::size_t i = 0; i + 2 < c.indices.size(); i += 3) {
            out.push_back({c.vertices[c.indices[i]].position, c.vertices[c.indices[i + 1]].position,
                           c.vertices[c.indices[i + 2]].position});
        }
    }
    return out;
}

double planArea2(Tri const& t) {
    return cross2d({t[0][0], t[0][1]}, {t[1][0], t[1][1]}, {t[2][0], t[2][1]});
}

XY centroid(Tri const& t) {
    return {(double{t[0][0]} + t[1][0] + t[2][0]) / 3.0,
            (double{t[0][1]} + t[1][1] + t[2][1]) / 3.0};
}

double gridArea() {
    double const side = static_cast<double>(k_n - 1) * k_cell_mm;
    return side * side;
}

// No triangle of `layer` lies in the cut (inside `poly`, plane strictly between zlo and zhi);
// every triangle is counter-clockwise from +z. Returns the layer's plan area.
double expectNoTriangleInCut(std::vector<TerrainChunk> const& chunks, std::size_t layer,
                             Poly const& poly, double zlo, double zhi) {
    double area = 0.0;
    for (Tri const& t : layerTriangles(chunks, layer)) {
        double const a2 = planArea2(t);
        EXPECT_GT(a2, 0.0) << "triangle not counter-clockwise from +z";
        area += a2 / 2.0;
        XY const c = centroid(t);
        double const h = slopeMm(c.x);
        bool const in_cut = depthInside(c, poly) > 0.01 && h > zlo + 0.01 && h < zhi - 0.01;
        EXPECT_FALSE(in_cut) << "layer " << layer << " triangle centroid (" << c.x << ", " << c.y
                             << ") height " << h << " lies in the cut";
    }
    return area;
}

bool sameChunks(std::vector<TerrainChunk> const& a, std::vector<TerrainChunk> const& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].layer != b[i].layer || a[i].indices != b[i].indices ||
            a[i].vertices.size() != b[i].vertices.size()) {
            return false;
        }
        for (std::size_t v = 0; v < a[i].vertices.size(); ++v) {
            if (a[i].vertices[v].position != b[i].vertices[v].position ||
                a[i].vertices[v].normal != b[i].vertices[v].normal) {
                return false;
            }
        }
    }
    return true;
}

double surfaceMm(GameMap const& map, double x, double y, std::size_t layer = 0) {
    return layerSurfaceAt(map, layer, x * mm, y * mm).height_mm.numerical_value_in(mm);
}

// --- buildLayerClips ------------------------------------------------------------------------

TEST(VoidSpanLayerClipTest, AVoidZSpanRegionGivesEveryLayerASpanClipAfterItsOtherClips) {
    GameMap map = flatSlabWithShaft();  // shaft clips layers 1 and 2
    addSpanPolygon(&map, pitPolygon(), -500.0, 3500.0);
    buildRegionIndex(&map);
    std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, k_arc_mm);
    ASSERT_EQ(clips.size(), map.layers.size());
    for (std::size_t layer = 0; layer < clips.size(); ++layer) {
        SCOPED_TRACE(layer);
        ASSERT_FALSE(clips[layer].empty());
        LayerClip const& last = clips[layer].back();
        EXPECT_TRUE(last.span);
        EXPECT_FALSE(last.keep);
        EXPECT_EQ(last.region, &map.regions[1]);
        std::size_t spans = 0;
        for (LayerClip const& c : clips[layer]) spans += c.span ? 1 : 0;
        EXPECT_EQ(spans, 1u);
        EXPECT_EQ(clips[layer].size(), layer == 0 ? 1u : 2u);
    }
}

TEST(VoidSpanLayerClipTest, ASolidZSpanOrAVoidLayerOffsetRegionGivesNoSpanClip) {
    for (auto const [sign, extent] :
         {std::pair{RegionSign::k_solid, RegionExtent::k_z_span},
          std::pair{RegionSign::k_void, RegionExtent::k_layer_offset}}) {
        GameMap map = slopedPitMap(0.0, 0.0, /*with_region=*/false);
        addSpanPolygon(&map, pitPolygon(), 500.0, 3500.0, sign, extent);
        buildRegionIndex(&map);
        std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, k_arc_mm);
        ASSERT_EQ(clips.size(), 1u);
        EXPECT_TRUE(clips[0].empty());
    }
}

TEST(VoidSpanLayerClipTest, AnUnresolvableSpanGivesNoClip) {
    GameMap const map = slopedPitMap(800.0, 800.0);
    std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, k_arc_mm);
    ASSERT_EQ(clips.size(), 1u);
    EXPECT_TRUE(clips[0].empty());
}

// --- drawnAt / drawnAtHeight ----------------------------------------------------------------

std::vector<LayerClip> withoutSpans(std::vector<LayerClip> clips) {
    std::erase_if(clips, [](LayerClip const& c) { return c.span; });
    return clips;
}

TEST(VoidSpanLayerClipTest, DrawnAtIgnoresSpanClips) {
    GameMap map = flatSlabWithShaft();
    addSpanPolygon(&map, pitPolygon(), -500.0, 3500.0);
    buildRegionIndex(&map);
    std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, k_arc_mm);
    for (std::size_t layer = 0; layer < clips.size(); ++layer) {
        for (double x = -7000.0; x <= 7000.0; x += 700.0) {
            for (double y = -7000.0; y <= 7000.0; y += 700.0) {
                for (bool const bounded : {false, true}) {
                    EXPECT_EQ(drawnAt(clips[layer], bounded, x, y),
                              drawnAt(withoutSpans(clips[layer]), bounded, x, y))
                        << layer << " " << x << " " << y;
                }
            }
        }
    }
}

TEST(VoidSpanLayerClipTest, DrawnAtHeightCutsOnlyStrictlyInsideTheSpanInsideThePolygon) {
    constexpr double k_lo = 500.0;
    constexpr double k_hi = 2500.0;
    for (bool const swapped : {false, true}) {
        SCOPED_TRACE(swapped);
        GameMap const map = swapped ? slopedPitMap(k_hi, k_lo) : slopedPitMap(k_lo, k_hi);
        std::vector<LayerClip> const clips = buildLayerClips(map, k_arc_mm)[0];
        ASSERT_EQ(clips.size(), 1u);
        XY const in{0.0, 0.0};
        XY const out{6000.0, 6000.0};
        ASSERT_TRUE(drawnAt(clips, false, in.x, in.y));
        for (double const z : {k_lo + 1.0, 1500.0, k_hi - 1.0}) {
            EXPECT_FALSE(drawnAtHeight(clips, false, in.x, in.y, z)) << z;
        }
        for (double const z : {k_lo - 1000.0, k_lo - 1.0, k_lo, k_hi, k_hi + 1.0, k_hi + 1000.0}) {
            EXPECT_EQ(drawnAtHeight(clips, false, in.x, in.y, z), drawnAt(clips, false, in.x, in.y))
                << z;
        }
        for (double const z :
             {k_lo - 1.0, k_lo, k_lo + 1.0, 1500.0, k_hi - 1.0, k_hi, k_hi + 1.0}) {
            EXPECT_EQ(drawnAtHeight(clips, false, out.x, out.y, z),
                      drawnAt(clips, false, out.x, out.y))
                << z;
            // A bounded layer without footprint draws nowhere, whatever the height.
            EXPECT_EQ(drawnAtHeight(clips, true, in.x, in.y, z), drawnAt(clips, true, in.x, in.y));
        }
    }
}

TEST(VoidSpanLayerClipTest, DrawnAtHeightOutsideTheSpanKeepsAShaftHole) {
    GameMap map = flatSlabWithShaft();  // shaft radius 3 m at the origin on layers 1 and 2
    addSpanPolygon(&map, pitPolygon(), 500.0, 2500.0);
    buildRegionIndex(&map);
    std::vector<LayerClip> const clips = buildLayerClips(map, k_arc_mm)[1];
    ASSERT_FALSE(drawnAt(clips, false, 0.0, 0.0));
    for (double const z : {0.0, 500.0, 1500.0, 2500.0, 3000.0}) {
        EXPECT_FALSE(drawnAtHeight(clips, false, 0.0, 0.0, z)) << z;
    }
}

// --- buildTerrainChunks ---------------------------------------------------------------------

// zlo crosses the polygon at x = -2000; zhi 0.5 m above the highest terrain sample.
constexpr double k_pit_lo_mm = 500.0;
double pitHiMm() { return highestTerrainMm() + 500.0; }

TEST(VoidSpanTerrainTest, SlopedPitDrawsNothingWhereTheTerrainIsAboveZloInsideThePolygon) {
    GameMap const map = slopedPitMap(k_pit_lo_mm, pitHiMm());
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    double const area = expectNoTriangleInCut(chunks, 0, pitPolygon(), k_pit_lo_mm, pitHiMm());
    double const cut = areaBetween(pitPolygon(), k_pit_lo_mm, pitHiMm());
    ASSERT_GT(cut, 0.0);
    EXPECT_NEAR(area, gridArea() - cut, 2000.0);
    // The part of the polygon where the terrain dips below zlo keeps its triangles.
    bool kept_inside = false;
    for (Tri const& t : layerTriangles(chunks, 0)) {
        XY const c = centroid(t);
        kept_inside |= depthInside(c, pitPolygon()) > 1.0 && slopeMm(c.x) < k_pit_lo_mm;
    }
    EXPECT_TRUE(kept_inside);
}

TEST(VoidSpanTerrainTest, TerrainRisingAboveZhiInsideThePolygonIsKept) {
    constexpr double k_hi = 1500.0;  // the plane passes zhi at x = 2000, inside the polygon
    GameMap const map = slopedPitMap(k_pit_lo_mm, k_hi);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    double const area = expectNoTriangleInCut(chunks, 0, pitPolygon(), k_pit_lo_mm, k_hi);
    EXPECT_NEAR(area, gridArea() - areaBetween(pitPolygon(), k_pit_lo_mm, k_hi), 2000.0);
    bool kept_above = false;
    for (Tri const& t : layerTriangles(chunks, 0)) {
        XY const c = centroid(t);
        kept_above |= depthInside(c, pitPolygon()) > 1.0 && slopeMm(c.x) > k_hi;
    }
    EXPECT_TRUE(kept_above);
}

TEST(VoidSpanTerrainTest, APolygonInsideOneCellStillCutsIt) {
    Poly const small{{100.0, 100.0}, {900.0, 150.0}, {850.0, 900.0}, {150.0, 850.0}};
    constexpr double k_lo = 1100.0;  // the plane passes it at x = 400, inside the polygon
    GameMap const map = slopedPitMap(k_lo, pitHiMm(), true, small);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    double const area = expectNoTriangleInCut(chunks, 0, small, k_lo, pitHiMm());
    double const cut = areaBetween(small, k_lo, pitHiMm());
    ASSERT_GT(cut, 0.0);
    EXPECT_NEAR(area, gridArea() - cut, 2000.0);
}

TEST(VoidSpanTerrainTest, CoincidingLayersDrawNothingInsideTheCut) {
    GameMap const map = slopedPitMap(k_pit_lo_mm, pitHiMm(), true, pitPolygon(), 2);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    for (std::size_t layer = 0; layer < 2; ++layer) {
        expectNoTriangleInCut(chunks, layer, pitPolygon(), k_pit_lo_mm, pitHiMm());
    }
}

TEST(VoidSpanTerrainTest, EveryRimVertexWithTerrainAboveZloIsATerrainVertex) {
    GameMap const map = slopedPitMap(k_pit_lo_mm, pitHiMm());
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, map.regions[0], k_arc_mm);
    ASSERT_GE(loop.size(), 4u);
    std::size_t checked = 0;
    for (BoundaryLoopVertex const& v : loop) {
        double const x = v.x_mm.numerical_value_in(mm);
        double const y = v.y_mm.numerical_value_in(mm);
        if (surfaceMm(map, x, y) <= k_pit_lo_mm + 0.01) continue;
        ++checked;
        double best = inf();
        for (TerrainChunk const& c : chunks) {
            for (TerrainVertex const& tv : c.vertices) {
                best = std::min(best, std::hypot(tv.position[0] - x, tv.position[1] - y));
            }
        }
        EXPECT_LT(best, 0.01) << "no terrain vertex at rim vertex (" << x << ", " << y << ")";
    }
    EXPECT_GT(checked, 0u);
}

TEST(VoidSpanTerrainTest, TheMeshDoesNotDependOnZhiAboveTheTerrain) {
    std::vector<TerrainChunk> const near = buildTerrainChunks(slopedPitMap(k_pit_lo_mm, pitHiMm()));
    std::vector<TerrainChunk> const far =
        buildTerrainChunks(slopedPitMap(k_pit_lo_mm, highestTerrainMm() + 40'000.0));
    EXPECT_TRUE(sameChunks(near, far));
}

TEST(VoidSpanTerrainTest, ARegionOverTerrainWhollyBelowZloChangesNothing) {
    double const lo = highestTerrainMm() + 1000.0;
    std::vector<TerrainChunk> const with = buildTerrainChunks(slopedPitMap(lo, lo + 2000.0));
    std::vector<TerrainChunk> const without =
        buildTerrainChunks(slopedPitMap(lo, lo + 2000.0, /*with_region=*/false));
    EXPECT_TRUE(sameChunks(with, without));
}

// --- emitRegionFaces / buildRegionWallMesh --------------------------------------------------

RegionFaces pitFaces(GameMap const& map) {
    return emitRegionFaces(map, map.regions[0], regionBoundaryLoop(map, map.regions[0], k_arc_mm));
}

XY planOf(std::array<float, 3> const& p) { return {p[0], p[1]}; }

TEST(VoidSpanWallTest, WallsStandOnlyAgainstRockAndTopOutAtTheTerrain) {
    GameMap const map = slopedPitMap(k_pit_lo_mm, pitHiMm());
    RegionFaces const faces = pitFaces(map);
    ASSERT_FALSE(faces.quads.empty());
    for (WallQuad const& q : faces.quads) {
        // The rock outside the segment's midpoint stands above zlo.
        XY const a = planOf(q.position[0]);
        XY const b = planOf(q.position[1]);
        EXPECT_GT(surfaceMm(map, (a.x + b.x) / 2.0, (a.y + b.y) / 2.0), k_pit_lo_mm - 0.01);
        for (int const k : {0, 1}) {
            int const top = k == 0 ? 3 : 2;
            XY const p = planOf(q.position[k]);
            double const h = surfaceMm(map, p.x, p.y);
            EXPECT_NEAR(q.position[k][2], k_pit_lo_mm, 0.05);
            if (h > k_pit_lo_mm && h < pitHiMm()) EXPECT_NEAR(q.position[top][2], h, 0.05);
            EXPECT_GE(q.position[top][2], k_pit_lo_mm - 0.05);
        }
    }
}

TEST(VoidSpanWallTest, EveryQuadFacesInward) {
    GameMap const map = slopedPitMap(k_pit_lo_mm, pitHiMm());
    XY const inside{0.0, 0.0};
    for (WallQuad const& q : pitFaces(map).quads) {
        XY const a = planOf(q.position[0]);
        XY const b = planOf(q.position[1]);
        double const mx = (a.x + b.x) / 2.0;
        double const my = (a.y + b.y) / 2.0;
        EXPECT_GT(q.nx * (inside.x - mx) + q.ny * (inside.y - my), 0.0);
        // The bottom edge runs counter-clockwise seen from the normal's side.
        double const ex = b.x - a.x;
        double const ey = b.y - a.y;
        // For a vertical quad 0->1 bottom, up to 3: the face normal is (edge x up) = (ey, -ex).
        EXPECT_GT(ey * q.nx - ex * q.ny, 0.0);
    }
}

double capArea(std::vector<CapTriangle> const& tris, float nz, std::size_t* count) {
    double area = 0.0;
    *count = 0;
    for (CapTriangle const& t : tris) {
        if (t.nz != nz) continue;
        ++*count;
        // Plan area seen from the cap's own side (a ceiling is wound counter-clockwise from below).
        area +=
            nz * cross2d(planOf(t.position[0]), planOf(t.position[1]), planOf(t.position[2])) / 2.0;
    }
    return area;
}

TEST(VoidSpanWallTest, FloorCoversTheOpenedGroundAndThereIsNoCeilingBelowZhi) {
    GameMap const map = slopedPitMap(k_pit_lo_mm, pitHiMm());
    RegionFaces const faces = pitFaces(map);
    std::size_t floors = 0;
    std::size_t ceilings = 0;
    double const floor = capArea(faces.triangles, 1.0f, &floors);
    capArea(faces.triangles, -1.0f, &ceilings);
    EXPECT_EQ(ceilings, 0u);
    EXPECT_EQ(floors, faces.triangles.size());
    EXPECT_NEAR(floor, areaBetween(pitPolygon(), k_pit_lo_mm, inf()),
                static_cast<double>(floors) + 50.0);
    for (CapTriangle const& t : faces.triangles) {
        for (auto const& p : t.position) EXPECT_NEAR(p[2], k_pit_lo_mm, 0.05);
    }
}

TEST(VoidSpanWallTest, TerrainRisingAboveZhiGetsACeilingOfTheRightArea) {
    constexpr double k_hi = 1500.0;
    GameMap const map = slopedPitMap(k_pit_lo_mm, k_hi);
    RegionFaces const faces = pitFaces(map);
    std::size_t floors = 0;
    std::size_t ceilings = 0;
    double const floor = capArea(faces.triangles, 1.0f, &floors);
    double const ceiling = capArea(faces.triangles, -1.0f, &ceilings);
    EXPECT_EQ(floors + ceilings, faces.triangles.size());
    EXPECT_NEAR(floor, areaBetween(pitPolygon(), k_pit_lo_mm, inf()),
                static_cast<double>(floors) + 50.0);
    double const want = areaBetween(pitPolygon(), k_hi, inf());
    ASSERT_GT(want, 0.0);
    EXPECT_NEAR(ceiling, want, static_cast<double>(ceilings) + 50.0);
    for (CapTriangle const& t : faces.triangles) {
        if (t.nz < 0.0f) {
            for (auto const& p : t.position) EXPECT_NEAR(p[2], k_hi, 0.05);
        }
    }
}

TEST(VoidSpanWallTest, EachCapTriangleWindsWithItsNormal) {
    for (double const hi : {1500.0, pitHiMm()}) {
        GameMap const map = slopedPitMap(k_pit_lo_mm, hi);
        RegionFaces const faces = pitFaces(map);
        ASSERT_FALSE(faces.triangles.empty());
        for (CapTriangle const& t : faces.triangles) {
            double const a2 =
                cross2d(planOf(t.position[0]), planOf(t.position[1]), planOf(t.position[2]));
            EXPECT_GT(a2 * t.nz, 0.0) << "nz " << t.nz;
        }
    }
}

bool sameMesh(RegionWallMesh const& a, RegionWallMesh const& b) {
    if (a.indices != b.indices || a.vertices.size() != b.vertices.size()) return false;
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        if (a.vertices[i].position != b.vertices[i].position ||
            a.vertices[i].normal != b.vertices[i].normal) {
            return false;
        }
    }
    return true;
}

TEST(VoidSpanWallTest, WallMeshVerticesLieBetweenZloAndTheTerrain) {
    GameMap const map = slopedPitMap(k_pit_lo_mm, pitHiMm());
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    ASSERT_FALSE(mesh.vertices.empty());
    for (TerrainVertex const& v : mesh.vertices) {
        if (std::abs(v.normal[2]) > 0.99f) continue;  // a cap vertex
        EXPECT_GE(v.position[2], k_pit_lo_mm - 0.05);
        EXPECT_LE(v.position[2], surfaceMm(map, v.position[0], v.position[1]) + 0.05);
    }
}

TEST(VoidSpanWallTest, TheWallMeshDoesNotDependOnZhiAboveTheTerrain) {
    EXPECT_TRUE(
        sameMesh(buildRegionWallMesh(slopedPitMap(k_pit_lo_mm, pitHiMm())),
                 buildRegionWallMesh(slopedPitMap(k_pit_lo_mm, highestTerrainMm() + 40'000.0))));
}

TEST(VoidSpanWallTest, ARegionOverTerrainWhollyBelowZloHasNoWallAndNoCap) {
    double const lo = highestTerrainMm() + 1000.0;
    GameMap const map = slopedPitMap(lo, lo + 2000.0);
    RegionFaces const faces = pitFaces(map);
    EXPECT_TRUE(faces.quads.empty());
    EXPECT_TRUE(faces.triangles.empty());
    EXPECT_TRUE(buildRegionWallMesh(map).vertices.empty());
}

// --- smoke: floor, walls and terrain meet ---------------------------------------------------

double pointSegmentDistance(std::array<double, 3> p, std::array<double, 3> a,
                            std::array<double, 3> b) {
    std::array<double, 3> d{};
    std::array<double, 3> w{};
    double dd = 0.0;
    double t = 0.0;
    for (int i = 0; i < 3; ++i) {
        d[i] = b[i] - a[i];
        w[i] = p[i] - a[i];
        dd += d[i] * d[i];
        t += w[i] * d[i];
    }
    t = dd > 0.0 ? std::clamp(t / dd, 0.0, 1.0) : 0.0;
    double s = 0.0;
    for (int i = 0; i < 3; ++i) s += (w[i] - t * d[i]) * (w[i] - t * d[i]);
    return std::sqrt(s);
}

std::array<double, 3> toD(std::array<float, 3> const& p) { return {p[0], p[1], p[2]}; }

bool inFloor(std::vector<CapTriangle> const& floor, XY p) {
    for (CapTriangle const& t : floor) {
        XY const a = planOf(t.position[0]);
        XY const b = planOf(t.position[1]);
        XY const c = planOf(t.position[2]);
        if (cross2d(a, b, p) >= 0.0 && cross2d(b, c, p) >= 0.0 && cross2d(c, a, p) >= 0.0) {
            return true;
        }
    }
    return false;
}

TEST(VoidSpanSmokeTest, FloorWallsAndTerrainMeetWithoutAGap) {
    GameMap const map = slopedPitMap(k_pit_lo_mm, pitHiMm());
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    RegionFaces const faces = pitFaces(map);
    ASSERT_FALSE(buildRegionWallMesh(map).vertices.empty());

    using Seg = std::array<std::array<double, 3>, 2>;
    std::vector<Seg> rims;
    for (WallQuad const& q : faces.quads) rims.push_back({toD(q.position[0]), toD(q.position[1])});
    for (Tri const& t : layerTriangles(chunks, 0)) {
        for (int k = 0; k < 3; ++k) rims.push_back({toD(t[k]), toD(t[(k + 1) % 3])});
    }
    std::vector<CapTriangle> floor;
    for (CapTriangle const& t : faces.triangles) {
        if (t.nz > 0.0f) floor.push_back(t);
    }
    ASSERT_FALSE(floor.empty());

    std::size_t boundary_edges = 0;
    for (CapTriangle const& t : floor) {
        for (int k = 0; k < 3; ++k) {
            std::array<double, 3> const a = toD(t.position[k]);
            std::array<double, 3> const b = toD(t.position[(k + 1) % 3]);
            double const len = std::hypot(b[0] - a[0], b[1] - a[1]);
            if (len < 0.1) continue;
            // The floor lies left of each CCW edge; probe 0.5 mm to its right.
            XY const mid{(a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0};
            XY const right{mid.x + (b[1] - a[1]) / len * 0.5, mid.y - (b[0] - a[0]) / len * 0.5};
            if (inFloor(floor, right)) continue;
            ++boundary_edges;
            for (std::array<double, 3> const& p :
                 {a, b, std::array<double, 3>{mid.x, mid.y, (a[2] + b[2]) / 2.0}}) {
                double best = inf();
                for (Seg const& s : rims)
                    best = std::min(best, pointSegmentDistance(p, s[0], s[1]));
                EXPECT_LT(best, 0.1) << "floor boundary point (" << p[0] << ", " << p[1] << ", "
                                     << p[2] << ") meets neither a wall nor the terrain";
            }
        }
    }
    EXPECT_GT(boundary_edges, 0u);
}

// --- no T-junction at the span loop's vertices ----------------------------------------------

void addSpanCircle(GameMap* map, double z_min_mm, double z_max_mm) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = RegionSign::k_void;
    r.extent = RegionExtent::k_z_span;
    r.z_min_mm = z_min_mm;
    r.z_max_mm = z_max_mm;
    r.center_x_mm = 300.0;
    r.center_y_mm = -200.0;
    r.radius_mm = 3300.0;
    map->regions.push_back(r);
}

using CutTest = std::function<bool(XY)>;
using CellKey = std::pair<long, long>;

constexpr CellKey k_self_and_neighbours[] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};

// Cells (lattice origin `origin_mm`) whose closed square holds a sampled point of the cut: an
// under-estimate of the header's span-cut cells, so no pair is wrongly judged span-near.
std::set<CellKey> spanCutCells(long cells, double origin_mm, CutTest const& in_cut) {
    std::set<CellKey> out;
    constexpr int k_s = 40;
    for (long cx = 0; cx < cells; ++cx) {
        for (long cy = 0; cy < cells; ++cy) {
            bool hit = false;
            for (int i = 0; i <= k_s && !hit; ++i) {
                for (int j = 0; j <= k_s && !hit; ++j) {
                    hit = in_cut(
                        {origin_mm + (static_cast<double>(cx) + i / double{k_s}) * k_cell_mm,
                         origin_mm + (static_cast<double>(cy) + j / double{k_s}) * k_cell_mm});
                }
            }
            if (hit) out.insert({cx, cy});
        }
    }
    return out;
}

// The header's watertight promise: among drawn triangles of `layer` in one cell or two
// edge-sharing cells, one of them span-near, no corner of one lies within 1e-3 mm of an edge of
// the other farther than 1e-2 mm from that edge's ends.
void expectWatertightSpanCut(std::vector<TerrainChunk> const& chunks, std::size_t layer, long cells,
                             double origin_mm, CutTest const& in_cut) {
    std::set<CellKey> const cut = spanCutCells(cells, origin_mm, in_cut);
    ASSERT_FALSE(cut.empty());
    auto const near = [&](CellKey c) {
        for (CellKey const d : k_self_and_neighbours) {
            if (cut.contains({c.first + d.first, c.second + d.second})) return true;
        }
        return false;
    };
    std::map<CellKey, std::vector<Tri>> by_cell;
    for (Tri const& t : layerTriangles(chunks, layer)) {
        XY const c = centroid(t);
        by_cell[{static_cast<long>(std::floor((c.x - origin_mm) / k_cell_mm)),
                 static_cast<long>(std::floor((c.y - origin_mm) / k_cell_mm))}]
            .push_back(t);
    }
    std::size_t junctions = 0;
    std::size_t pairs = 0;
    for (auto const& [cell, tris] : by_cell) {
        for (CellKey const d : k_self_and_neighbours) {
            CellKey const other{cell.first + d.first, cell.second + d.second};
            auto const it = by_cell.find(other);
            if (it == by_cell.end() || (!near(cell) && !near(other))) continue;
            for (Tri const& t : tris) {
                for (Tri const& u : it->second) {
                    ++pairs;
                    for (std::array<float, 3> const& corner : t) {
                        std::array<double, 3> const p = toD(corner);
                        for (int k = 0; k < 3; ++k) {
                            std::array<double, 3> const a = toD(u[k]);
                            std::array<double, 3> const b = toD(u[(k + 1) % 3]);
                            if (pointSegmentDistance(p, a, a) <= 1e-2 ||
                                pointSegmentDistance(p, b, b) <= 1e-2 ||
                                pointSegmentDistance(p, a, b) >= 1e-3) {
                                continue;
                            }
                            if (++junctions <= 5) {
                                ADD_FAILURE() << "T-junction: corner (" << p[0] << ", " << p[1]
                                              << ") on edge (" << a[0] << ", " << a[1] << ")-("
                                              << b[0] << ", " << b[1] << ")";
                            }
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(pairs, 0u);
    EXPECT_EQ(junctions, 0u);
}

bool inCircle(XY p, double cx, double cy, double r) { return std::hypot(p.x - cx, p.y - cy) < r; }

TEST(VoidSpanTerrainTest, TheTerrainBesideASpanCutHasNoTJunction) {
    double const hi = pitHiMm();
    {
        SCOPED_TRACE("polygon");
        GameMap const map = slopedPitMap(k_pit_lo_mm, hi);
        expectWatertightSpanCut(buildTerrainChunks(map), 0, k_n - 1, -8000.0, [&](XY p) {
            double const h = slopeMm(p.x);
            return depthInside(p, pitPolygon()) > 0.0 && h > k_pit_lo_mm && h < hi;
        });
    }
    {
        SCOPED_TRACE("circle");
        GameMap map = slopedPitMap(k_pit_lo_mm, hi, /*with_region=*/false);
        addSpanCircle(&map, k_pit_lo_mm, hi);
        buildRegionIndex(&map);
        expectWatertightSpanCut(buildTerrainChunks(map), 0, k_n - 1, -8000.0, [&](XY p) {
            double const h = slopeMm(p.x);
            return inCircle(p, 300.0, -200.0, 3300.0) && h > k_pit_lo_mm && h < hi;
        });
    }
}

// A circle of radius 2750 at (0, 20000) on z = 0.25 x with 2 m cells, like a carved slope.
TEST(VoidSpanTerrainTest, ACarvedSlopeCircleHasNoTJunction) {
    constexpr std::uint32_t k_big = 25;  // +-24 m
    constexpr double k_hi = 2000.0;
    for (double const lo : {-300.0, -1000.0}) {
        SCOPED_TRACE(lo);
        GameMap map;
        map_fixtures_detail::initExtent(&map, k_big, k_big, k_cell_mm);
        map.layers.push_back(map_fixtures_detail::buildLayer(
            k_big, k_big, k_cell_mm, [](double x, double) { return 0.25 * x; }));
        Region r;
        r.shape = RegionShape::k_circle;
        r.sign = RegionSign::k_void;
        r.extent = RegionExtent::k_z_span;
        r.z_min_mm = lo;
        r.z_max_mm = k_hi;
        r.center_y_mm = 20'000.0;
        r.radius_mm = 2750.0;
        map.regions.push_back(r);
        buildRegionIndex(&map);
        expectWatertightSpanCut(buildTerrainChunks(map), 0, k_big - 1, -24'000.0, [&](XY p) {
            double const h = 0.25 * p.x;
            return inCircle(p, 0.0, 20'000.0, 2750.0) && h > lo && h < k_hi;
        });
    }
}

// --- walls against rock on a two-layer map --------------------------------------------------

TEST(VoidSpanWallTest, WallsFollowEachRockIntervalOfATwoLayerColumn) {
    // The sloped ground, a flat ceiling at 6 m and nothing above it: rock below the ground and
    // above the ceiling. The span reaches from 500 mm into the rock above the ceiling.
    constexpr double k_ceiling = 6000.0;
    constexpr double k_hi = 7000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell_mm, [](double x, double) { return slopeMm(x); }));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                         [](double, double) { return k_ceiling; }));
    addSpanPolygon(&map, pitPolygon(), k_pit_lo_mm, k_hi);
    buildRegionIndex(&map);
    RegionFaces const faces = pitFaces(map);
    bool ground_wall = false;
    bool ceiling_wall = false;
    for (WallQuad const& q : faces.quads) {
        bool const upper = q.position[0][2] > k_ceiling - 1.0 && q.position[1][2] > k_ceiling - 1.0;
        for (int const k : {0, 1}) {
            int const top = k == 0 ? 3 : 2;
            XY const p = planOf(q.position[k]);
            if (upper) {
                EXPECT_NEAR(q.position[k][2], k_ceiling, 0.05);
                EXPECT_NEAR(q.position[top][2], k_hi, 0.05);
            } else {
                EXPECT_NEAR(q.position[k][2], k_pit_lo_mm, 0.05);
                EXPECT_NEAR(q.position[top][2], std::max(surfaceMm(map, p.x, p.y), k_pit_lo_mm),
                            0.05);
            }
        }
        if (upper) {
            ceiling_wall = true;
        } else {
            ground_wall = true;
        }
    }
    EXPECT_TRUE(ground_wall);
    EXPECT_TRUE(ceiling_wall);
}

}  // namespace
}  // namespace unbound::render3d
