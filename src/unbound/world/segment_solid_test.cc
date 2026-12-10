/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// segmentSolidLength against its header: the exact classes (no solid, fully inside, a slab, a
// sphere chord, a flat floor, regions) and, for every structure kind and the terrain and region
// columns, a dense point-sample oracle of the same solid rule (pointInSolidColumn ||
// structureContainsPoint, step 0.1 mm) on random segments near the solid.
#include "src/unbound/world/segment_solid.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using V = Vec3<double>;

constexpr double k_exact_mm = 0.01;  // the header's accuracy
constexpr double k_oracle_mm = 0.2;  // the plan's oracle tolerance
constexpr double k_oracle_step_mm = 0.1;
constexpr double k_pi = std::numbers::pi;

// Structures float well above the flat floor so only the structure is crossed.
constexpr double k_lift_mm = 5000.0;

double dist(V const& a, V const& b) {
    V const d{b.x - a.x, b.y - a.y, b.z - a.z};
    return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
}

bool solidAt(GameMap const& map, V const& p) {
    if (pointInSolidColumn(map, p.x * mm, p.y * mm, p.z * mm)) return true;
    for (StructurePrimitive const& s : map.structures) {
        if (structureContainsPoint(s, p)) return true;
    }
    return false;
}

// Midpoint rule over steps of at most k_oracle_step_mm.
double oracleLength(GameMap const& map, V const& a, V const& b) {
    double const len = dist(a, b);
    if (len == 0.0) return 0.0;
    auto const n = static_cast<std::int64_t>(std::ceil(len / k_oracle_step_mm));
    std::int64_t inside = 0;
    for (std::int64_t k = 0; k < n; ++k) {
        double const t = (static_cast<double>(k) + 0.5) / static_cast<double>(n);
        V const p{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), a.z + t * (b.z - a.z)};
        if (solidAt(map, p)) ++inside;
    }
    return len * static_cast<double>(inside) / static_cast<double>(n);
}

GameMap mapWith(std::vector<StructurePrimitive> structures) {
    GameMap map = flatGroundMap();
    map.structures = std::move(structures);
    return map;
}

// `count` random segments with both endpoints in the box centre +- half (per axis); half the
// segments are forced through the centre so most of them actually meet the solid.
std::vector<std::pair<V, V>> randomSegments(V const& centre, V const& half, int count,
                                            std::uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> u(-1.0, 1.0);
    std::vector<std::pair<V, V>> out;
    for (int i = 0; i < count; ++i) {
        V a{centre.x + u(rng) * half.x, centre.y + u(rng) * half.y, centre.z + u(rng) * half.z};
        V b{centre.x + u(rng) * half.x, centre.y + u(rng) * half.y, centre.z + u(rng) * half.z};
        if (i % 2 == 0) {
            // Mirror a through a point near the centre, so the segment passes close to it.
            V const near{centre.x + 0.2 * u(rng) * half.x, centre.y + 0.2 * u(rng) * half.y,
                         centre.z + 0.2 * u(rng) * half.z};
            b = V{2 * near.x - a.x, 2 * near.y - a.y, 2 * near.z - a.z};
        }
        out.emplace_back(a, b);
    }
    return out;
}

// Checks segmentSolidLength against the oracle on random segments; returns how many met solid.
int expectMatchesOracle(GameMap const& map, V const& centre, V const& half, std::uint32_t seed,
                        int count = 16) {
    int met = 0;
    for (auto const& [a, b] : randomSegments(centre, half, count, seed)) {
        double const want = oracleLength(map, a, b);
        double const got = segmentSolidLength(map, a, b);
        EXPECT_NEAR(got, want, k_oracle_mm) << "segment (" << a.x << "," << a.y << "," << a.z
                                            << ") -> (" << b.x << "," << b.y << "," << b.z << ")";
        if (want > 1.0) ++met;
    }
    return met;
}

StructurePrimitive box(double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_z_mm = k_lift_mm;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive sphere(double r) {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_z_mm = k_lift_mm;
    s.radius_mm = r;
    return s;
}

V lifted(double x, double y, double z) { return V{x, y, k_lift_mm + z}; }

// --- exact classes ----------------------------------------------------------------------------

TEST(SegmentSolidLengthTest, SegmentThroughAirIsZero) {
    GameMap const map = mapWith({box(400, 400, 400)});
    EXPECT_NEAR(segmentSolidLength(map, lifted(-2000, 1000, 0), lifted(2000, 1000, 0)), 0.0,
                k_exact_mm);
}

TEST(SegmentSolidLengthTest, SegmentWhollyInsideASolidIsItsLength) {
    GameMap const map = mapWith({box(400, 400, 400)});
    V const a = lifted(-300, -100, 50);
    V const b = lifted(250, 200, -120);
    EXPECT_NEAR(segmentSolidLength(map, a, b), dist(a, b), k_exact_mm);
}

TEST(SegmentSolidLengthTest, SlabCrossedSquareOnGivesItsThickness) {
    GameMap const map = mapWith({box(1000, 1000, 100)});
    EXPECT_NEAR(segmentSolidLength(map, lifted(0, 0, 800), lifted(0, 0, -800)), 200.0, k_exact_mm);
}

TEST(SegmentSolidLengthTest, HalfMillimetreSlabIsNotTunnelled) {
    GameMap const map = mapWith({box(1000, 1000, 0.25)});
    EXPECT_NEAR(segmentSolidLength(map, lifted(30, -20, 800), lifted(30, -20, -800)), 0.5,
                k_exact_mm);
    // The same slab crossed obliquely: its thickness over the cosine of the angle to the normal.
    V const a = lifted(-600, 0, 800);
    V const b = lifted(600, 0, -800);
    double const cos_angle = 1600.0 / dist(a, b);
    EXPECT_NEAR(segmentSolidLength(map, a, b), 0.5 / cos_angle, k_exact_mm);
}

TEST(SegmentSolidLengthTest, ChordThroughASphereIsTwiceTheHalfChord) {
    constexpr double k_r = 500.0;
    GameMap const map = mapWith({sphere(k_r)});
    for (double const d : {0.0, 150.0, 300.0, 499.0}) {
        double const want = 2.0 * std::sqrt(k_r * k_r - d * d);
        EXPECT_NEAR(segmentSolidLength(map, lifted(-1000, d, 0), lifted(1000, d, 0)), want,
                    k_exact_mm)
            << "offset " << d;
    }
    EXPECT_NEAR(segmentSolidLength(map, lifted(-1000, 501, 0), lifted(1000, 501, 0)), 0.0,
                k_exact_mm);
}

TEST(SegmentSolidLengthTest, SegmentLyingInAFaceCountsAlongThatFace) {
    GameMap const map = mapWith({box(400, 400, 400)});
    // Along the top face, starting outside the box: only the part over the face counts.
    EXPECT_NEAR(segmentSolidLength(map, lifted(-1000, 0, 400), lifted(1000, 0, 400)), 800.0,
                k_exact_mm);
}

// --- boundaries -------------------------------------------------------------------------------

TEST(SegmentSolidLengthTest, DegenerateSegmentIsZeroInsideAndOutside) {
    GameMap const map = mapWith({box(400, 400, 400)});
    EXPECT_EQ(segmentSolidLength(map, lifted(0, 0, 0), lifted(0, 0, 0)), 0.0);
    EXPECT_EQ(segmentSolidLength(map, lifted(2000, 0, 0), lifted(2000, 0, 0)), 0.0);
}

TEST(SegmentSolidLengthTest, EndpointOnAFaceDoesNotChangeTheLength) {
    GameMap const map = mapWith({box(400, 400, 400)});
    // From the top face outward: nothing but the touching point.
    EXPECT_NEAR(segmentSolidLength(map, lifted(0, 0, 400), lifted(0, 0, 1200)), 0.0, k_exact_mm);
    // From the top face inward: exactly the depth.
    EXPECT_NEAR(segmentSolidLength(map, lifted(0, 0, 400), lifted(0, 0, 250)), 150.0, k_exact_mm);
    // From the top face through the whole box.
    EXPECT_NEAR(segmentSolidLength(map, lifted(0, 0, 400), lifted(0, 0, -1200)), 800.0, k_exact_mm);
}

TEST(SegmentSolidLengthTest, GrazingChordThroughABoxEdgeMatchesTheOracle) {
    GameMap const map = mapWith({box(500, 500, 500)});
    // Inside only where x <= 500 and z <= 500 (local): a short sliver near the +x top edge.
    std::vector<std::pair<V, V>> const chords = {
        {lifted(480, -1000, 518), lifted(520, 1000, 478)},
        {lifted(499, -1000, 501), lifted(501, 1000, 499)},
        {lifted(495, -800, 520), lifted(505, 800, 480)},
    };
    for (auto const& [a, b] : chords) {
        EXPECT_NEAR(segmentSolidLength(map, a, b), oracleLength(map, a, b), k_oracle_mm);
    }
}

TEST(SegmentSolidLengthTest, StopAtBelowTheLengthReturnsAtLeastTheStop) {
    constexpr double k_r = 500.0;
    GameMap const map = mapWith({sphere(k_r)});
    V const a = lifted(-1000, 0, 0);
    V const b = lifted(1000, 0, 0);
    double const full = segmentSolidLength(map, a, b);
    ASSERT_NEAR(full, 2.0 * k_r, k_exact_mm);
    EXPECT_GE(segmentSolidLength(map, a, b, full - 1.0), full - 1.0);
    EXPECT_NEAR(segmentSolidLength(map, a, b, full + 1.0), full, k_exact_mm);
}

TEST(SegmentSolidLengthTest, SwappingTheEndpointsGivesTheSameLength) {
    GameMap const map = mapWith({box(400, 300, 200), sphere(350)});
    for (auto const& [a, b] : randomSegments(lifted(0, 0, 0), V{1200, 1200, 800}, 24, /*seed=*/7)) {
        EXPECT_NEAR(segmentSolidLength(map, a, b), segmentSolidLength(map, b, a), k_exact_mm);
    }
}

// --- every structure kind against the oracle --------------------------------------------------

struct KindCase {
    char const* name;
    StructurePrimitive s;
    V half;      // sampling half-box around the structure centre (plus `offset`)
    V offset{};  // where the sampling box sits relative to the structure centre
};

std::vector<KindCase> kindCases() {
    std::vector<KindCase> out;

    StructurePrimitive b = box(400, 300, 500);
    b.yaw_rad = 0.3;
    out.push_back({"box plain", b, V{900, 900, 900}});

    StructurePrimitive tb = box(450, 350, 500);
    tb.yaw_rad = -0.4;
    tb.top_inset_neg_x_mm = 150.0;
    tb.top_inset_pos_x_mm = 60.0;
    tb.top_inset_neg_y_mm = -80.0;
    tb.top_inset_pos_y_mm = 120.0;
    out.push_back({"box tapered", tb, V{900, 900, 900}});

    StructurePrimitive tilt = box(400, 250, 300);
    tilt.yaw_rad = 0.7;
    tilt.pitch_rad = 0.4;
    tilt.roll_rad = -0.3;
    out.push_back({"box tilted", tilt, V{900, 900, 900}});

    StructurePrimitive w = box(500, 300, 300);
    w.kind = StructureKind::k_wedge;
    w.yaw_rad = 1.1;
    out.push_back({"wedge plain", w, V{900, 900, 900}});

    StructurePrimitive tw = w;
    tw.pitch_rad = -0.35;
    tw.roll_rad = 0.5;
    out.push_back({"wedge tilted", tw, V{900, 900, 900}});

    StructurePrimitive arc;
    arc.kind = StructureKind::k_arc;
    arc.center_z_mm = k_lift_mm;
    arc.yaw_rad = 0.2;
    arc.radius_mm = 600.0;
    arc.thickness_mm = 200.0;
    arc.sweep_start_rad = -0.25 * k_pi;
    arc.sweep_rad = k_pi;
    arc.length_mm = 1000.0;
    arc.arc_concave = true;
    arc.arc_edge = ArcEdge::k_straight;
    out.push_back({"arc level straight", arc, V{1100, 900, 1100}});

    StructurePrimitive arc_r = arc;
    arc_r.arc_edge = ArcEdge::k_rounded;
    out.push_back({"arc level rounded", arc_r, V{1100, 900, 1100}});

    StructurePrimitive arc_s = arc;
    arc_s.slope = 0.3;
    arc_s.arc_concave = false;
    arc_s.arc_edge = ArcEdge::k_rounded;
    out.push_back({"arc sloped rounded", arc_s, V{1100, 900, 1300}});

    StructurePrimitive arc_ss = arc;
    arc_ss.slope = -0.25;
    out.push_back({"arc sloped straight", arc_ss, V{1100, 900, 1300}});

    StructurePrimitive fr;
    fr.kind = StructureKind::k_frustum;
    fr.center_z_mm = k_lift_mm;
    fr.half_z_mm = 500.0;
    fr.radius_mm = 500.0;
    fr.top_radius_mm = 200.0;
    out.push_back({"frustum", fr, V{900, 900, 900}});

    out.push_back({"sphere", sphere(500.0), V{900, 900, 900}});

    StructurePrimitive corner;
    corner.kind = StructureKind::k_bend;
    corner.center_z_mm = k_lift_mm;
    corner.yaw_rad = 0.3;
    corner.bend_radius_mm = 800.0;
    corner.bend_rad = 0.5 * k_pi;
    corner.radius_mm = 400.0;
    corner.thickness_mm = 150.0;
    corner.sweep_start_rad = 0.0;
    corner.sweep_rad = 0.5 * k_pi;
    corner.arc_edge = ArcEdge::k_rounded;
    // Sample around the middle of the pipe (bend_radius out along yaw + bend_rad / 2).
    double const mid = corner.yaw_rad + 0.25 * k_pi;
    out.push_back({"bend corner", corner, V{1000, 1000, 800},
                   V{800.0 * std::cos(mid), 800.0 * std::sin(mid), 0.0}});

    StructurePrimitive bowl;
    bowl.kind = StructureKind::k_bend;
    bowl.center_z_mm = k_lift_mm;
    bowl.bend_radius_mm = 0.0;
    bowl.bend_rad = 2.0 * k_pi;
    bowl.radius_mm = 800.0;
    bowl.thickness_mm = 150.0;
    bowl.sweep_start_rad = 0.0;
    bowl.sweep_rad = 0.5 * k_pi;
    bowl.arc_edge = ArcEdge::k_rounded;
    out.push_back({"bend bowl", bowl, V{1200, 1200, 1200}});

    StructurePrimitive cap;
    cap.kind = StructureKind::k_capsule;
    cap.center_z_mm = k_lift_mm;
    cap.radius_mm = 300.0;
    cap.half_z_mm = 400.0;
    out.push_back({"capsule upright", cap, V{900, 900, 1000}});

    StructurePrimitive capp = cap;
    capp.yaw_rad = -0.8;
    capp.pitch_rad = 0.6;
    out.push_back({"capsule pitched", capp, V{1000, 1000, 1000}});

    return out;
}

TEST(SegmentSolidLengthTest, EveryStructureKindMatchesTheDenseOracle) {
    std::uint32_t seed = 100;
    for (KindCase const& c : kindCases()) {
        SCOPED_TRACE(c.name);
        GameMap const map = mapWith({c.s});
        V const centre{c.s.center_x_mm + c.offset.x, c.s.center_y_mm + c.offset.y,
                       c.s.center_z_mm + c.offset.z};
        int const met = expectMatchesOracle(map, centre, c.half, seed++);
        EXPECT_GE(met, 4) << "setup: too few segments met the solid";
    }
}

// --- terrain ----------------------------------------------------------------------------------

TEST(SegmentSolidLengthTest, VerticalSegmentThroughAFlatFloorCountsTheDepthBelowIt) {
    GameMap const map = flatGroundMap();
    EXPECT_NEAR(segmentSolidLength(map, V{300, -700, 1000}, V{300, -700, -500}), 500.0, k_exact_mm);
}

GameMap rollingMultiCellLayer() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double x, double y) {
        return 900.0 * std::sin(x / 2500.0) + 600.0 * std::cos(y / 1900.0) + 0.1 * x;
    }));
    buildRegionIndex(&map);
    return map;
}

TEST(SegmentSolidLengthTest, SlopedMultiCellLayerMatchesTheOracle) {
    GameMap const map = rollingMultiCellLayer();
    EXPECT_GE(expectMatchesOracle(map, V{0, 0, 0}, V{6000, 6000, 2000}, /*seed=*/11, 12), 3);
}

// --- regions ----------------------------------------------------------------------------------

TEST(SegmentSolidLengthTest, VoidShaftDownItsAxisCrossesNothing) {
    GameMap const map = flatSlabWithShaft();
    EXPECT_NEAR(segmentSolidLength(map, V{0, 0, 5000}, V{0, 0, 1000}), 0.0, k_exact_mm);
    // Beside the shaft the same drop crosses the whole slab (sanity of the fixture).
    EXPECT_NEAR(segmentSolidLength(map, V{5000, 0, 5000}, V{5000, 0, 1000}), 1000.0, k_exact_mm);
}

TEST(SegmentSolidLengthTest, ZSpanSolidRegionCrossedVerticallyGivesItsSpan) {
    GameMap map = flatGroundMap();
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_z_span;
    r.center_x_mm = 1000.0;
    r.center_y_mm = 0.0;
    r.radius_mm = 1500.0;
    r.z_min_mm = 2000.0;
    r.z_max_mm = 3500.0;
    map.regions.push_back(r);
    buildRegionIndex(&map);
    EXPECT_NEAR(segmentSolidLength(map, V{1200, 300, 5000}, V{1200, 300, 1000}), 1500.0,
                k_exact_mm);
}

TEST(SegmentSolidLengthTest, LayerOffsetRegionMatchesTheOracle) {
    GameMap const map = curvedFloorHalfHeightDivider();
    // Segments crossing the divider (along y = 0) above the undulating floor.
    EXPECT_GE(expectMatchesOracle(map, V{0, 0, 2500}, V{5000, 1500, 2500}, /*seed=*/21, 12), 3);
}

TEST(SegmentSolidLengthTest, WallRegionCrossedInPlanMatchesTheOracle) {
    GameMap const map = halfHeightDivider();
    // Horizontal crossings of the wall below and above its top, and oblique ones through it.
    std::vector<std::pair<V, V>> const fixed = {{V{100, -1500, 1200}, V{-400, 1500, 1200}},
                                                {V{100, -1500, 3000}, V{-400, 1500, 3000}}};
    EXPECT_NEAR(segmentSolidLength(map, fixed[0].first, fixed[0].second),
                oracleLength(map, fixed[0].first, fixed[0].second), k_oracle_mm);
    EXPECT_NEAR(segmentSolidLength(map, fixed[1].first, fixed[1].second), 0.0, k_exact_mm);
    EXPECT_GE(expectMatchesOracle(map, V{0, 0, 2000}, V{4000, 1500, 1800}, /*seed=*/31, 12), 3);
    // Past the wall's end cap.
    EXPECT_GE(expectMatchesOracle(map, V{7800, 0, 1500}, V{1500, 1500, 1200}, /*seed=*/32, 8), 1);
}

GameMap polygonRegionMap() {
    GameMap map = flatGroundMap();
    std::vector<RegionPoint> const pts = {{-2000, -1500}, {1500, -2200}, {2500, 500},
                                          {300, 2400},    {-1200, 900},  {-2400, 1200}};
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_z_span;
    r.z_min_mm = 1000.0;
    r.z_max_mm = 2500.0;
    r.first_point = static_cast<std::uint32_t>(map.region_points.size());
    r.point_count = static_cast<std::uint32_t>(pts.size());
    map.region_points.insert(map.region_points.end(), pts.begin(), pts.end());
    map.regions.push_back(r);
    buildRegionIndex(&map);
    return map;
}

TEST(SegmentSolidLengthTest, PolygonRegionCrossedInPlanMatchesTheOracle) {
    GameMap const map = polygonRegionMap();
    EXPECT_GE(expectMatchesOracle(map, V{0, 0, 1750}, V{3500, 3500, 1200}, /*seed=*/41, 12), 3);
}

TEST(SegmentSolidLengthTest, PrecomputedRegionBoxesGiveTheSameLengthBitForBit) {
    struct Case {
        GameMap map;
        V centre;
        V half;
    };
    std::vector<Case> const cases = {
        {polygonRegionMap(), V{0, 0, 1750}, V{3500, 3500, 1200}},
        {halfHeightDivider(), V{0, 0, 2000}, V{4000, 1500, 1800}},
        {curvedFloorHalfHeightDivider(), V{0, 0, 2500}, V{5000, 1500, 2500}},
        {flatSlabWithShaft(), V{0, 0, 3000}, V{6000, 6000, 2500}},
    };
    int met = 0;
    std::uint32_t seed = 51;
    for (Case const& c : cases) {
        ASSERT_FALSE(c.map.regions.empty());
        std::vector<RegionPlanBox> const boxes = regionPlanBoxes(c.map);
        ASSERT_EQ(boxes.size(), c.map.regions.size());
        for (auto const& [a, b] : randomSegments(c.centre, c.half, 24, seed++)) {
            double const want = segmentSolidLength(c.map, a, b);
            EXPECT_EQ(segmentSolidLength(c.map, boxes, a, b), want);
            EXPECT_EQ(segmentSolidLength(c.map, boxes, a, b, 10.0) >= 10.0, want >= 10.0);
            if (want > 1.0) ++met;
        }
    }
    EXPECT_GE(met, 8) << "setup: too few segments met solid";
}

TEST(SegmentSolidLengthTest, StopAtAboveTheTerrainLengthReturnsItExactly) {
    GameMap const map = rollingMultiCellLayer();
    int stopped = 0;
    for (auto const& [a, b] : randomSegments(V{0, 0, 0}, V{6000, 6000, 2000}, 24, /*seed=*/61)) {
        double const full = segmentSolidLength(map, a, b);
        if (full > 2.0) {
            EXPECT_GE(segmentSolidLength(map, a, b, 1.0), 1.0);
            ++stopped;
        }
        EXPECT_EQ(segmentSolidLength(map, a, b, full + 1.0), full);
    }
    EXPECT_GE(stopped, 3) << "setup: too few segments crossed the terrain";
}

// --- off the map ------------------------------------------------------------------------------

TEST(SegmentSolidLengthTest, SegmentLeavingTheMapFollowsTheEdgeColumnLikeTheOracle) {
    GameMap const map = rollingMultiCellLayer();  // 16 m square, edges at +-8000 mm
    std::vector<std::pair<V, V>> const segs = {
        {V{6000, 1000, 1500}, V{12000, 2500, -1500}},
        {V{-5000, -7000, 500}, V{-11000, -11000, -800}},
        {V{9000, -3000, 2000}, V{10500, 4000, -2000}},  // wholly outside
    };
    for (auto const& [a, b] : segs) {
        EXPECT_NEAR(segmentSolidLength(map, a, b), oracleLength(map, a, b), k_oracle_mm);
    }
}

// --- broad phase ------------------------------------------------------------------------------

TEST(SegmentSolidLengthTest, StructureGridDoesNotChangeTheResult) {
    GameMap with_grid = flatGroundMap();
    std::mt19937 rng(5);
    std::uniform_real_distribution<double> pos(-7000.0, 7000.0);
    std::uniform_real_distribution<double> ext(50.0, 400.0);
    std::uniform_real_distribution<double> ang(-k_pi, k_pi);
    for (int i = 0; i < 400; ++i) {
        StructurePrimitive s = box(ext(rng), ext(rng), ext(rng));
        s.center_x_mm = pos(rng);
        s.center_y_mm = pos(rng);
        s.center_z_mm = 300.0 + 0.2 * (pos(rng) + 7000.0);
        s.yaw_rad = ang(rng);
        if (i % 3 == 0) {
            s.kind = StructureKind::k_sphere;
            s.radius_mm = ext(rng);
        }
        with_grid.structures.push_back(s);
    }
    with_grid.structure_grid = buildStructureGrid(with_grid.structures);
    ASSERT_TRUE(structureGridCovers(with_grid.structure_grid, with_grid.structures.size()));
    GameMap without_grid = with_grid;
    without_grid.structure_grid = StructureGrid{};
    ASSERT_FALSE(structureGridCovers(without_grid.structure_grid, without_grid.structures.size()));

    int met = 0;
    for (auto const& [a, b] : randomSegments(V{0, 0, 1700}, V{7000, 7000, 1500}, 40, 9)) {
        double const got = segmentSolidLength(with_grid, a, b);
        EXPECT_NEAR(got, segmentSolidLength(without_grid, a, b), k_exact_mm);
        if (got > 1.0) ++met;
    }
    EXPECT_GE(met, 5) << "setup: too few segments met a structure";
}

}  // namespace
}  // namespace unbound
