/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/overview/overview_structure_levels.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_primitive.hpp"

// overviewQuads (one footprint quad per structure, a corner bend split into ring segments whose
// radii follow the documented inner/outer rule) and buildOverviewStructureLevels (the skip rule,
// one entry per quad, the level each entry goes to, colours, order), on hand-built maps and the
// baked ubd_cave and ubd_skatepark.
namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi;
constexpr double k_eps = 1e-6;

using Quad = std::array<FootprintPoint, 4>;

double signedArea(Quad const& q) {
    double a = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        FootprintPoint const& p = q[i];
        FootprintPoint const& n = q[(i + 1) % 4];
        a += p.x_mm * n.y_mm - n.x_mm * p.y_mm;
    }
    return a / 2.0;
}

// Inside or on a counter-clockwise convex quad.
bool contains(Quad const& q, double x, double y) {
    for (std::size_t i = 0; i < 4; ++i) {
        FootprintPoint const& a = q[i];
        FootprintPoint const& b = q[(i + 1) % 4];
        if ((b.x_mm - a.x_mm) * (y - a.y_mm) - (b.y_mm - a.y_mm) * (x - a.x_mm) < -k_eps) {
            return false;
        }
    }
    return true;
}

StructurePrimitive boxAt(double cx, double cy, double cz, double half_z) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = 500.0;
    s.half_y_mm = 500.0;
    s.half_z_mm = half_z;
    return s;
}

// A concave corner bend: ride radius 1000 mm, wall 300 mm, centreline radius 10 m.
StructurePrimitive cornerBend(double bend_rad, double sweep_start, double sweep) {
    StructurePrimitive s;
    s.kind = StructureKind::k_bend;
    s.center_x_mm = 500.0;
    s.center_y_mm = -200.0;
    s.center_z_mm = 1500.0;
    s.yaw_rad = 0.3;
    s.radius_mm = 1000.0;
    s.thickness_mm = 300.0;
    s.arc_concave = true;
    s.sweep_start_rad = sweep_start;
    s.sweep_rad = sweep;
    s.bend_radius_mm = 10'000.0;
    s.bend_rad = bend_rad;
    return s;
}

double distance(StructurePrimitive const& s, FootprintPoint const& p) {
    return std::hypot(p.x_mm - s.center_x_mm, p.y_mm - s.center_y_mm);
}

std::pair<double, double> cornerDistanceRange(StructurePrimitive const& s,
                                              std::vector<Quad> const& quads) {
    double lo = 1e300;
    double hi = 0.0;
    for (Quad const& q : quads) {
        for (FootprintPoint const& p : q) {
            lo = std::min(lo, distance(s, p));
            hi = std::max(hi, distance(s, p));
        }
    }
    return {lo, hi};
}

// Floor 0 m, ceiling 20 m, top 60 m, all flat: levels on layers 0 and 2.
GameMap twoLevelMap() {
    GameMap map = flatFloor();
    map.layers.clear();
    for (double h : {0.0, 20'000.0, 60'000.0}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(9, 9, 2000.0, [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    return map;
}

constexpr std::array<std::uint32_t, 2> k_two_levels{0u, 2u};
constexpr std::array<std::uint32_t, 1> k_one_level{0u};

// -- overviewQuads ------------------------------------------------------------------------------

TEST(OverviewQuadsTest, ABoxGivesItsFootprint) {
    StructurePrimitive s = boxAt(300.0, 700.0, 1000.0, 500.0);
    s.yaw_rad = 0.4;
    std::vector<Quad> const quads = overviewQuads(s);
    ASSERT_EQ(quads.size(), 1u);
    EXPECT_EQ(quads[0], structureFootprint(s).corners);
}

TEST(OverviewQuadsTest, ABowlBendGivesItsFootprint) {
    StructurePrimitive s = cornerBend(k_pi, 0.0, k_pi / 2.0);
    s.bend_radius_mm = 0.0;
    std::vector<Quad> const quads = overviewQuads(s);
    ASSERT_EQ(quads.size(), 1u);
    EXPECT_EQ(quads[0], structureFootprint(s).corners);
}

TEST(OverviewQuadsTest, AFullRingGivesThirtySixSegments) {
    EXPECT_EQ(overviewQuads(cornerBend(2.0 * k_pi, 0.0, 2.0 * k_pi)).size(), 36u);
}

TEST(OverviewQuadsTest, AQuarterBendGivesNineSegments) {
    EXPECT_EQ(overviewQuads(cornerBend(k_pi / 2.0, 0.0, 2.0 * k_pi)).size(), 9u);
}

TEST(OverviewQuadsTest, AFiveDegreeBendGivesOneSegment) {
    EXPECT_EQ(overviewQuads(cornerBend(5.0 * k_pi / 180.0, 0.0, 2.0 * k_pi)).size(), 1u);
}

TEST(OverviewQuadsTest, EverySegmentIsCounterClockwise) {
    for (double bend : {2.0 * k_pi, k_pi / 2.0, 5.0 * k_pi / 180.0}) {
        for (Quad const& q : overviewQuads(cornerBend(bend, 0.0, 2.0 * k_pi))) {
            EXPECT_GT(signedArea(q), 0.0) << "bend_rad " << bend;
        }
    }
}

TEST(OverviewQuadsTest, NoRingSegmentContainsTheBendCentre) {
    StructurePrimitive const s = cornerBend(2.0 * k_pi, 0.0, 2.0 * k_pi);
    for (Quad const& q : overviewQuads(s)) {
        EXPECT_FALSE(contains(q, s.center_x_mm, s.center_y_mm));
    }
}

TEST(OverviewQuadsTest, RingCornersLieBetweenInnerAndTheWidenedOuterRadius) {
    StructurePrimitive const s = cornerBend(2.0 * k_pi, 0.0, 2.0 * k_pi);
    double const inner = s.bend_radius_mm - (s.radius_mm + s.thickness_mm);
    double const outer = s.bend_radius_mm + (s.radius_mm + s.thickness_mm);
    double const d = 2.0 * k_pi / 36.0;
    std::vector<Quad> const quads = overviewQuads(s);
    for (Quad const& q : quads) {
        for (FootprintPoint const& p : q) {
            EXPECT_GE(distance(s, p), inner - k_eps);
            EXPECT_LE(distance(s, p), outer / std::cos(d / 2.0) + k_eps);
        }
    }
    auto const [lo, hi] = cornerDistanceRange(s, quads);
    EXPECT_NEAR(lo, inner, k_eps);
    EXPECT_NEAR(hi, outer / std::cos(d / 2.0), k_eps);
}

TEST(OverviewQuadsTest, EachSegmentHoldsTheMidRadiusPointAtItsMiddleAngle) {
    StructurePrimitive const s = cornerBend(2.0 * k_pi, 0.0, 2.0 * k_pi);
    double const inner = s.bend_radius_mm - (s.radius_mm + s.thickness_mm);
    double const outer = s.bend_radius_mm + (s.radius_mm + s.thickness_mm);
    double const d = 2.0 * k_pi / 36.0;
    double const mid_r = (inner + outer) / 2.0;
    std::vector<Quad> const quads = overviewQuads(s);
    ASSERT_EQ(quads.size(), 36u);
    for (std::size_t i = 0; i < quads.size(); ++i) {
        double const a = s.yaw_rad + (static_cast<double>(i) + 0.5) * d;
        EXPECT_TRUE(contains(quads[i], s.center_x_mm + mid_r * std::cos(a),
                             s.center_y_mm + mid_r * std::sin(a)))
            << "segment " << i;
    }
}

TEST(OverviewQuadsTest, ASectionSweptBelowItsAxisReachesBothSides) {
    StructurePrimitive const s = cornerBend(k_pi / 2.0, -k_pi / 2.0, k_pi);
    double const d = (k_pi / 2.0) / 9.0;
    auto const [lo, hi] = cornerDistanceRange(s, overviewQuads(s));
    EXPECT_NEAR(lo, s.bend_radius_mm - s.radius_mm - s.thickness_mm, k_eps);
    EXPECT_NEAR(hi, (s.bend_radius_mm + s.radius_mm + s.thickness_mm) / std::cos(d / 2.0), k_eps);
}

TEST(OverviewQuadsTest, ASectionSweptOnlyOutwardStartsAtTheCentreline) {
    StructurePrimitive const s = cornerBend(k_pi / 2.0, 0.0, k_pi / 2.0);
    double const d = (k_pi / 2.0) / 9.0;
    auto const [lo, hi] = cornerDistanceRange(s, overviewQuads(s));
    EXPECT_NEAR(lo, s.bend_radius_mm, k_eps);
    EXPECT_NEAR(hi, (s.bend_radius_mm + s.radius_mm + s.thickness_mm) / std::cos(d / 2.0), k_eps);
}

// -- OverviewStructureLevels::at ----------------------------------------------------------------

TEST(OverviewStructureLevelsTest, AtPastTheEndIsEmpty) {
    OverviewStructureLevels levels;
    EXPECT_TRUE(levels.at(0).empty());
    levels.levels.resize(1);
    levels.levels[0].push_back(OverviewStructure{});
    EXPECT_EQ(&levels.at(0), &levels.levels[0]);
    EXPECT_TRUE(levels.at(1).empty());
    EXPECT_TRUE(levels.at(1000).empty());
}

// -- buildOverviewStructureLevels ---------------------------------------------------------------

TEST(BuildOverviewStructureLevelsTest, OneListPerLevelLayer) {
    EXPECT_EQ(buildOverviewStructureLevels(twoLevelMap(), k_two_levels).levels.size(), 2u);
    EXPECT_EQ(buildOverviewStructureLevels(flatFloor(), k_one_level).levels.size(), 1u);
}

TEST(BuildOverviewStructureLevelsTest, ABoxOnTheFloorBelowTheTopIsOnLevelZero) {
    GameMap map = twoLevelMap();
    map.structures.push_back(boxAt(2000.0, 0.0, 1000.0, 1000.0));
    OverviewStructureLevels const levels = buildOverviewStructureLevels(map, k_two_levels);
    EXPECT_EQ(levels.at(0).size(), 1u);
    EXPECT_TRUE(levels.at(1).empty());
}

TEST(BuildOverviewStructureLevelsTest, ABoxStandingOnTheTopIsOnLevelOne) {
    GameMap map = twoLevelMap();
    map.structures.push_back(boxAt(2000.0, 0.0, 61'000.0, 1000.0));
    OverviewStructureLevels const levels = buildOverviewStructureLevels(map, k_two_levels);
    EXPECT_TRUE(levels.at(0).empty());
    EXPECT_EQ(levels.at(1).size(), 1u);
}

TEST(BuildOverviewStructureLevelsTest, ABuriedBoxIsOnNoLevel) {
    GameMap map = twoLevelMap();
    map.structures.push_back(boxAt(2000.0, 0.0, -5000.0, 1000.0));
    OverviewStructureLevels const levels = buildOverviewStructureLevels(map, k_two_levels);
    EXPECT_TRUE(levels.at(0).empty());
    EXPECT_TRUE(levels.at(1).empty());
}

TEST(BuildOverviewStructureLevelsTest, OnOneLevelEveryKeptStructureIsOnLevelZero) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(0.0, 0.0, 1000.0, 1000.0));
    map.structures.push_back(boxAt(2000.0, 0.0, 50'000.0, 1000.0));
    map.structures.push_back(boxAt(-2000.0, 0.0, -5000.0, 1000.0));  // buried: skipped
    OverviewStructureLevels const levels = buildOverviewStructureLevels(map, k_one_level);
    EXPECT_EQ(levels.at(0).size(), 2u);
}

TEST(BuildOverviewStructureLevelsTest, EachBendSegmentIsOneEntry) {
    GameMap map = flatFloor();
    StructurePrimitive const bend = cornerBend(k_pi / 2.0, 0.0, 2.0 * k_pi);
    map.structures.push_back(bend);
    OverviewStructureLevels const levels = buildOverviewStructureLevels(map, k_one_level);
    std::vector<Quad> const quads = overviewQuads(bend);
    ASSERT_EQ(levels.at(0).size(), quads.size());
    for (std::size_t i = 0; i < quads.size(); ++i) {
        EXPECT_EQ(levels.at(0)[i].corners, quads[i]) << "segment " << i;
    }
}

TEST(BuildOverviewStructureLevelsTest, EntriesKeepMapOrder) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(-3000.0, 0.0, 1000.0, 1000.0));
    StructurePrimitive const bend = cornerBend(k_pi / 2.0, 0.0, 2.0 * k_pi);
    map.structures.push_back(bend);
    map.structures.push_back(boxAt(3000.0, 0.0, 1000.0, 1000.0));
    OverviewStructureLevels const levels = buildOverviewStructureLevels(map, k_one_level);
    OverviewStructures const& list = levels.at(0);
    std::vector<Quad> const quads = overviewQuads(bend);
    ASSERT_EQ(list.size(), quads.size() + 2);
    EXPECT_EQ(list.front().corners, structureFootprint(map.structures[0]).corners);
    EXPECT_EQ(list.back().corners, structureFootprint(map.structures[2]).corners);
    for (std::size_t i = 0; i < quads.size(); ++i) {
        EXPECT_EQ(list[i + 1].corners, quads[i]);
    }
}

TEST(BuildOverviewStructureLevelsTest, FillIsTheStructuresAndRimItsDarkenedOpaqueFill) {
    GameMap map = twoLevelMap();
    StructurePrimitive box = boxAt(2000.0, 0.0, 1000.0, 1000.0);
    box.style.fill_color = {0.2f, 0.4f, 0.6f, 0.5f};
    map.structures.push_back(box);
    StructurePrimitive bend = cornerBend(k_pi / 2.0, 0.0, 2.0 * k_pi);
    bend.center_z_mm = 61'500.0;
    bend.style.fill_color = {0.9f, 0.1f, 0.3f, 1.0f};
    map.structures.push_back(bend);
    OverviewStructureLevels const levels = buildOverviewStructureLevels(map, k_two_levels);
    std::size_t seen = 0;
    for (OverviewStructures const& list : levels.levels) {
        for (OverviewStructure const& e : list) {
            ++seen;
            bool const is_box = e.fill == box.style.fill_color;
            LayerRgba const fill = is_box ? box.style.fill_color : bend.style.fill_color;
            EXPECT_EQ(e.fill, fill);
            EXPECT_FLOAT_EQ(e.rim.r, fill.r * k_overview_structure_rim_darken);
            EXPECT_FLOAT_EQ(e.rim.g, fill.g * k_overview_structure_rim_darken);
            EXPECT_FLOAT_EQ(e.rim.b, fill.b * k_overview_structure_rim_darken);
            EXPECT_FLOAT_EQ(e.rim.a, 1.0f);
        }
    }
    EXPECT_EQ(seen, 1u + overviewQuads(bend).size());
}

// -- baked maps ---------------------------------------------------------------------------------

TEST(BuildOverviewStructureLevelsBakedTest, CaveTopShowsNothing) {
    GameMap const map = loadMap("maps/ubd_cave.map.ubd");
    std::vector<std::uint32_t> const layers = overviewLevelLayers(map);
    ASSERT_GE(layers.size(), 2u);
    OverviewStructureLevels const levels = buildOverviewStructureLevels(map, layers);
    EXPECT_TRUE(levels.at(1).empty());
    EXPECT_FALSE(levels.at(0).empty());
}

// The black square was a corner bend's bounding quad over the cave centre. The axis walls and the
// plaza legitimately cover the origin, so the check is on corner-bend entries (by their fill).
TEST(BuildOverviewStructureLevelsBakedTest, NoCaveCornerBendEntryCoversTheOrigin) {
    GameMap const map = loadMap("maps/ubd_cave.map.ubd");
    OverviewStructureLevels const levels =
        buildOverviewStructureLevels(map, overviewLevelLayers(map));
    std::vector<LayerRgba> bend_fills;
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind == StructureKind::k_bend && s.bend_radius_mm > 0.0) {
            bend_fills.push_back(s.style.fill_color);
        }
    }
    ASSERT_FALSE(bend_fills.empty());
    for (OverviewStructure const& e : levels.at(0)) {
        if (std::find(bend_fills.begin(), bend_fills.end(), e.fill) == bend_fills.end()) continue;
        EXPECT_FALSE(contains(e.corners, 0.0, 0.0));
    }
}

TEST(BuildOverviewStructureLevelsBakedTest, CaveHighwayRingIsThirtySixSegmentsWithinItsRadii) {
    GameMap const map = loadMap("maps/ubd_cave.map.ubd");
    OverviewStructureLevels const levels =
        buildOverviewStructureLevels(map, overviewLevelLayers(map));
    std::size_t rings = 0;
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind != StructureKind::k_bend || s.bend_radius_mm <= 0.0 ||
            s.bend_rad < 2.0 * k_pi - 1e-9) {
            continue;
        }
        ++rings;
        std::vector<Quad> const quads = overviewQuads(s);
        ASSERT_EQ(quads.size(), 36u);
        double const r_out = s.radius_mm + (s.arc_concave ? s.thickness_mm : 0.0);
        double const d = s.bend_rad / 36.0;
        for (Quad const& q : quads) {
            for (FootprintPoint const& p : q) {
                EXPECT_GE(distance(s, p), std::max(0.0, s.bend_radius_mm - r_out) - k_eps);
                EXPECT_LE(distance(s, p), (s.bend_radius_mm + r_out) / std::cos(d / 2.0) + k_eps);
            }
        }
        // The ring's colour (obsidian) marks exactly its 36 segments in the lists.
        std::size_t same_fill = 0;
        for (OverviewStructures const& list : levels.levels) {
            same_fill += static_cast<std::size_t>(std::count_if(
                list.begin(), list.end(),
                [&s](OverviewStructure const& e) { return e.fill == s.style.fill_color; }));
        }
        EXPECT_EQ(same_fill, 36u);
    }
    EXPECT_EQ(rings, 1u);
}

TEST(BuildOverviewStructureLevelsBakedTest, SkateparkShowsStructuresOnBothLevels) {
    GameMap const map = loadMap("maps/ubd_skatepark.map.ubd");
    std::vector<std::uint32_t> const layers = overviewLevelLayers(map);
    ASSERT_EQ(layers.size(), 2u);
    OverviewStructureLevels const levels = buildOverviewStructureLevels(map, layers);
    EXPECT_FALSE(levels.at(0).empty());
    EXPECT_FALSE(levels.at(1).empty());
}

}  // namespace
}  // namespace unbound
