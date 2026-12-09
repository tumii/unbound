/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/jet_clearance.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"

// clearanceAlong's contract: march from start_mm along a unit
// direction, probe_mm then in step_mm strides out to range_mm, and report the first sample (map
// terrain, a region, or a structure) that reads solid. Terrain/region cases use the shared
// world-doctrine fixtures (testing/map_fixtures.hpp); structure cases build their own tiny map.
namespace unbound {
namespace {

// A single flat layer at z=0 over a wide extent -- ground solid at and below z=0, open air
// above. Matches the flat-map convention other packages' tests use (e.g.
// physics_world_test.cc's makeFlatTestMap).
GameMap wideFlatGroundMap() {
    GameMap map;
    map.width_m = 100.0;
    map.depth_m = 100.0;
    map.cell_size_m = 50.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    return map;
}

// Flat terrain far below (z=-100'000mm) so it never intervenes, plus one StructurePrimitive --
// for isolating a structure hit from the terrain solidIntervals path.
GameMap mapWithStructure(StructurePrimitive const& structure) {
    GameMap map;
    map.width_m = 100.0;
    map.depth_m = 100.0;
    map.cell_size_m = 50.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {-100'000.0f, -100'000.0f, -100'000.0f, -100'000.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    map.structures.push_back(structure);
    return map;
}

StructurePrimitive boxAt(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

}  // namespace

TEST(ClearanceAlongTest, StraightDownFromAboveFlatTerrainHitsAtTheGroundDistance) {
    GameMap const map = wideFlatGroundMap();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 1000.0);  // k=4, 4*250mm
}

TEST(ClearanceAlongTest, StartingJustAboveTheGroundHitsOnTheProbeSample) {
    GameMap const map = wideFlatGroundMap();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 20}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 0.0);
}

TEST(ClearanceAlongTest, CastingUpAwayFromTerrainNeverHits) {
    GameMap const map = wideFlatGroundMap();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{0, 0, 1}, 3000.0, 250.0, 20.0);
    EXPECT_FALSE(hit.hit);
}

TEST(ClearanceAlongTest, FloorBeyondTheRangeIsNeverSampled) {
    GameMap const map = wideFlatGroundMap();
    // The ground is 3200mm below the start; the cast only reaches 3000mm (12 * 250mm).
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 3200}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 20.0);
    EXPECT_FALSE(hit.hit);
}

TEST(ClearanceAlongTest, ZeroProbeStartingExactlyOnTheSurfaceHitsAtZero) {
    GameMap const map = wideFlatGroundMap();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 0}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 0.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 0.0);
}

TEST(ClearanceAlongTest, HorizontalCastHitsABoxStructurePastItsNearFace) {
    // Near face of the box at x=600mm from the start; first sample beyond it is k=3 (750mm).
    GameMap const map = mapWithStructure(boxAt(1000, 0, 1000, 400, 1000, 1000));
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{1, 0, 0}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 750.0);
}

TEST(ClearanceAlongTest, HorizontalCastHitsAWedgeStructure) {
    // Centred at the origin, half_x == half_z: at local x=+half_x (the tall edge) the ramp
    // condition (local_z <= local_x*hz/hx) is satisfied for every local_z in [-half_z, half_z],
    // i.e. that whole edge is a full box cross-section -- so a cast along y fixed at world
    // x=+half_x, z=0 sees exactly the same near/far face behaviour as a plain box in y.
    StructurePrimitive wedge;
    wedge.kind = StructureKind::k_wedge;
    wedge.half_x_mm = 1000.0;
    wedge.half_y_mm = 1000.0;
    wedge.half_z_mm = 300.0;
    GameMap const map = mapWithStructure(wedge);
    // Near face at y=-1000mm, 600mm from the start; first sample past it is k=3 (750mm).
    ClearanceHit const hit = clearanceAlong(map, Vec3<double>{1000, -1600, 0},
                                            Vec3<double>{0, 1, 0}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 750.0);
}

TEST(ClearanceAlongTest, VerticalCastHitsAPipeStructure) {
    StructurePrimitive pipe;
    pipe.kind = StructureKind::k_arc;
    pipe.center_z_mm = 1000.0;  // axis at (0,0,1000)
    pipe.radius_mm = 1000.0;
    pipe.sweep_rad = std::numbers::pi / 2.0;
    pipe.length_mm = 4000.0;
    pipe.thickness_mm = 300.0;
    pipe.arc_concave = true;
    GameMap const map = mapWithStructure(pipe);
    // Starting exactly on the axis (the bore centre): straight down (angle 0, within the sweep)
    // reaches the inner (ride) shell after travelling exactly radius_mm.
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 1000.0);
}

// A solid region (halfHeightDivider's dividing wall, z in [0, 2500], |y| <= 200mm) hit by a
// horizontal cast crossing from outside its band into it.
TEST(ClearanceAlongTest, HitsASolidRegion) {
    GameMap const map = halfHeightDivider();
    ClearanceHit const hit = clearanceAlong(map, Vec3<double>{0, -1000, 1000},
                                            Vec3<double>{0, 1, 0}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 1000.0);
}

// flatSlabWithShaft's void shaft carves the roof slab out entirely at its centre column: a cast
// straight up through it, from below the slab to well above where the slab would have been,
// never finds a solid sample.
TEST(ClearanceAlongTest, ACarvedRegionColumnReadsAsAir) {
    GameMap const map = flatSlabWithShaft();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{0, 0, 1}, 6000.0, 250.0, 20.0);
    EXPECT_FALSE(hit.hit);
}

namespace {

// The structure-only march of clearanceAlong's contract, written against structureContainsPoint:
// for a map whose terrain lies far below every sample, the reference for any broad phase.
ClearanceHit referenceStructureMarch(std::vector<StructurePrimitive> const& structures,
                                     Vec3<double> const& start, Vec3<double> const& dir,
                                     double range_mm, double step_mm, double probe_mm) {
    auto solid = [&](double t) {
        Vec3<double> const p{start.x + dir.x * t, start.y + dir.y * t, start.z + dir.z * t};
        for (StructurePrimitive const& s : structures) {
            if (structureContainsPoint(s, p)) {
                return true;
            }
        }
        return false;
    };
    if (solid(probe_mm)) {
        return {true, 0.0};
    }
    auto const n = static_cast<int>(std::floor(range_mm / step_mm));
    for (int k = 1; k <= n; ++k) {
        if (solid(k * step_mm)) {
            return {true, k * step_mm};
        }
    }
    return {false, 0.0};
}

GameMap mapWithStructures(std::vector<StructurePrimitive> const& structures) {
    GameMap map = mapWithStructure(structures.front());
    map.structures = structures;
    return map;
}

// Boxes scattered well away from every ray these tests cast.
std::vector<StructurePrimitive> farBoxes() {
    std::vector<StructurePrimitive> boxes;
    for (int i = 0; i < 40; ++i) {
        double const x = -40'000.0 + 2000.0 * i;
        boxes.push_back(boxAt(x, 30'000.0, 1000.0, 500.0, 500.0, 500.0));
        boxes.push_back(boxAt(x, -30'000.0, 1000.0, 500.0, 500.0, 500.0));
        boxes.push_back(boxAt(x, 0.0, 30'000.0, 500.0, 500.0, 500.0));
    }
    return boxes;
}

StructurePrimitive yawedArc() {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_x_mm = 3000.0;
    s.center_z_mm = 1500.0;
    s.yaw_rad = 0.6;
    s.radius_mm = 1500.0;
    s.thickness_mm = 300.0;
    s.sweep_rad = std::numbers::pi;
    s.length_mm = 4000.0;
    s.arc_concave = true;
    s.arc_edge = ArcEdge::k_rounded;
    return s;
}

StructurePrimitive cornerBend() {
    StructurePrimitive s;
    s.kind = StructureKind::k_bend;
    s.center_x_mm = 3000.0;
    s.center_z_mm = 1500.0;
    s.yaw_rad = -0.4;
    s.radius_mm = 1200.0;
    s.thickness_mm = 300.0;
    s.sweep_rad = std::numbers::pi / 2.0;
    s.arc_concave = true;
    s.arc_edge = ArcEdge::k_rounded;
    s.bend_radius_mm = 2500.0;
    s.bend_rad = std::numbers::pi;
    return s;
}

void expectSameHit(ClearanceHit const& actual, ClearanceHit const& expected) {
    EXPECT_EQ(actual.hit, expected.hit);
    if (actual.hit && expected.hit) {
        EXPECT_DOUBLE_EQ(actual.distance_mm, expected.distance_mm);
    }
}

}  // namespace

TEST(ClearanceAlongTest, FarStructuresDoNotChangeTheHitOnTheOneOnTheRay) {
    StructurePrimitive const on_ray = boxAt(2000, 0, 1000, 300, 600, 600);
    std::vector<StructurePrimitive> many = farBoxes();
    many.push_back(on_ray);
    GameMap const crowded = mapWithStructures(many);
    GameMap const alone = mapWithStructure(on_ray);
    for (double z : {500.0, 1000.0, 1590.0}) {
        Vec3<double> const start{0, 0, z};
        ClearanceHit const expected =
            clearanceAlong(alone, start, Vec3<double>{1, 0, 0}, 6000.0, 250.0, 20.0);
        ASSERT_TRUE(expected.hit);
        expectSameHit(clearanceAlong(crowded, start, Vec3<double>{1, 0, 0}, 6000.0, 250.0, 20.0),
                      expected);
    }
}

TEST(ClearanceAlongTest, RaysGrazingAYawedArcAndABendMatchThePointMarch) {
    for (StructurePrimitive const& s : {yawedArc(), cornerBend()}) {
        std::vector<StructurePrimitive> const alone{s};
        std::vector<StructurePrimitive> crowded = farBoxes();
        crowded.push_back(s);
        GameMap const map_alone = mapWithStructures(alone);
        GameMap const map_crowded = mapWithStructures(crowded);
        int hits = 0;
        int misses = 0;
        // A fan of rays from one start sweeping across the structure, many of them grazing it.
        for (double angle = -0.9; angle <= 0.9; angle += 0.0137) {
            for (double pitch : {-0.35, -0.1, 0.0, 0.12, 0.4}) {
                Vec3<double> const dir{std::cos(pitch) * std::cos(angle),
                                       std::cos(pitch) * std::sin(angle), std::sin(pitch)};
                Vec3<double> const start{-1000.0, 0.0, 1500.0};
                ClearanceHit const expected =
                    referenceStructureMarch(alone, start, dir, 9000.0, 37.0, 11.0);
                (expected.hit ? hits : misses) += 1;
                expectSameHit(clearanceAlong(map_alone, start, dir, 9000.0, 37.0, 11.0), expected);
                expectSameHit(clearanceAlong(map_crowded, start, dir, 9000.0, 37.0, 11.0),
                              expected);
            }
        }
        EXPECT_GT(hits, 0);
        EXPECT_GT(misses, 0);
    }
}

TEST(ClearanceAlongTest, ShortAndLongMarchesReportTheFirstSolidSample) {
    // A box whose near face lies just before the last sample of each march.
    double const step = 250.0;
    Vec3<double> const start{0, 0, 1000};
    Vec3<double> const dir{1, 0, 0};
    for (int samples : {1, 2, 3, 5, 12}) {
        SCOPED_TRACE(samples);
        double const range = step * samples;
        std::vector<StructurePrimitive> const structures{
            boxAt(range + 500.0 - 10.0, 0, 1000, 500, 500, 500)};
        GameMap const map = mapWithStructures(structures);
        ClearanceHit const expected =
            referenceStructureMarch(structures, start, dir, range, step, 20.0);
        ASSERT_TRUE(expected.hit);
        expectSameHit(clearanceAlong(map, start, dir, range, step, 20.0), expected);
        // Just short of that last sample: the reference finds nothing, and so must the march.
        double const shorter = range - step + 1.0;
        ClearanceHit const short_expected =
            referenceStructureMarch(structures, start, dir, shorter, step, 20.0);
        if (samples > 1) {
            EXPECT_FALSE(short_expected.hit);
        }
        expectSameHit(clearanceAlong(map, start, dir, shorter, step, 20.0), short_expected);
    }
}

TEST(ClearanceAlongTest, ConcurrentCallsOnOneMapGiveTheSingleThreadResults) {
    std::vector<StructurePrimitive> structures = farBoxes();
    structures.push_back(yawedArc());
    structures.push_back(cornerBend());
    GameMap const map = mapWithStructures(structures);
    std::vector<Vec3<double>> dirs;
    for (double angle = -0.8; angle <= 0.8; angle += 0.01) {
        dirs.push_back(Vec3<double>{std::cos(angle), std::sin(angle), 0.0});
    }
    Vec3<double> const start{-1000.0, 0.0, 1500.0};
    std::vector<ClearanceHit> expected;
    for (Vec3<double> const& d : dirs) {
        expected.push_back(clearanceAlong(map, start, d, 9000.0, 50.0, 10.0));
    }
    std::vector<ClearanceHit> a(dirs.size());
    std::vector<ClearanceHit> b(dirs.size());
    auto run = [&](std::vector<ClearanceHit>* out) {
        for (int round = 0; round < 5; ++round) {
            for (std::size_t i = 0; i < dirs.size(); ++i) {
                (*out)[i] = clearanceAlong(map, start, dirs[i], 9000.0, 50.0, 10.0);
            }
        }
    };
    std::thread ta(run, &a);
    std::thread tb(run, &b);
    ta.join();
    tb.join();
    for (std::size_t i = 0; i < dirs.size(); ++i) {
        expectSameHit(a[i], expected[i]);
        expectSameHit(b[i], expected[i]);
    }
}

// -- clearanceAlong against the full reference march ---------------------------------------------

namespace {

// clearanceAlong's \detail written out: every sample in order, solid iff its column or any
// structure holds it; the first solid sample wins.
ClearanceHit referenceMarch(GameMap const& map, Vec3<double> const& start, Vec3<double> const& dir,
                            double range_mm, double step_mm, double probe_mm) {
    auto solid = [&](double t) {
        Vec3<double> const p{start.x + dir.x * t, start.y + dir.y * t, start.z + dir.z * t};
        if (pointInSolidColumn(map, p.x * mm, p.y * mm, p.z * mm)) {
            return true;
        }
        for (StructurePrimitive const& s : map.structures) {
            if (structureContainsPoint(s, p)) {
                return true;
            }
        }
        return false;
    };
    if (solid(probe_mm)) {
        return {true, 0.0};
    }
    auto const n = static_cast<std::int64_t>(std::floor(range_mm / step_mm));
    for (std::int64_t k = 1; k <= n; ++k) {
        if (solid(static_cast<double>(k) * step_mm)) {
            return {true, static_cast<double>(k) * step_mm};
        }
    }
    return {false, 0.0};
}

struct MarchTally {
    int hits = 0;
    int misses = 0;
    int mismatches = 0;
};

// One cast against the reference: `hit` equal, `distance_mm` bit-equal. Only the first few
// mismatches are reported in full so a broken march does not flood the log.
void checkCast(GameMap const& map, Vec3<double> const& start, Vec3<double> const& dir,
               double range_mm, double step_mm, double probe_mm, MarchTally* tally) {
    ClearanceHit const expected = referenceMarch(map, start, dir, range_mm, step_mm, probe_mm);
    ClearanceHit const actual = clearanceAlong(map, start, dir, range_mm, step_mm, probe_mm);
    (expected.hit ? tally->hits : tally->misses) += 1;
    if (actual.hit != expected.hit || actual.distance_mm != expected.distance_mm) {
        if (++tally->mismatches <= 5) {
            ADD_FAILURE() << "start (" << start.x << ", " << start.y << ", " << start.z << ") dir ("
                          << dir.x << ", " << dir.y << ", " << dir.z << ") range " << range_mm
                          << " step " << step_mm << " probe " << probe_mm << ": expected hit "
                          << expected.hit << " at " << expected.distance_mm << ", got hit "
                          << actual.hit << " at " << actual.distance_mm;
        }
    }
}

Vec3<double> unit(double x, double y, double z) {
    double const len = std::sqrt(x * x + y * y + z * z);
    return {x / len, y / len, z / len};
}

// All octants at several pitches including 0, plus the axis directions (+-90 degree pitch among
// them), the directions with one zero component and the cube diagonals.
std::vector<Vec3<double>> directionFan() {
    std::vector<Vec3<double>> dirs;
    for (int yaw_i = 0; yaw_i < 16; ++yaw_i) {
        double const yaw = (yaw_i + 0.37) * std::numbers::pi / 8.0;
        for (double pitch_deg : {-60.0, -25.0, -4.0, 0.0, 4.0, 25.0, 60.0}) {
            double const p = pitch_deg * std::numbers::pi / 180.0;
            dirs.push_back({std::cos(p) * std::cos(yaw), std::cos(p) * std::sin(yaw), std::sin(p)});
        }
    }
    for (int a = -1; a <= 1; ++a) {
        for (int b = -1; b <= 1; ++b) {
            for (int c = -1; c <= 1; ++c) {
                if (a != 0 || b != 0 || c != 0) {
                    dirs.push_back(unit(a, b, c));
                }
            }
        }
    }
    dirs.push_back(unit(1.0, 0.0, 0.3));
    dirs.push_back(unit(0.0, -1.0, -0.2));
    dirs.push_back(unit(0.7, 0.2, 0.0));
    return dirs;
}

// Every fan direction from every start, at a coarse and a fine step, with and without a probe.
MarchTally checkFan(GameMap const& map, std::vector<Vec3<double>> const& starts, double range_mm) {
    MarchTally tally;
    std::vector<Vec3<double>> const dirs = directionFan();
    for (Vec3<double> const& start : starts) {
        for (Vec3<double> const& dir : dirs) {
            for (double step : {250.0, 37.0}) {
                for (double probe : {0.0, 11.0}) {
                    checkCast(map, start, dir, range_mm, step, probe, &tally);
                }
            }
        }
    }
    return tally;
}

// A 9 x 9 flat layer at z = 0, 2 m cells (16 m square on the origin).
GameMap latticeFlatGround() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, 9, 9, 2000.0);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(9, 9, 2000.0, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

// Starts over a fixture's footprint -- lattice vertices, mid-squares, edge midpoints and arbitrary
// points -- at each of `heights`.
std::vector<Vec3<double>> startsOver(std::vector<double> const& heights) {
    std::vector<Vec3<double>> starts;
    std::vector<std::pair<double, double>> const xys{{0.0, 0.0},        {2000.0, -2000.0},
                                                     {1000.0, 1000.0},  {-3000.0, 2000.0},
                                                     {-5321.0, 4123.7}, {3333.3, -6100.0}};
    for (double z : heights) {
        for (auto const& [x, y] : xys) {
            starts.push_back({x, y, z});
        }
    }
    return starts;
}

void expectBothOutcomes(MarchTally const& tally) {
    EXPECT_EQ(tally.mismatches, 0);
    EXPECT_GT(tally.hits, 0);
    EXPECT_GT(tally.misses, 0);
}

// For cast sets that may all hit (a horizontal cast at a solid floor's face).
void expectMatchesWithHits(MarchTally const& tally) {
    EXPECT_EQ(tally.mismatches, 0);
    EXPECT_GT(tally.hits, 0);
}

}  // namespace

TEST(ClearanceAlongReferenceTest, FlatGroundMatchesTheReferenceAtAndAroundTheSurface) {
    GameMap const map = latticeFlatGround();
    // Just below, on and just above the ground, at eye height, and high above it.
    expectBothOutcomes(checkFan(
        map, startsOver({-2.0, -1.0, -0.5, 0.0, 0.5, 1.0, 2.0, 1650.0, 6000.0}), 12'000.0));
}

TEST(ClearanceAlongReferenceTest, MultiLayerColumnsMatchTheReference) {
    for (GameMap const& map : {flatSlabWithShaft(), twoStackedGaps(), thickSlabWithShaft()}) {
        // Under, inside and over the slabs, and up the shafts.
        expectBothOutcomes(checkFan(
            map, startsOver({-500.0, 1500.0, 2999.5, 3000.0, 3500.0, 4000.5, 9000.0, 45'000.0}),
            20'000.0));
    }
}

TEST(ClearanceAlongReferenceTest, RegionsMatchTheReferenceInAndBesideTheirFootprints) {
    for (GameMap const& map : {hillyGroundWithRoundShaft(), verticalSideCavern(),
                               halfHeightDivider(), flatSlabWithShaft()}) {
        expectBothOutcomes(
            checkFan(map, startsOver({-300.0, 500.0, 1250.0, 2400.0, 3500.0, 6000.0}), 20'000.0));
    }
}

namespace {

std::vector<StructurePrimitive> everyStructureKind() {
    std::vector<StructurePrimitive> all;
    all.push_back(boxAt(3000, 0, 1000, 700, 500, 1000));
    StructurePrimitive tapered = boxAt(-3000, 2000, 1500, 1000, 800, 1500);
    tapered.yaw_rad = 0.4;
    tapered.top_inset_neg_x_mm = 400.0;
    tapered.top_inset_pos_y_mm = 300.0;
    all.push_back(tapered);
    StructurePrimitive wedge;
    wedge.kind = StructureKind::k_wedge;
    wedge.center_y_mm = 4000.0;
    wedge.center_z_mm = 500.0;
    wedge.yaw_rad = -0.7;
    wedge.half_x_mm = 1500.0;
    wedge.half_y_mm = 1000.0;
    wedge.half_z_mm = 500.0;
    all.push_back(wedge);
    all.push_back(yawedArc());
    StructurePrimitive frustum;
    frustum.kind = StructureKind::k_frustum;
    frustum.center_x_mm = -4000.0;
    frustum.center_y_mm = -3000.0;
    frustum.center_z_mm = 1200.0;
    frustum.half_z_mm = 1200.0;
    frustum.radius_mm = 1300.0;
    frustum.top_radius_mm = 400.0;
    all.push_back(frustum);
    StructurePrimitive sphere;
    sphere.kind = StructureKind::k_sphere;
    sphere.center_x_mm = 1500.0;
    sphere.center_y_mm = -4000.0;
    sphere.center_z_mm = 1800.0;
    sphere.radius_mm = 900.0;
    all.push_back(sphere);
    all.push_back(cornerBend());
    StructurePrimitive bowl = cornerBend();
    bowl.center_x_mm = -1000.0;
    bowl.center_y_mm = -6000.0;
    bowl.bend_radius_mm = 0.0;
    bowl.bend_rad = 2.0 * std::numbers::pi;
    all.push_back(bowl);
    return all;
}

}  // namespace

TEST(ClearanceAlongReferenceTest, EveryStructureKindMatchesTheReferenceAloneAndAmongFarBoxes) {
    for (StructurePrimitive const& s : everyStructureKind()) {
        SCOPED_TRACE(static_cast<int>(s.kind));
        GameMap alone = latticeFlatGround();
        alone.structures = {s};
        std::vector<Vec3<double>> const starts{
            {s.center_x_mm - 3500.0, s.center_y_mm + 200.0, 900.0},
            {s.center_x_mm + 2600.0, s.center_y_mm - 2600.0, 2200.0},
            {s.center_x_mm, s.center_y_mm, 5000.0},
            {s.center_x_mm + 10.0, s.center_y_mm - 10.0, 400.0}};
        expectBothOutcomes(checkFan(alone, starts, 9000.0));
        GameMap crowded = alone;
        crowded.structures = farBoxes();
        crowded.structures.push_back(s);
        expectBothOutcomes(checkFan(crowded, starts, 9000.0));
    }
    GameMap all = latticeFlatGround();
    all.structures = everyStructureKind();
    expectBothOutcomes(checkFan(all, startsOver({300.0, 1500.0, 3200.0}), 20'000.0));
}

TEST(ClearanceAlongReferenceTest, LatticeLinesVerticesAndTheMapEdgeMatchTheReference) {
    for (GameMap const& map :
         {latticeFlatGround(), flatSlabWithShaft(), hillyGroundWithRoundShaft()}) {
        MarchTally tally;
        double const half = map.width_m * 500.0;
        double const cell = map.cell_size_m * 1000.0;
        for (double z : {-1.0, 0.0, 1.0, 900.0, 3500.0}) {
            for (double step : {250.0, 37.0}) {
                for (double probe : {0.0, 11.0}) {
                    // Along lattice lines (x or y held at a vertex coordinate), from outside the
                    // map across it and past its far edge.
                    for (double v : {-half, -cell, 0.0, cell, half}) {
                        for (double pitch : {0.0, -0.05, 0.05}) {
                            double const c = std::cos(pitch);
                            double const sn = std::sin(pitch);
                            checkCast(map, {v, -half - 3000.0, z}, {0.0, c, sn},
                                      2.0 * half + 6000.0, step, probe, &tally);
                            checkCast(map, {half + 3000.0, v, z}, {-c, 0.0, sn},
                                      2.0 * half + 6000.0, step, probe, &tally);
                        }
                    }
                    // Diagonally through lattice vertices, from outside the map past its far edge.
                    for (Vec3<double> const& d :
                         {unit(1, 1, 0), unit(-1, 1, 0), unit(1, 1, -0.02), unit(2, 1, 0)}) {
                        Vec3<double> const start{-d.x * (half + 4000.0), -d.y * (half + 4000.0), z};
                        checkCast(map, start, d, 3.0 * half + 8000.0, step, probe, &tally);
                    }
                    // From inside, out past each edge.
                    for (Vec3<double> const& d :
                         {unit(1, 0, 0), unit(0, -1, 0), unit(-1, 0.3, 0), unit(0.2, 1, -0.01)}) {
                        checkCast(map, {1234.0, -567.0, z}, d, 2.0 * half + 10'000.0, step, probe,
                                  &tally);
                    }
                }
            }
        }
        expectBothOutcomes(tally);
    }
}

TEST(ClearanceAlongReferenceTest, LayersOnDifferentGridsMatchTheReference) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, 9, 9, 2000.0);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(9, 9, 2000.0, [](double, double) { return 0.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        5, 5, 4000.0, [](double x, double) { return 3000.0 + 0.1 * x; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        9, 9, 2000.0, [](double, double y) { return 4500.0 + 0.05 * y; }));
    buildRegionIndex(&map);
    expectBothOutcomes(
        checkFan(map, startsOver({-1.0, 0.0, 1500.0, 3200.0, 4000.0, 7000.0}), 20'000.0));
}

TEST(ClearanceAlongReferenceTest, RandomRaysOnRealMapsMatchTheReference) {
    for (std::string const path :
         {"maps/ubd_skatepark.map.ubd", "maps/ubd_cave.map.ubd", "maps/ubdev_testbed.map.ubd"}) {
        SCOPED_TRACE(path);
        GameMap const map = loadMap(path);
        ASSERT_FALSE(map.layers.empty());
        PlayBoundsMm const bounds = effectivePlayBounds(map);
        bool const circle = bounds.shape == PlayBoundsShape::k_circle;
        double const min_x = circle ? bounds.center_x_mm - bounds.radius_mm : bounds.min_x_mm;
        double const max_x = circle ? bounds.center_x_mm + bounds.radius_mm : bounds.max_x_mm;
        double const min_y = circle ? bounds.center_y_mm - bounds.radius_mm : bounds.min_y_mm;
        double const max_y = circle ? bounds.center_y_mm + bounds.radius_mm : bounds.max_y_mm;
        std::mt19937 rng(20'261'028u);
        std::uniform_real_distribution<double> unit01(0.0, 1.0);
        std::normal_distribution<double> gauss(0.0, 1.0);
        MarchTally tally;
        int rays = 0;
        while (rays < 500) {
            double const x = min_x + unit01(rng) * (max_x - min_x);
            double const y = min_y + unit01(rng) * (max_y - min_y);
            if (circle &&
                std::hypot(x - bounds.center_x_mm, y - bounds.center_y_mm) > bounds.radius_mm) {
                continue;
            }
            // The ground: the top of the column's highest closed solid interval.
            double ground = std::numeric_limits<double>::quiet_NaN();
            for (SolidInterval const& interval : solidIntervals(map, x * mm, y * mm)) {
                if (interval.upper.has_value()) {
                    ground = interval.upper->height_mm.numerical_value_in(mm);
                }
            }
            if (std::isnan(ground)) {
                continue;
            }
            Vec3<double> const start{x, y, ground + unit01(rng) * 30'000.0};
            Vec3<double> const dir = unit(gauss(rng), gauss(rng), gauss(rng));
            double const range = 1.0 + unit01(rng) * 299'999.0;
            for (double step : {250.0, 500.0}) {
                for (double probe : {0.0, step}) {
                    checkCast(map, start, dir, range, step, probe, &tally);
                }
            }
            ++rays;
        }
        expectBothOutcomes(tally);
    }
}

// -- regions in clear squares: the reference march over region-heavy fixtures ----------------

namespace {

// Ground at 0 and a slab from 3 m to 4 m, on the 9 x 9, 2 m lattice (16 m square on the origin).
GameMap latticeSlab() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, 9, 9, 2000.0);
    for (double h : {0.0, 3000.0, 4000.0}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(9, 9, 2000.0, [h](double, double) { return h; }));
    }
    return map;
}

Region circleRegion(RegionSign sign, RegionExtent extent, double cx, double cy, double r) {
    Region region;
    region.shape = RegionShape::k_circle;
    region.sign = sign;
    region.extent = extent;
    region.center_x_mm = cx;
    region.center_y_mm = cy;
    region.radius_mm = r;
    return region;
}

Region zSpan(Region region, double z_min, double z_max) {
    region.z_min_mm = z_min;
    region.z_max_mm = z_max;
    return region;
}

// Starts at the footprint centre and offsets inside and outside it, at each of `bounds` and
// +-{0.5, 1, 2} mm around it, plus `extra_z`.
std::vector<Vec3<double>> startsAtBounds(double cx, double cy, std::vector<double> const& bounds,
                                         std::vector<double> const& extra_z) {
    std::vector<double> zs = extra_z;
    for (double b : bounds) {
        for (double d : {-2.0, -1.0, -0.5, 0.0, 0.5, 1.0, 2.0}) {
            zs.push_back(b + d);
        }
    }
    std::vector<Vec3<double>> starts;
    for (double z : zs) {
        for (auto const& [dx, dy] : std::vector<std::pair<double, double>>{
                 {0.0, 0.0}, {700.0, -300.0}, {-4100.0, 1300.0}, {2950.0, 2950.0}}) {
            starts.push_back({cx + dx, cy + dy, z});
        }
    }
    return starts;
}

// Horizontal and near-horizontal casts at each bound offset straight across the footprint centre,
// from outside the map past its far edge.
MarchTally checkAcross(GameMap const& map, double cx, double cy,
                       std::vector<double> const& bounds) {
    MarchTally tally;
    double const half = map.width_m * 500.0;
    for (double b : bounds) {
        for (double d : {-2.0, -1.0, -0.5, 0.0, 0.5, 1.0, 2.0}) {
            for (Vec3<double> const& dir : {unit(1, 0, 0), unit(0, 1, 0), unit(1, 1, 0),
                                            unit(1, -0.4, 0), unit(1, 0, 0.0002)}) {
                Vec3<double> const start{cx - dir.x * (half + 2000.0), cy - dir.y * (half + 2000.0),
                                         b + d};
                for (double step : {250.0, 37.0, 1.0}) {
                    checkCast(map, start, dir, 2.0 * half + 4000.0, step, 0.0, &tally);
                }
            }
        }
    }
    return tally;
}

}  // namespace

TEST(ClearanceAlongReferenceTest, VoidOnlyRegionsMatchTheReferenceThroughAndOutsideTheirSpans) {
    GameMap map = latticeFlatGround();
    // A cavern carved under the ground (absolute span), a pocket offset from the ground surface,
    // and a gap-extent void on a one-layer map.
    map.regions.push_back(
        zSpan(circleRegion(RegionSign::k_void, RegionExtent::k_z_span, 1000.0, 1000.0, 2500.0),
              -2500.0, -800.0));
    map.regions.push_back(zSpan(
        circleRegion(RegionSign::k_void, RegionExtent::k_layer_offset, -3000.0, -3000.0, 1800.0),
        -1200.0, 300.0));
    map.regions.push_back(
        circleRegion(RegionSign::k_void, RegionExtent::k_layer_gap, 4500.0, -4000.0, 1500.0));
    buildRegionIndex(&map);
    expectBothOutcomes(
        checkFan(map, startsAtBounds(1000.0, 1000.0, {-2500.0, -800.0}, {-1600.0, 900.0, 4000.0}),
                 12'000.0));
    expectBothOutcomes(checkFan(
        map, startsAtBounds(-3000.0, -3000.0, {-1200.0, 300.0}, {-600.0, 2000.0}), 12'000.0));
    expectMatchesWithHits(checkAcross(map, 1000.0, 1000.0, {-2500.0, -800.0, 0.0}));
    expectMatchesWithHits(checkAcross(map, -3000.0, -3000.0, {-1200.0, 300.0}));
    expectBothOutcomes(checkFan(map, startsOver({-300.0, 0.5, 1500.0}), 12'000.0));
}

TEST(ClearanceAlongReferenceTest, SolidRegionsOfEachExtentMatchTheReferenceAtTheirSpanBounds) {
    struct Case {
        char const* name;
        Region region;
        std::vector<double> bounds;
    };
    std::vector<Case> const cases{
        // Fills the air between the ground and the slab's underside.
        {"layer gap",
         circleRegion(RegionSign::k_solid, RegionExtent::k_layer_gap, 0.0, 0.0, 2600.0),
         {0.0, 3000.0}},
        {"layer offset",
         zSpan(circleRegion(RegionSign::k_solid, RegionExtent::k_layer_offset, 1000.0, -1000.0,
                            2200.0),
               800.0, 1600.0),
         {800.0, 1600.0}},
        {"z span",
         zSpan(circleRegion(RegionSign::k_solid, RegionExtent::k_z_span, -2000.0, 2000.0, 3100.0),
               5000.0, 6200.0),
         {5000.0, 6200.0}},
    };
    for (Case const& c : cases) {
        SCOPED_TRACE(c.name);
        GameMap map = latticeSlab();
        map.regions.push_back(c.region);
        buildRegionIndex(&map);
        double const cx = c.region.center_x_mm;
        double const cy = c.region.center_y_mm;
        double const mid = (c.bounds.front() + c.bounds.back()) / 2.0;
        expectBothOutcomes(
            checkFan(map, startsAtBounds(cx, cy, c.bounds, {mid, 3500.0, 9000.0}), 12'000.0));
        expectMatchesWithHits(checkAcross(map, cx, cy, c.bounds));
    }
}

TEST(ClearanceAlongReferenceTest, NestedVoidAndSolidRegionsMatchTheReference) {
    GameMap map = latticeSlab();
    // A solid block with a later void re-carving its middle.
    map.regions.push_back(
        zSpan(circleRegion(RegionSign::k_solid, RegionExtent::k_z_span, -2500.0, 0.0, 3000.0),
              500.0, 2500.0));
    map.regions.push_back(
        zSpan(circleRegion(RegionSign::k_void, RegionExtent::k_z_span, -2500.0, 0.0, 1500.0), 500.0,
              2500.0));
    // A shaft through the slab with a later solid plug inside it.
    map.regions.push_back(
        circleRegion(RegionSign::k_void, RegionExtent::k_layer_gap, 3500.0, 3500.0, 2500.0));
    map.regions.back().base_layer = 1;
    map.regions.push_back(
        zSpan(circleRegion(RegionSign::k_solid, RegionExtent::k_z_span, 3500.0, 3500.0, 1000.0),
              3200.0, 3800.0));
    buildRegionIndex(&map);
    expectBothOutcomes(
        checkFan(map, startsAtBounds(-2500.0, 0.0, {500.0, 2500.0}, {1500.0, 3500.0}), 12'000.0));
    expectBothOutcomes(checkFan(
        map, startsAtBounds(3500.0, 3500.0, {3000.0, 3200.0, 3800.0, 4000.0}, {1500.0, 6000.0}),
        12'000.0));
    expectMatchesWithHits(checkAcross(map, -2500.0, 0.0, {500.0, 2500.0}));
    expectMatchesWithHits(checkAcross(map, 3500.0, 3500.0, {3000.0, 3200.0, 3800.0, 4000.0}));
}

TEST(ClearanceAlongReferenceTest, AGapRegionOnTheTopLayerMatchesTheReference) {
    for (RegionSign sign : {RegionSign::k_solid, RegionSign::k_void}) {
        GameMap map = latticeSlab();
        map.regions.push_back(circleRegion(sign, RegionExtent::k_layer_gap, 0.0, 0.0, 3000.0));
        map.regions.back().base_layer = 2;  // the top layer: no layer above it
        buildRegionIndex(&map);
        expectBothOutcomes(checkFan(
            map, startsAtBounds(0.0, 0.0, {3000.0, 4000.0}, {1500.0, 6000.0, 30'000.0}), 12'000.0));
        expectMatchesWithHits(checkAcross(map, 0.0, 0.0, {3000.0, 4000.0, 6000.0}));
    }
}

namespace {

// The highest floor of the column at (x_mm, y_mm): the top of its highest bounded solid interval.
double highestFloorMm(GameMap const& map, double x_mm, double y_mm) {
    double highest = -std::numeric_limits<double>::infinity();
    for (SolidInterval const& interval : solidIntervals(map, x_mm * mm, y_mm * mm)) {
        if (interval.upper.has_value()) {
            highest = std::max(highest, interval.upper->height_mm.numerical_value_in(mm));
        }
    }
    return highest;
}

}  // namespace

// Starts 0.5 m to 3 m above every floor of the column (the top of each closed solid interval),
// so stacked floors and low ground all get starts. Skatepark's canyon (a void through the upper
// slab along y = 40 m * sin(pi * x / 268 m), 66 m wide) always gets columns of its own.
TEST(ClearanceAlongReferenceTest, StartsAboveEveryFloorOfTheRealMapsMatchTheReference) {
    for (std::string const path : {"maps/ubd_skatepark.map.ubd", "maps/ubd_cave.map.ubd"}) {
        SCOPED_TRACE(path);
        GameMap const map = loadMap(path);
        ASSERT_FALSE(map.layers.empty());
        PlayBoundsMm const bounds = effectivePlayBounds(map);
        bool const circle = bounds.shape == PlayBoundsShape::k_circle;
        double const min_x = circle ? bounds.center_x_mm - bounds.radius_mm : bounds.min_x_mm;
        double const max_x = circle ? bounds.center_x_mm + bounds.radius_mm : bounds.max_x_mm;
        double const min_y = circle ? bounds.center_y_mm - bounds.radius_mm : bounds.min_y_mm;
        double const max_y = circle ? bounds.center_y_mm + bounds.radius_mm : bounds.max_y_mm;
        std::mt19937 rng(20'261'029u);
        std::uniform_real_distribution<double> unit01(0.0, 1.0);
        std::normal_distribution<double> gauss(0.0, 1.0);
        MarchTally tally;
        auto const cast_above_every_floor = [&](double x, double y) {
            int floors = 0;
            for (SolidInterval const& interval : solidIntervals(map, x * mm, y * mm)) {
                if (!interval.upper.has_value()) {
                    continue;
                }
                ++floors;
                double const top = interval.upper->height_mm.numerical_value_in(mm);
                Vec3<double> const start{x, y, top + 500.0 + unit01(rng) * 2500.0};
                for (int d = 0; d < 4; ++d) {
                    Vec3<double> const dir = unit(gauss(rng), gauss(rng), gauss(rng));
                    double const range = 1.0 + unit01(rng) * 60'000.0;
                    for (double step : {250.0, 37.0}) {
                        checkCast(map, start, dir, range, step, 0.0, &tally);
                    }
                }
            }
            return floors;
        };
        if (path == "maps/ubd_skatepark.map.ubd") {
            // Canyon centre-line points, each beside a point 53 m off the line on the upper slab.
            for (auto const& [x, y, beside_y] :
                 {std::tuple{0.0, 0.0, 53'000.0}, std::tuple{134'000.0, 40'000.0, -13'000.0},
                  std::tuple{-134'000.0, -40'000.0, 13'000.0}}) {
                SCOPED_TRACE(x);
                ASSERT_LT(highestFloorMm(map, x, y), highestFloorMm(map, x, beside_y))
                    << "the canyon column is not below the upper slab beside it";
                EXPECT_GT(cast_above_every_floor(x, y), 0);
            }
        }
        int columns = 0;
        int multi_floor_columns = 0;
        while (columns < 300) {
            double const x = min_x + unit01(rng) * (max_x - min_x);
            double const y = min_y + unit01(rng) * (max_y - min_y);
            if (circle &&
                std::hypot(x - bounds.center_x_mm, y - bounds.center_y_mm) > bounds.radius_mm) {
                continue;
            }
            int const floors = cast_above_every_floor(x, y);
            if (floors > 0) {
                ++columns;
            }
            if (floors > 1) {
                ++multi_floor_columns;
            }
        }
        expectBothOutcomes(tally);
        EXPECT_GT(multi_floor_columns, 0) << "no column with more than one floor was sampled";
    }
}

TEST(PointInSolidColumnTest, AgreesWithSolidIntervalsMembershipOnTheRealMaps) {
    for (std::string const path : {"maps/ubd_skatepark.map.ubd", "maps/ubd_cave.map.ubd"}) {
        SCOPED_TRACE(path);
        GameMap const map = loadMap(path);
        ASSERT_FALSE(map.layers.empty());
        double lowest = std::numeric_limits<double>::infinity();
        double highest = -std::numeric_limits<double>::infinity();
        for (MapLayer const& layer : map.layers) {
            for (float h : layer.heights_m) {
                if (std::isfinite(h)) {
                    lowest = std::min(lowest, static_cast<double>(h) * 1000.0);
                    highest = std::max(highest, static_cast<double>(h) * 1000.0);
                }
            }
        }
        ASSERT_LT(lowest, highest);
        double const half_w = map.width_m * 500.0;
        double const half_d = map.depth_m * 500.0;
        std::mt19937 rng(20'261'030u);
        std::uniform_real_distribution<double> ux(-half_w, half_w);
        std::uniform_real_distribution<double> uy(-half_d, half_d);
        std::uniform_real_distribution<double> uz(lowest - 1000.0, highest + 10'000.0);
        int checked = 0;
        int solid = 0;
        int mismatches = 0;
        while (checked < 2000) {
            double const x = ux(rng);
            double const y = uy(rng);
            double const z = uz(rng);
            bool inside = false;
            for (SolidInterval const& interval : solidIntervals(map, x * mm, y * mm)) {
                double const lo = interval.lower.has_value()
                                      ? interval.lower->height_mm.numerical_value_in(mm)
                                      : -std::numeric_limits<double>::infinity();
                double const hi = interval.upper.has_value()
                                      ? interval.upper->height_mm.numerical_value_in(mm)
                                      : std::numeric_limits<double>::infinity();
                inside = inside || (lo <= z && z <= hi);
            }
            bool const answer = pointInSolidColumn(map, x * mm, y * mm, z * mm);
            // The documented exception: z strictly inside a gap of at most 1e-6 mm between two
            // solid runs, which solidIntervals merges and pointInSolidColumn leaves open.
            bool const in_merged_gap = inside && !answer &&
                                       pointInSolidColumn(map, x * mm, y * mm, (z - 1e-6) * mm) &&
                                       pointInSolidColumn(map, x * mm, y * mm, (z + 1e-6) * mm);
            if (in_merged_gap) {
                continue;
            }
            ++checked;
            solid += inside ? 1 : 0;
            if (answer != inside && ++mismatches <= 5) {
                ADD_FAILURE() << "(" << x << ", " << y << ", " << z << "): solidIntervals says "
                              << inside;
            }
        }
        EXPECT_EQ(mismatches, 0);
        EXPECT_GT(solid, 0);
        EXPECT_LT(solid, checked);
    }
}

// -- clearanceAlong with and without the structure grid ------------------------------------------

namespace {

void expectEqualHit(ClearanceHit const& a, ClearanceHit const& b, int* mismatches) {
    if ((a.hit != b.hit || a.distance_mm != b.distance_mm) && ++*mismatches <= 5) {
        ADD_FAILURE() << "hit " << a.hit << " at " << a.distance_mm << " against hit " << b.hit
                      << " at " << b.distance_mm;
    }
}

// 200 boxes on a ring 40 m to 60 m out, away from the structures of everyStructureKind.
std::vector<StructurePrimitive> twoHundredFarBoxes() {
    std::vector<StructurePrimitive> boxes;
    for (int i = 0; i < 200; ++i) {
        double const a = 2.0 * std::numbers::pi * i / 200.0;
        double const r = 40'000.0 + 100.0 * (i % 200);
        boxes.push_back(
            boxAt(r * std::cos(a), r * std::sin(a), 1000.0 + 50.0 * (i % 7), 600.0, 400.0, 900.0));
    }
    return boxes;
}

}  // namespace

TEST(ClearanceAlongGridTest, CoveringGridEmptyGridAndNonCoveringGridGiveEqualHits) {
    GameMap no_grid = latticeFlatGround();
    no_grid.structures = everyStructureKind();
    for (StructurePrimitive const& s : twoHundredFarBoxes()) {
        no_grid.structures.push_back(s);
    }
    ASSERT_FALSE(structureGridCovers(no_grid.structure_grid, no_grid.structures.size()));
    GameMap covered = no_grid;
    covered.structure_grid = buildStructureGrid(covered.structures);
    ASSERT_TRUE(structureGridCovers(covered.structure_grid, covered.structures.size()));
    GameMap stale = no_grid;
    std::vector<StructurePrimitive> plus_one = no_grid.structures;
    plus_one.push_back(boxAt(0.0, 0.0, 2000.0, 300.0, 300.0, 300.0));
    stale.structure_grid = buildStructureGrid(plus_one);
    ASSERT_FALSE(structureGridCovers(stale.structure_grid, stale.structures.size()));

    std::mt19937 rng(20'261'121u);
    std::uniform_real_distribution<double> unit01(0.0, 1.0);
    std::normal_distribution<double> gauss(0.0, 1.0);
    int mismatches = 0;
    int hits = 0;
    int misses = 0;
    for (int i = 0; i < 3000; ++i) {
        // Starts around a structure (through and beside it) or anywhere out to the far ring.
        StructurePrimitive const& near =
            no_grid.structures[static_cast<std::size_t>(i) % no_grid.structures.size()];
        bool const around = i % 3 != 0;
        double const spread = around ? 4000.0 : 70'000.0;
        Vec3<double> const start{
            (around ? near.center_x_mm : 0.0) + (unit01(rng) - 0.5) * 2.0 * spread,
            (around ? near.center_y_mm : 0.0) + (unit01(rng) - 0.5) * 2.0 * spread,
            (around ? near.center_z_mm : 0.0) + (unit01(rng) - 0.3) * 6000.0};
        Vec3<double> const dir = unit(gauss(rng), gauss(rng), gauss(rng));
        double const step = i % 2 == 0 ? 250.0 : 37.0;
        double const probe = i % 4 < 2 ? 0.0 : 11.0;
        // Short marches (at most one stepped sample besides the probe) and long ones.
        double const range =
            i % 5 == 0 ? step * (0.5 + 1.4 * unit01(rng)) : 1.0 + unit01(rng) * 80'000.0;
        ClearanceHit const reference = clearanceAlong(no_grid, start, dir, range, step, probe);
        (reference.hit ? hits : misses) += 1;
        expectEqualHit(clearanceAlong(covered, start, dir, range, step, probe), reference,
                       &mismatches);
        expectEqualHit(clearanceAlong(stale, start, dir, range, step, probe), reference,
                       &mismatches);
    }
    EXPECT_EQ(mismatches, 0);
    EXPECT_GT(hits, 0);
    EXPECT_GT(misses, 0);
}

TEST(ClearanceAlongGridTest, RandomRaysOnRealMapsAreEqualWithTheLoadedGridAndWithoutIt) {
    for (std::string const path :
         {"maps/ubd_skatepark.map.ubd", "maps/ubd_cave.map.ubd", "maps/ubdev_testbed.map.ubd"}) {
        SCOPED_TRACE(path);
        GameMap const map = loadMap(path);
        ASSERT_FALSE(map.layers.empty());
        ASSERT_TRUE(structureGridCovers(map.structure_grid, map.structures.size()));
        GameMap cleared = map;
        cleared.structure_grid = StructureGrid{};
        PlayBoundsMm const bounds = effectivePlayBounds(map);
        bool const circle = bounds.shape == PlayBoundsShape::k_circle;
        double const min_x = circle ? bounds.center_x_mm - bounds.radius_mm : bounds.min_x_mm;
        double const max_x = circle ? bounds.center_x_mm + bounds.radius_mm : bounds.max_x_mm;
        double const min_y = circle ? bounds.center_y_mm - bounds.radius_mm : bounds.min_y_mm;
        double const max_y = circle ? bounds.center_y_mm + bounds.radius_mm : bounds.max_y_mm;
        std::mt19937 rng(20'261'028u);
        std::uniform_real_distribution<double> unit01(0.0, 1.0);
        std::normal_distribution<double> gauss(0.0, 1.0);
        int mismatches = 0;
        int hits = 0;
        int rays = 0;
        while (rays < 500) {
            double const x = min_x + unit01(rng) * (max_x - min_x);
            double const y = min_y + unit01(rng) * (max_y - min_y);
            if (circle &&
                std::hypot(x - bounds.center_x_mm, y - bounds.center_y_mm) > bounds.radius_mm) {
                continue;
            }
            double ground = std::numeric_limits<double>::quiet_NaN();
            for (SolidInterval const& interval : solidIntervals(map, x * mm, y * mm)) {
                if (interval.upper.has_value()) {
                    ground = interval.upper->height_mm.numerical_value_in(mm);
                }
            }
            if (std::isnan(ground)) {
                continue;
            }
            Vec3<double> const start{x, y, ground + unit01(rng) * 30'000.0};
            Vec3<double> const dir = unit(gauss(rng), gauss(rng), gauss(rng));
            double const range = 1.0 + unit01(rng) * 299'999.0;
            for (double step : {250.0, 500.0}) {
                for (double probe : {0.0, step}) {
                    ClearanceHit const expected =
                        clearanceAlong(cleared, start, dir, range, step, probe);
                    hits += expected.hit ? 1 : 0;
                    expectEqualHit(clearanceAlong(map, start, dir, range, step, probe), expected,
                                   &mismatches);
                }
            }
            ++rays;
        }
        EXPECT_EQ(mismatches, 0);
        EXPECT_GT(hits, 0);
    }
}

}  // namespace unbound
