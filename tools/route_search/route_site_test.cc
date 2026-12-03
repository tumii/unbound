/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The site survey on flatFlagCourse plus structures and terrain edits: the access fan, the access
// gates, the spawn launches, the jump window and the survey's text lines.

#include "tools/route_search/route_site.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "tools/route_search/route_run.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

constexpr double k_pi = std::numbers::pi;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

/// An axis-aligned solid box with the given extents, mm.
StructurePrimitive solid(double x0, double x1, double y0, double y1, double z0, double z1) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = (x0 + x1) / 2.0;
    s.center_y_mm = (y0 + y1) / 2.0;
    s.center_z_mm = (z0 + z1) / 2.0;
    s.half_x_mm = (x1 - x0) / 2.0;
    s.half_y_mm = (y1 - y0) / 2.0;
    s.half_z_mm = (z1 - z0) / 2.0;
    return s;
}

void addStructures(GameMap* map, std::vector<StructurePrimitive> const& add) {
    map->structures.insert(map->structures.end(), add.begin(), add.end());
    map->structure_grid = buildStructureGrid(map->structures);
}

// A block around the origin with a straight tunnel along y through it (6 m wide, 6 m high), far
// taller than the slice's band.
std::vector<StructurePrimitive> tunnelBlock() {
    return {
        solid(-43000.0, -3000.0, -40000.0, 40000.0, -10000.0, 70000.0),
        solid(3000.0, 43000.0, -40000.0, 40000.0, -10000.0, 70000.0),
        solid(-3000.0, 3000.0, -40000.0, 40000.0, 6000.0, 70000.0),
    };
}

constexpr StandPoint k_origin{0, 0, 0};
constexpr StandPoint k_toward_y{0, 10000, 0};  // front along +y

TEST(AccessFan, FlatCourseIsOpenOnEveryBearing) {
    GameMap const map = flatFlagCourse();
    AccessFan const fan = accessFan(map, k_origin, StandPoint{10000, 0, 0});
    for (int k = 0; k < k_access_bearings; ++k) {
        EXPECT_TRUE(fan.open[k]) << "bearing " << k;
        EXPECT_EQ(fan.rim_dz_m[k], fan.rim_dz_m[0]) << "bearing " << k;
    }
}

TEST(AccessFan, TunnelIsOpenExactlyAlongItsAxisCountedFromFront) {
    GameMap map = flatFlagCourse();
    addStructures(&map, tunnelBlock());
    // Front is +y, so the tunnel runs along bearing 0 (front) and bearing 16 (back).
    AccessFan const fan = accessFan(map, k_origin, k_toward_y);
    for (int k = 0; k < k_access_bearings; ++k) {
        EXPECT_EQ(fan.open[k], k == 0 || k == 16) << "bearing " << k;
    }
    // The same block seen with front along +x: the axis is now left and right.
    AccessFan const side = accessFan(map, k_origin, StandPoint{10000, 0, 0});
    for (int k = 0; k < k_access_bearings; ++k) {
        EXPECT_EQ(side.open[k], k == 8 || k == 24) << "bearing " << k;
    }
}

TEST(AccessFan, ClosedBoxIsClosedOnEveryBearing) {
    GameMap map = flatFlagCourse();
    addStructures(&map, tunnelBlock());
    addStructures(&map, {solid(-3000.0, 3000.0, 30000.0, 40000.0, -10000.0, 70000.0),
                         solid(-3000.0, 3000.0, -40000.0, -30000.0, -10000.0, 70000.0)});
    AccessFan const fan = accessFan(map, k_origin, k_toward_y);
    for (int k = 0; k < k_access_bearings; ++k) EXPECT_FALSE(fan.open[k]) << "bearing " << k;
}

// Four walls around the origin, 10..14 m out, rising to `top_mm`.
std::vector<StructurePrimitive> pitWalls(double top_mm) {
    return {
        solid(10000.0, 14000.0, -14000.0, 14000.0, -10000.0, top_mm),
        solid(-14000.0, -10000.0, -14000.0, 14000.0, -10000.0, top_mm),
        solid(-14000.0, 14000.0, 10000.0, 14000.0, -10000.0, top_mm),
        solid(-14000.0, 14000.0, -14000.0, -10000.0, -10000.0, top_mm),
    };
}

TEST(AccessFan, PitDeeperThanTheBandIsClosedOnEveryBearing) {
    GameMap map = flatFlagCourse();
    addStructures(&map, pitWalls(60000.0));
    AccessFan const fan = accessFan(map, k_origin, k_toward_y);
    for (int k = 0; k < k_access_bearings; ++k) EXPECT_FALSE(fan.open[k]) << "bearing " << k;
}

TEST(AccessFan, PitShallowerThanTheBandIsOpenOnEveryBearing) {
    GameMap map = flatFlagCourse();
    addStructures(&map, pitWalls(30000.0));
    AccessFan const fan = accessFan(map, k_origin, k_toward_y);
    for (int k = 0; k < k_access_bearings; ++k) EXPECT_TRUE(fan.open[k]) << "bearing " << k;
}

// accessGates on team 1: the enemy stand is team 2's, front toward team 1's stand (-x).
StandPoint enemyOf1(GameMap const& map) { return routeStands(map, 1)->enemy; }

// A thin pillar 30 m out on each absolute fan bearing in `closed` around team 1's enemy stand.
void closeBearings(GameMap* map, std::set<int> const& closed) {
    StandPoint const e = enemyOf1(*map);
    std::vector<StructurePrimitive> pillars;
    for (int k : closed) {
        double const a = k_pi + k * 2.0 * k_pi / k_access_bearings;
        StructurePrimitive p = solid(-1500.0, 1500.0, -1500.0, 1500.0, -10000.0, 70000.0);
        p.center_x_mm = static_cast<double>(e.x_mm) + 30000.0 * std::cos(a);
        p.center_y_mm = static_cast<double>(e.y_mm) + 30000.0 * std::sin(a);
        p.yaw_rad = a;
        pillars.push_back(p);
    }
    addStructures(map, pillars);
}

std::set<int> allBut(std::set<int> const& open) {
    std::set<int> closed;
    for (int k = 0; k < k_access_bearings; ++k)
        if (!open.contains(k)) closed.insert(k);
    return closed;
}

std::set<int> range(int first, int count) {
    std::set<int> out;
    for (int i = 0; i < count; ++i) out.insert((first + i) % k_access_bearings);
    return out;
}

TEST(AccessGates, AllOpenGivesFourSectorsFrontLeftBackRight) {
    GameMap const map = flatFlagCourse();
    std::vector<AccessGate> const gates = accessGates(map, 1);
    ASSERT_EQ(gates.size(), 4u);
    StandPoint const e = enemyOf1(map);
    for (std::size_t i = 0; i < gates.size(); ++i) {
        EXPECT_EQ(gates[i].centre_half, static_cast<std::int32_t>(16 * i));
        EXPECT_EQ(gates[i].width, 8);
        EXPECT_EQ(gates[i].drop_mm, 0);
    }
    // Front points toward the own stand (-x); left is CCW of front (-y), then back, then right.
    EXPECT_EQ(gates[0].gate, (RouteWaypoint{e.x_mm - k_gate_mm, e.y_mm}));
    EXPECT_EQ(gates[1].gate, (RouteWaypoint{e.x_mm, e.y_mm - k_gate_mm}));
    EXPECT_EQ(gates[2].gate, (RouteWaypoint{e.x_mm + k_gate_mm, e.y_mm}));
    EXPECT_EQ(gates[3].gate, (RouteWaypoint{e.x_mm, e.y_mm + k_gate_mm}));
}

TEST(AccessGates, NoneOpenGivesNoGates) {
    GameMap map = flatFlagCourse();
    closeBearings(&map, range(0, k_access_bearings));
    EXPECT_TRUE(accessGates(map, 1).empty());
}

TEST(AccessGates, RunOfTwelveSplitsIntoTwoPiecesOfSix) {
    GameMap map = flatFlagCourse();
    closeBearings(&map, allBut(range(2, 12)));
    std::vector<AccessGate> const gates = accessGates(map, 1);
    ASSERT_EQ(gates.size(), 2u);
    EXPECT_EQ(gates[0].width, 6);
    EXPECT_EQ(gates[1].width, 6);
    EXPECT_EQ(gates[0].centre_half, 2 * 2 + 6 - 1);
    EXPECT_EQ(gates[1].centre_half, 2 * 8 + 6 - 1);
}

TEST(AccessGates, RunOfNineSplitsByIntegerDivision) {
    GameMap map = flatFlagCourse();
    closeBearings(&map, allBut(range(4, 9)));
    std::vector<AccessGate> const gates = accessGates(map, 1);
    ASSERT_EQ(gates.size(), 2u);
    // Offsets [0, 4) and [4, 9): widths 4 then 5.
    EXPECT_EQ(gates[0].width, 4);
    EXPECT_EQ(gates[1].width, 5);
    EXPECT_EQ(gates[0].centre_half, 2 * 4 + 4 - 1);
    EXPECT_EQ(gates[1].centre_half, 2 * 8 + 5 - 1);
}

TEST(AccessGates, RunThroughBearingZeroIsOneRun) {
    GameMap map = flatFlagCourse();
    closeBearings(&map, allBut(range(28, 8)));
    std::vector<AccessGate> const gates = accessGates(map, 1);
    ASSERT_EQ(gates.size(), 1u);
    EXPECT_EQ(gates[0].width, 8);
    EXPECT_EQ(gates[0].centre_half, (2 * 28 + 8 - 1) % 64);
}

TEST(AccessGates, RunsComeInOrderAfterTheFirstClosedBearing) {
    GameMap map = flatFlagCourse();
    std::set<int> open = range(30, 4);  // 30, 31, 0, 1: one run through bearing 0
    for (int k : range(10, 3)) open.insert(k);
    closeBearings(&map, allBut(open));
    std::vector<AccessGate> const gates = accessGates(map, 1);
    ASSERT_EQ(gates.size(), 2u);
    EXPECT_EQ(gates[0].centre_half, 2 * 10 + 3 - 1);
    EXPECT_EQ(gates[0].width, 3);
    EXPECT_EQ(gates[1].centre_half, (2 * 30 + 4 - 1) % 64);
    EXPECT_EQ(gates[1].width, 4);
}

TEST(AccessGates, GatesOutsideThePlayBoundsAreDropped) {
    GameMap map = flatFlagCourse();
    StandPoint const e = enemyOf1(map);
    // Keeps the front gate only: left/right lie 120 m out in y, back 120 m beyond the stand in x.
    map.play_bounds =
        PlayBoundsMm{-900000.0, static_cast<double>(e.x_mm) + 110000.0, -100000.0, 100000.0};
    std::vector<AccessGate> const gates = accessGates(map, 1);
    ASSERT_EQ(gates.size(), 1u);
    EXPECT_EQ(gates[0].centre_half, 0);
    EXPECT_EQ(gates[0].gate, (RouteWaypoint{e.x_mm - k_gate_mm, e.y_mm}));
}

TEST(JumpLandingWindow, IsAPositiveIntervalOfWholeProfileSteps) {
    for (suit::SuitType s : k_suits) {
        auto const [lo, hi] = jumpLandingWindow(s);
        EXPECT_GT(lo, 0);
        EXPECT_LT(lo, hi);
        EXPECT_EQ(lo % k_profile_step_mm, 0);
        EXPECT_EQ(hi % k_profile_step_mm, 0);
    }
}

TEST(SpawnLaunches, FlatCourseHasNone) {
    GameMap const map = flatFlagCourse();
    for (suit::SuitType s : k_suits) {
        EXPECT_TRUE(spawnLaunches(map, 1, s).empty());
        EXPECT_TRUE(spawnLaunches(map, 2, s).empty());
    }
}

// The course with layer 0 falling at a 15 % grade toward +y wherever y > 0.
GameMap slopeCourse() {
    GameMap map = flatFlagCourse();
    MapLayer& l = map.layers[0];
    double const cell_mm = map.cell_size_m * 1000.0;
    for (std::uint32_t iy = 0; iy < l.grid_height; ++iy) {
        double const y_mm = iy * cell_mm - map.depth_m * 500.0;
        float const h_m = y_mm > 0.0 ? static_cast<float>(-0.15 * y_mm / 1000.0) : 0.0f;
        for (std::uint32_t ix = 0; ix < l.grid_width; ++ix) {
            std::size_t const c = static_cast<std::size_t>(iy) * l.grid_width + ix;
            l.heights_m[c] = h_m;
            if (y_mm > 0.0) {
                double const n = std::sqrt(1.0 + 0.15 * 0.15);
                l.normals_xyz_m[3 * c + 1] = static_cast<float>(0.15 / n);
                l.normals_xyz_m[3 * c + 2] = static_cast<float>(1.0 / n);
            }
        }
    }
    return map;
}

int bearingSteps(std::int32_t a, std::int32_t b) {
    int const d = std::abs(a - b) % k_launch_bearings;
    return std::min(d, k_launch_bearings - d);
}

double dist(RouteWaypoint const& a, RouteWaypoint const& b) {
    return std::hypot(static_cast<double>(a.x_mm - b.x_mm), static_cast<double>(a.y_mm - b.y_mm));
}

TEST(SpawnLaunches, SlopeGivesLaunchesDownTheSlopeOnly) {
    GameMap const map = slopeCourse();
    for (suit::SuitType s : k_suits) {
        std::vector<Launch> const launches = spawnLaunches(map, 1, s);
        EXPECT_FALSE(launches.empty());
        std::size_t downhill = 0;
        std::size_t jump = 0;
        bool seen_jump = false;
        for (Launch const& l : launches) {
            // Bearings with a +y component: 1..7 (22.5 deg steps CCW from +x).
            EXPECT_GE(l.bearing, 1);
            EXPECT_LE(l.bearing, 7);
            EXPECT_GT(l.drop_mm, 0);
            if (l.kind == LaunchKind::k_downhill) {
                EXPECT_FALSE(seen_jump) << "downhill launches come first";
                EXPECT_FALSE(l.second.has_value());
                ++downhill;
            } else {
                seen_jump = true;
                EXPECT_TRUE(l.second.has_value());
                ++jump;
            }
        }
        EXPECT_GT(downhill, 0u);
        EXPECT_LE(downhill, k_launches_per_kind);
        EXPECT_LE(jump, k_launches_per_kind);
    }
}

TEST(SpawnLaunches, KeptLaunchesSortByDropAndHoldTheSpacing) {
    GameMap const map = slopeCourse();
    for (suit::SuitType s : k_suits) {
        std::vector<Launch> const launches = spawnLaunches(map, 1, s);
        for (std::size_t i = 0; i < launches.size(); ++i) {
            for (std::size_t j = i + 1; j < launches.size(); ++j) {
                if (launches[i].kind != launches[j].kind) continue;
                EXPECT_GE(launches[i].drop_mm, launches[j].drop_mm);
                bool const close = dist(launches[i].spawn, launches[j].spawn) < k_launch_spacing_mm;
                bool const near_bearing = bearingSteps(launches[i].bearing, launches[j].bearing) <=
                                          k_launch_spacing_bearings;
                EXPECT_FALSE(close && near_bearing) << "launches " << i << " and " << j;
            }
        }
    }
}

TEST(SpawnLaunches, JumpLandsInsideTheSuitsWindow) {
    GameMap const map = slopeCourse();
    for (suit::SuitType s : k_suits) {
        auto const [lo, hi] = jumpLandingWindow(s);
        double const top =
            std::min<double>(static_cast<double>(hi), (k_profile_samples - 1) * k_profile_step_mm);
        for (Launch const& l : spawnLaunches(map, 1, s)) {
            if (l.kind != LaunchKind::k_jump) continue;
            double const d = dist(l.spawn, l.first);
            EXPECT_GE(d, static_cast<double>(lo - k_profile_step_mm));
            EXPECT_LE(d, top + static_cast<double>(k_profile_step_mm));
        }
    }
}

std::string fmt(char const* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}

TEST(SurveyLines, FlatCourseFormatPerLineKind) {
    GameMap const map = flatFlagCourse();
    std::vector<std::string> expected;
    for (std::uint8_t t : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::string const et = std::to_string(t);
        expected.push_back("survey fan map=flat enemy_of=" + et +
                           " fan=" + std::string(k_access_bearings, 'o'));
        for (AccessGate const& g : accessGates(map, t)) {
            expected.push_back(
                "survey gate map=flat enemy_of=" + et +
                " rel_deg=" + fmt("%.2f", g.centre_half * 5.625) +
                " width=" + std::to_string(g.width) + " x_mm=" + std::to_string(g.gate.x_mm) +
                " y_mm=" + std::to_string(g.gate.y_mm) + " drop_mm=" + std::to_string(g.drop_mm));
        }
    }
    EXPECT_EQ(surveyLines(map, "flat", 1, suit::SuitType::k_medium), expected);
    ASSERT_EQ(expected.size(), 10u);
    EXPECT_EQ(expected[1].substr(0, expected[1].find(" width")),
              "survey gate map=flat enemy_of=1 rel_deg=0.00");
    EXPECT_EQ(expected[2].substr(0, expected[2].find(" width")),
              "survey gate map=flat enemy_of=1 rel_deg=90.00");
}

TEST(SurveyLines, TeamTwoListsItsOwnEnemyFirst) {
    GameMap const map = flatFlagCourse();
    std::vector<std::string> const lines = surveyLines(map, "flat", 2, suit::SuitType::k_light);
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines.front().rfind("survey fan map=flat enemy_of=2 ", 0), 0u);
}

}  // namespace
}  // namespace unbound::route_search
