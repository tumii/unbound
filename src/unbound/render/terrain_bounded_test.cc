// A bounded layer pair (MapLayer::pair_bounded) in the terrain mesh (buildTerrainChunks) and the
// shading range (heightRangeMm): the pair's two layers are drawn exactly over the union of their
// footprint loop polygons minus every shaft polygon, read only their samples in use, and leave
// every other layer as it is without the flag. Coverage is checked at plan points away from every
// loop; counts are never asserted.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {
namespace {

using region_geometry_detail::pointInPolygonClosed;
using region_geometry_detail::segmentSegmentDistance;
using region_geometry_detail::Vec2;

using Poly = std::vector<RegionPoint>;

// --- fixture -----------------------------------------------------------------
//
// 17x17 samples 2 m apart (+-16 m). Hilly ground near 0, a hilly pair 1..2 (underside about 3 m,
// top 1.5 m above it) at every sample the pair uses; every other sample of the pair holds a
// recognisable wrong value (a low underside and a very high top).

constexpr std::uint32_t k_n = 17;
constexpr double k_cell_mm = 2000.0;
constexpr double k_half_mm = (k_n - 1) * k_cell_mm / 2.0;
constexpr double k_wrong_underside_mm = 500.0;
constexpr double k_wrong_top_mm = 20'000.0;

double groundMm(double x, double y) { return 200.0 * std::sin(x / 3100.0) * std::cos(y / 2700.0); }
double undersideMm(double x, double y) {
    return 3000.0 + 400.0 * std::sin(x / 2300.0) + 300.0 * std::cos(y / 1700.0);
}
double topMm(double x, double y) {
    return undersideMm(x, y) + 1500.0 + 200.0 * std::sin(y / 2900.0);
}

double latticeMm(std::uint32_t i) { return static_cast<double>(i) * k_cell_mm - k_half_mm; }

std::size_t sampleIndex(std::uint32_t ix, std::uint32_t iy) {
    return static_cast<std::size_t>(iy) * k_n + ix;
}

// Ground and the pair 1..2, unflagged, with no regions.
GameMap baseMap(std::size_t layers = 3) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, groundMm));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, undersideMm));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, topMm));
    if (layers == 5) {
        map.layers.push_back(map_fixtures_detail::buildLayer(
            k_n, k_n, k_cell_mm, [](double x, double y) { return 9000.0 + 0.0 * x + 0.0 * y; }));
        map.layers.push_back(map_fixtures_detail::buildLayer(
            k_n, k_n, k_cell_mm, [](double x, double) { return 10'000.0 + 0.05 * x; }));
    }
    return map;
}

Region gapRegion(RegionSign sign) {
    Region r;
    r.sign = sign;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 1;
    return r;
}

void addPolygon(GameMap* map, Poly const& points, RegionSign sign = RegionSign::k_solid) {
    Region r = gapRegion(sign);
    r.shape = RegionShape::k_polygon;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = static_cast<std::uint32_t>(points.size());
    map->region_points.insert(map->region_points.end(), points.begin(), points.end());
    map->regions.push_back(r);
}

void addSquare(GameMap* map, double x0, double y0, double x1, double y1,
               RegionSign sign = RegionSign::k_solid) {
    addPolygon(map, {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}, sign);
}

void addCircle(GameMap* map, double cx, double cy, double radius,
               RegionSign sign = RegionSign::k_solid) {
    Region r = gapRegion(sign);
    r.shape = RegionShape::k_circle;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius;
    map->regions.push_back(r);
}

void addWall(GameMap* map, double ax, double ay, double bx, double by, double half_width) {
    Region r = gapRegion(RegionSign::k_solid);
    r.shape = RegionShape::k_wall;
    r.ax_mm = ax;
    r.ay_mm = ay;
    r.bx_mm = bx;
    r.by_mm = by;
    r.half_width_mm = half_width;
    map->regions.push_back(r);
}

Poly rotatedSquare(double cx, double cy, double side, double angle) {
    double const h = side / 2.0;
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    Poly out;
    for (Vec2 const p : {Vec2{-h, -h}, Vec2{h, -h}, Vec2{h, h}, Vec2{-h, h}}) {
        out.push_back({cx + p.x * c - p.y * s, cy + p.x * s + p.y * c});
    }
    return out;
}

// Indexes the regions, then writes `underside` / `top` into every sample of layers 1 and 2 the
// pair does not use (pairSampleInUse on the flagged map).
void spoilUnusedSamples(GameMap* map, double underside, double top) {
    buildRegionIndex(map);
    bool const flagged = map->layers[1].pair_bounded;
    map->layers[1].pair_bounded = true;
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            if (pairSampleInUse(*map, 1, ix, iy)) continue;
            map->layers[1].heights_m[sampleIndex(ix, iy)] = static_cast<float>(underside / 1000.0);
            map->layers[2].heights_m[sampleIndex(ix, iy)] = static_cast<float>(top / 1000.0);
        }
    }
    map->layers[1].pair_bounded = flagged;
}

// `add` places the regions; the result is flagged, indexed and has its unused samples wrong.
GameMap boundedMap(std::function<void(GameMap*)> const& add, std::size_t layers = 3) {
    GameMap map = baseMap(layers);
    map.layers[1].pair_bounded = true;
    add(&map);
    spoilUnusedSamples(&map, k_wrong_underside_mm, k_wrong_top_mm);
    return map;
}

GameMap unflagged(GameMap map) {
    map.layers[1].pair_bounded = false;
    return map;
}

// --- mesh reading ------------------------------------------------------------

using Tri = std::array<TerrainVertex, 3>;

std::vector<Tri> layerTriangles(std::vector<TerrainChunk> const& chunks, std::size_t layer) {
    std::vector<Tri> out;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != layer) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            out.push_back({chunk.vertices[chunk.indices[t]], chunk.vertices[chunk.indices[t + 1]],
                           chunk.vertices[chunk.indices[t + 2]]});
        }
    }
    return out;
}

double planTwiceArea(Tri const& t) {
    double const ux = static_cast<double>(t[1].position[0]) - t[0].position[0];
    double const uy = static_cast<double>(t[1].position[1]) - t[0].position[1];
    double const vx = static_cast<double>(t[2].position[0]) - t[0].position[0];
    double const vy = static_cast<double>(t[2].position[1]) - t[0].position[1];
    return ux * vy - uy * vx;
}

// The signed distance of `p` from the edge a -> b, positive on the left (inside of a CCW
// triangle).
double edgeSide(Vec2 a, Vec2 b, Vec2 p) {
    double const len = std::hypot(b.x - a.x, b.y - a.y);
    if (len == 0.0) return 0.0;
    return ((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x)) / len;
}

// Minimum distance of `p` to the triangle's edges with sign: positive strictly inside.
double insideDepth(Tri const& t, Vec2 p) {
    Vec2 const a{t[0].position[0], t[0].position[1]};
    Vec2 const b{t[1].position[0], t[1].position[1]};
    Vec2 const c{t[2].position[0], t[2].position[1]};
    return std::min({edgeSide(a, b, p), edgeSide(b, c, p), edgeSide(c, a, p)});
}

// Every chunk of `layer` in order, compared field by field.
void expectLayerIdentical(std::vector<TerrainChunk> const& a, std::vector<TerrainChunk> const& b,
                          std::size_t layer) {
    std::vector<TerrainChunk const*> ca;
    std::vector<TerrainChunk const*> cb;
    for (TerrainChunk const& c : a) {
        if (c.layer == layer) ca.push_back(&c);
    }
    for (TerrainChunk const& c : b) {
        if (c.layer == layer) cb.push_back(&c);
    }
    ASSERT_EQ(ca.size(), cb.size()) << "layer " << layer;
    for (std::size_t i = 0; i < ca.size(); ++i) {
        EXPECT_EQ(ca[i]->indices, cb[i]->indices) << "layer " << layer << " chunk " << i;
        ASSERT_EQ(ca[i]->vertices.size(), cb[i]->vertices.size());
        for (std::size_t v = 0; v < ca[i]->vertices.size(); ++v) {
            EXPECT_EQ(ca[i]->vertices[v].position, cb[i]->vertices[v].position);
            EXPECT_EQ(ca[i]->vertices[v].normal, cb[i]->vertices[v].normal);
        }
        EXPECT_EQ(ca[i]->min_x_mm, cb[i]->min_x_mm);
        EXPECT_EQ(ca[i]->max_x_mm, cb[i]->max_x_mm);
        EXPECT_EQ(ca[i]->min_y_mm, cb[i]->min_y_mm);
        EXPECT_EQ(ca[i]->max_y_mm, cb[i]->max_y_mm);
    }
}

void expectMeshIdentical(std::vector<TerrainChunk> const& a, std::vector<TerrainChunk> const& b,
                         std::size_t layers) {
    for (std::size_t l = 0; l < layers; ++l) expectLayerIdentical(a, b, l);
}

// --- the drawn area as the Doxygen states it ---------------------------------

Poly loopPolygon(GameMap const& map, Region const& r) {
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, 300.0);
    Poly poly;
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        poly.push_back({loop[i].x_mm.numerical_value_in(mm), loop[i].y_mm.numerical_value_in(mm)});
    }
    return poly;
}

struct Clips {
    std::vector<Poly> keep;    // footprint polygons of the pair
    std::vector<Poly> shafts;  // shaft polygons
};

Clips clipsOfPair(GameMap const& map) {
    Clips out;
    for (Region const& r : map.regions) {
        if (r.base_layer != 1 || r.extent != RegionExtent::k_layer_gap) continue;
        Poly poly = loopPolygon(map, r);
        if (poly.empty()) continue;
        if (r.sign == RegionSign::k_void) {
            out.shafts.push_back(std::move(poly));
        } else if (isBoundedPairFootprint(map, r)) {
            out.keep.push_back(std::move(poly));
        }
    }
    return out;
}

double distanceToPolygon(Vec2 p, Poly const& poly) {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < poly.size(); ++i) {
        Vec2 const a{poly[i].x_mm, poly[i].y_mm};
        Vec2 const b{poly[(i + 1) % poly.size()].x_mm, poly[(i + 1) % poly.size()].y_mm};
        best = std::min(best, segmentSegmentDistance(p, p, a, b));
    }
    return best;
}

// Plan points across the map (off the lattice), more than 1 mm from every loop polygon and from
// the map's border, each tested against the triangles of layers 1 and 2: in exactly one when in
// the drawn area, in none otherwise.
void expectCoverage(GameMap const& map) {
    Clips const clips = clipsOfPair(map);
    ASSERT_FALSE(clips.keep.empty());
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 4);
    std::vector<Poly> all = clips.keep;
    all.insert(all.end(), clips.shafts.begin(), clips.shafts.end());
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        SCOPED_TRACE(testing::Message() << "layer " << layer);
        std::vector<Tri> const tris = layerTriangles(chunks, layer);
        ASSERT_FALSE(tris.empty());
        int failures = 0;
        for (double y = -k_half_mm + 37.3; y < k_half_mm && failures < 10; y += 211.7) {
            for (double x = -k_half_mm + 53.1; x < k_half_mm && failures < 10; x += 197.3) {
                Vec2 const p{x, y};
                if (k_half_mm - std::abs(x) <= 1.0 || k_half_mm - std::abs(y) <= 1.0) continue;
                bool near_loop = false;
                for (Poly const& poly : all)
                    near_loop = near_loop || distanceToPolygon(p, poly) <= 1.0;
                if (near_loop) continue;
                bool in_keep = false;
                for (Poly const& poly : clips.keep)
                    in_keep = in_keep || pointInPolygonClosed(p, poly);
                bool in_shaft = false;
                for (Poly const& poly : clips.shafts) {
                    in_shaft = in_shaft || pointInPolygonClosed(p, poly);
                }
                bool const drawn = in_keep && !in_shaft;
                int strictly = 0;  // strictly inside, by more than float noise
                int touching = 0;  // inside or on an edge
                for (Tri const& t : tris) {
                    double const d = insideDepth(t, p);
                    if (d > 1e-3) ++strictly;
                    if (d > -1e-3) ++touching;
                }
                bool const ok = drawn ? (touching >= 1 && strictly <= 1) : touching == 0;
                if (!ok) ++failures;
                EXPECT_TRUE(ok) << "point " << x << "," << y << (drawn ? " drawn" : " not drawn")
                                << ": strictly in " << strictly << ", touching " << touching;
            }
        }
    }
}

struct ShapeCase {
    char const* name;
    std::function<void(GameMap*)> add;
};

std::vector<ShapeCase> coverageCases() {
    return {
        {"square off the lattice",
         [](GameMap* m) { addSquare(m, -5300.0, -5300.0, 5300.0, 5300.0); }},
        {"square on lattice lines",
         [](GameMap* m) { addSquare(m, -6000.0, -6000.0, 6000.0, 6000.0); }},
        {"circle", [](GameMap* m) { addCircle(m, 700.0, -300.0, 5300.0); }},
        {"wall", [](GameMap* m) { addWall(m, -6000.0, -1000.0, 5000.0, 2000.0, 1700.0); }},
        {"oblique polygon",
         [](GameMap* m) { addPolygon(m, rotatedSquare(300.0, -200.0, 8000.0, 0.4)); }},
        {"concave polygon",
         [](GameMap* m) {
             addPolygon(m, {{-7300.0, -7300.0},
                            {5300.0, -7300.0},
                            {5300.0, -2700.0},
                            {-2700.0, -2700.0},
                            {-2700.0, 6300.0},
                            {-7300.0, 6300.0}});
         }},
        {"two overlapping footprints",
         [](GameMap* m) {
             addSquare(m, -7300.0, -5300.0, 1300.0, 3300.0);
             addSquare(m, -1300.0, -3300.0, 7300.0, 5300.0);
         }},
        {"two disjoint footprints",
         [](GameMap* m) {
             addSquare(m, -11'300.0, -4300.0, -3700.0, 4300.0);
             addCircle(m, 8000.0, 2000.0, 3300.0);
         }},
        {"shaft inside a footprint",
         [](GameMap* m) {
             addSquare(m, -5300.0, -5300.0, 5300.0, 5300.0);
             addCircle(m, 500.0, 300.0, 2300.0, RegionSign::k_void);
         }},
        {"shaft across a footprint's border",
         [](GameMap* m) {
             addSquare(m, -5300.0, -5300.0, 5300.0, 5300.0);
             addCircle(m, 5300.0, 0.0, 2700.0, RegionSign::k_void);
         }},
        {"footprint wholly inside one cell",
         [](GameMap* m) { addSquare(m, 500.0, 300.0, 1500.0, 1700.0); }},
        {"footprint reaching the map's border",
         [](GameMap* m) { addSquare(m, 8300.0, -4300.0, 16'000.0, 4300.0); }},
    };
}

// --- buildTerrainChunks: coverage --------------------------------------------

TEST(TerrainBoundedPair, PairLayersCoverExactlyTheFootprintsMinusShafts) {
    for (ShapeCase const& c : coverageCases()) {
        SCOPED_TRACE(c.name);
        expectCoverage(boundedMap(c.add));
    }
}

TEST(TerrainBoundedPair, PairWithoutFootprintDrawsNeitherLayer) {
    for (bool const with_shaft : {false, true}) {
        SCOPED_TRACE(with_shaft ? "with a shaft" : "no region");
        GameMap const map = boundedMap([with_shaft](GameMap* m) {
            if (with_shaft) addCircle(m, 0.0, 0.0, 3300.0, RegionSign::k_void);
        });
        std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 4);
        EXPECT_FALSE(layerTriangles(chunks, 0).empty());
        for (TerrainChunk const& chunk : chunks) EXPECT_EQ(chunk.layer, 0u);
    }
}

TEST(TerrainBoundedPair, UnflaggedFootprintsLeaveTheMeshAsWithoutThem) {
    for (ShapeCase const& c : coverageCases()) {
        SCOPED_TRACE(c.name);
        GameMap with = baseMap();
        c.add(&with);
        // Keep only the shafts in the reference.
        GameMap without = baseMap();
        for (Region const& r : with.regions) {
            if (r.sign == RegionSign::k_void) {
                Region copy = r;
                if (r.shape == RegionShape::k_polygon) {
                    copy.first_point = static_cast<std::uint32_t>(without.region_points.size());
                    without.region_points.insert(
                        without.region_points.end(), with.region_points.begin() + r.first_point,
                        with.region_points.begin() + r.first_point + r.point_count);
                }
                without.regions.push_back(copy);
            }
        }
        buildRegionIndex(&with);
        buildRegionIndex(&without);
        expectMeshIdentical(buildTerrainChunks(with, 4), buildTerrainChunks(without, 4), 3);
    }
}

TEST(TerrainBoundedPair, OtherLayersAreTheSameWithTheFlagOnAndOff) {
    for (ShapeCase const& c : coverageCases()) {
        SCOPED_TRACE(c.name);
        GameMap const on = boundedMap(c.add, 5);
        std::vector<TerrainChunk> const on_chunks = buildTerrainChunks(on, 4);
        std::vector<TerrainChunk> const off_chunks = buildTerrainChunks(unflagged(on), 4);
        expectLayerIdentical(on_chunks, off_chunks, 0);
        expectLayerIdentical(on_chunks, off_chunks, 3);
        expectLayerIdentical(on_chunks, off_chunks, 4);
        EXPECT_FALSE(layerTriangles(on_chunks, 3).empty());
    }
}

// --- buildTerrainChunks: samples in use --------------------------------------

TEST(TerrainBoundedPair, NoVertexCarriesAnUnusedSamplesHeight) {
    for (ShapeCase const& c : coverageCases()) {
        SCOPED_TRACE(c.name);
        std::vector<TerrainChunk> const chunks = buildTerrainChunks(boundedMap(c.add), 4);
        for (TerrainChunk const& chunk : chunks) {
            if (chunk.layer == 0) continue;
            for (TerrainVertex const& v : chunk.vertices) {
                EXPECT_GT(std::abs(v.position[2] - k_wrong_underside_mm), 100.0);
                EXPECT_GT(std::abs(v.position[2] - k_wrong_top_mm), 100.0);
            }
        }
    }
}

TEST(TerrainBoundedPair, ChangingUnusedSamplesLeavesTheMeshIdentical) {
    double const nan = std::numeric_limits<double>::quiet_NaN();
    for (ShapeCase const& c : coverageCases()) {
        SCOPED_TRACE(c.name);
        GameMap const map = boundedMap(c.add);
        std::vector<TerrainChunk> const reference = buildTerrainChunks(map, 4);
        for (auto const& [underside, top] :
             {std::pair{1200.0, 15'000.0}, std::pair{-3000.0, 2000.0}, std::pair{nan, nan}}) {
            GameMap changed = map;
            spoilUnusedSamples(&changed, underside, top);
            expectMeshIdentical(reference, buildTerrainChunks(changed, 4), 3);
        }
    }
}

// --- buildTerrainChunks: seam and triangle properties ------------------------

TEST(TerrainBoundedPair, AxisAlignedSquareLoopVerticesAreTerrainVertices) {
    for (ShapeCase const& c :
         {coverageCases()[0], coverageCases()[1]}) {  // the two axis-aligned squares
        SCOPED_TRACE(c.name);
        GameMap const map = boundedMap(c.add);
        std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 4);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, map.regions[0], 300.0);
        ASSERT_FALSE(loop.empty());
        for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
            for (BoundaryLoopVertex const& lv : loop) {
                double const x = lv.x_mm.numerical_value_in(mm);
                double const y = lv.y_mm.numerical_value_in(mm);
                double const z = (layer == 1 ? lv.z_bottom_mm : lv.z_top_mm).numerical_value_in(mm);
                bool found = false;
                for (TerrainChunk const& chunk : chunks) {
                    if (chunk.layer != layer) continue;
                    for (TerrainVertex const& v : chunk.vertices) {
                        if (std::hypot(v.position[0] - x, v.position[1] - y) <= 0.01 &&
                            std::abs(v.position[2] - z) <= 0.05) {
                            found = true;
                        }
                    }
                }
                EXPECT_TRUE(found) << "layer " << layer << " loop vertex " << x << "," << y;
            }
        }
    }
}

TEST(TerrainBoundedPair, TrianglesAreCounterClockwiseAboveTheSliverThresholdInTheirBounds) {
    for (ShapeCase const& c : coverageCases()) {
        SCOPED_TRACE(c.name);
        std::vector<TerrainChunk> const chunks = buildTerrainChunks(boundedMap(c.add), 4);
        for (TerrainChunk const& chunk : chunks) {
            for (TerrainVertex const& v : chunk.vertices) {
                EXPECT_GE(v.position[0], chunk.min_x_mm);
                EXPECT_LE(v.position[0], chunk.max_x_mm);
                EXPECT_GE(v.position[1], chunk.min_y_mm);
                EXPECT_LE(v.position[1], chunk.max_y_mm);
            }
        }
        for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
            for (Tri const& t : layerTriangles(chunks, layer)) EXPECT_GT(planTwiceArea(t), 1.0);
        }
    }
}

// --- heightRangeMm -----------------------------------------------------------

// The range over layer 0 and, when `pair_counts` says so, the pair's samples it selects.
HeightRangeMm referenceRange(GameMap const& map,
                             std::function<bool(std::uint32_t, std::uint32_t)> const& pair_counts) {
    float lo = std::numeric_limits<float>::infinity();
    float hi = -std::numeric_limits<float>::infinity();
    for (std::size_t layer = 0; layer < map.layers.size(); ++layer) {
        for (std::uint32_t iy = 0; iy < k_n; ++iy) {
            for (std::uint32_t ix = 0; ix < k_n; ++ix) {
                if ((layer == 1 || layer == 2) && !pair_counts(ix, iy)) continue;
                float const h = map.layers[layer].heights_m[sampleIndex(ix, iy)] * 1000.0f;
                if (!std::isfinite(h)) continue;
                lo = std::min(lo, h);
                hi = std::max(hi, h);
            }
        }
    }
    return {lo, hi};
}

void expectRange(HeightRangeMm got, HeightRangeMm want) {
    EXPECT_NEAR(got.min_mm, want.min_mm, 0.01);
    EXPECT_NEAR(got.max_mm, want.max_mm, 0.01);
}

TEST(HeightRangeMmBounded, IsTheRangeOverLayerZeroAndThePairsSamplesInUse) {
    for (ShapeCase const& c : coverageCases()) {
        SCOPED_TRACE(c.name);
        GameMap const map = boundedMap(c.add);
        HeightRangeMm const got = heightRangeMm(map);
        expectRange(got, referenceRange(map, [&map](std::uint32_t ix, std::uint32_t iy) {
                        return pairSampleInUse(map, 1, ix, iy);
                    }));
        EXPECT_LT(got.max_mm, k_wrong_top_mm);
    }
}

TEST(HeightRangeMmBounded, UnchangedWhenUnusedSamplesChange) {
    GameMap const map = boundedMap(coverageCases()[0].add);
    HeightRangeMm const reference = heightRangeMm(map);
    for (auto const& [underside, top] :
         {std::pair{-9000.0, 90'000.0}, std::pair{std::numeric_limits<double>::quiet_NaN(), 0.0}}) {
        GameMap changed = map;
        spoilUnusedSamples(&changed, underside, top);
        HeightRangeMm const got = heightRangeMm(changed);
        EXPECT_EQ(got.min_mm, reference.min_mm);
        EXPECT_EQ(got.max_mm, reference.max_mm);
    }
}

TEST(HeightRangeMmBounded, UnusedSamplesCountWithTheFlagOff) {
    GameMap const map = unflagged(boundedMap(coverageCases()[0].add));
    expectRange(heightRangeMm(map),
                referenceRange(map, [](std::uint32_t, std::uint32_t) { return true; }));
    EXPECT_NEAR(heightRangeMm(map).max_mm, k_wrong_top_mm, 0.01);
}

TEST(HeightRangeMmBounded, PairWithoutFootprintContributesNothing) {
    GameMap const map = boundedMap([](GameMap*) {});
    expectRange(heightRangeMm(map),
                referenceRange(map, [](std::uint32_t, std::uint32_t) { return false; }));
}

}  // namespace
}  // namespace unbound::render3d
