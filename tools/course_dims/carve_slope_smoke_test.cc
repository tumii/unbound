/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// The baked carve_slope map: the house's carve leaves a flat floor in its uphill half and the
// slope in its downhill half, and a body of each suit walks in through the west door, onto the
// floor, to the east inner wall, end to end through GameServer::tick(). The ramp (the map's one
// wedge) is a kicker: its bottom lies nowhere above the terrain, its top rises out of the slope
// once and its high end is a launch lip at least 2 m clear of the terrain, and its carve lies
// inside its footprint. Every position is read from the baked map (the carve regions and
// structures), never from the map's source.
namespace unbound::course_dims {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::int32_t k_ticks = 1000;
constexpr double k_height_eps = 0.5;  // mm; layer heights are float metres

GameMap const& carveSlope() {
    static GameMap const k_map = loadMap("maps/ubdev_carve_slope.map.ubd");
    return k_map;
}

// The house's carve: carve_slope authors no region, so map.regions holds only carves, in
// authored structure order, and the house is the first carving structure.
Region const& houseCarve() { return carveSlope().regions.at(0); }

RegionPoint houseCentre() {
    return planShapeAnchorMm(planShapeOf(houseCarve()), carveSlope().region_points);
}

RegionAabbMm houseBox() { return regionAabbMm(houseCarve(), carveSlope().region_points); }

// The upper bound of the highest bounded solid interval at (x, y): the top of the ground.
double groundTopMm(double x_mm, double y_mm) {
    std::vector<SolidInterval> const iv = solidIntervals(carveSlope(), x_mm * mm, y_mm * mm);
    double top = -1e300;
    for (SolidInterval const& s : iv) {
        if (s.upper) top = std::max(top, s.upper->height_mm.numerical_value_in(mm));
    }
    return top;
}

bool insideAnyStructure(double x, double y, double z) {
    for (StructurePrimitive const& s : carveSlope().structures) {
        if (structureContainsPoint(s, Vec3<double>{x, y, z})) return true;
    }
    return false;
}

// The east inner wall's face at the house's centre line, 0.5 m above the floor.
double eastInnerWallX() {
    double const y = houseCentre().y_mm;
    double const z = houseCarve().z_min_mm + 500.0;
    for (double x = houseCentre().x_mm; x < houseBox().max_x_mm + 1000.0; x += 1.0) {
        if (insideAnyStructure(x, y, z)) return x;
    }
    return std::nan("");
}

Maneuver walkEast(suit::SuitType suit, std::int64_t x_mm, std::int64_t y_mm) {
    Maneuver m;
    m.suit = suit;
    m.feet_x_mm = x_mm;
    m.feet_y_mm = y_mm;
    m.max_ticks = k_ticks;
    m.plan.forward = true;
    m.plan.jump_tick = k_ticks;
    m.plan.jet_ticks = 0;
    return m;
}

// The ramp: the map's one wedge (its top rising along local +x).
StructurePrimitive const& ramp() {
    for (StructurePrimitive const& s : carveSlope().structures) {
        if (s.kind == StructureKind::k_wedge) return s;
    }
    ADD_FAILURE() << "carve_slope has no wedge";
    return carveSlope().structures.at(0);
}

// The world point at local (lx, ly) of the ramp's yaw frame, and back.
std::array<double, 2> rampWorld(double lx, double ly) {
    StructurePrimitive const& s = ramp();
    double const c = std::cos(s.yaw_rad);
    double const n = std::sin(s.yaw_rad);
    return {s.center_x_mm + lx * c - ly * n, s.center_y_mm + lx * n + ly * c};
}

std::array<double, 2> rampLocal(double x_mm, double y_mm) {
    StructurePrimitive const& s = ramp();
    double const c = std::cos(s.yaw_rad);
    double const n = std::sin(s.yaw_rad);
    double const dx = x_mm - s.center_x_mm;
    double const dy = y_mm - s.center_y_mm;
    return {dx * c + dy * n, -dx * n + dy * c};
}

// The ramp's carve: the one region whose every corner lies inside the ramp's footprint.
Region const& rampCarve() {
    StructurePrimitive const& s = ramp();
    GameMap const& map = carveSlope();
    for (Region const& r : map.regions) {
        bool inside = r.point_count > 0;
        for (std::uint32_t k = 0; inside && k < r.point_count; ++k) {
            RegionPoint const& q = map.region_points.at(r.first_point + k);
            std::array<double, 2> const l = rampLocal(q.x_mm, q.y_mm);
            inside = std::abs(l[0]) <= s.half_x_mm + 1.0 && std::abs(l[1]) <= s.half_y_mm + 1.0;
        }
        if (inside) return r;
    }
    ADD_FAILURE() << "no region lies inside the ramp's footprint";
    return map.regions.at(0);
}

double rampTopMm(double lx) {
    StructurePrimitive const& s = ramp();
    return s.center_z_mm + lx * s.half_z_mm / s.half_x_mm;
}

double terrainMm(double x_mm, double y_mm) {
    return sampleGround(carveSlope(), x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
}

constexpr int k_ramp_steps = 40;

double horizontalStep(Sample const& a, Sample const& b) {
    return std::hypot(static_cast<double>(b.x_mm - a.x_mm), static_cast<double>(b.y_mm - a.y_mm));
}

double maxStep(std::vector<Sample> const& s) {
    double out = 0.0;
    for (std::size_t i = 1; i < s.size(); ++i) out = std::max(out, horizontalStep(s[i - 1], s[i]));
    return out;
}

TEST(CarveSlopeSmoke, HouseHasACarveFloorBelowTheSkyAndAboveItsDownhillTerrain) {
    Region const& r = houseCarve();
    EXPECT_EQ(r.sign, RegionSign::k_void);
    EXPECT_EQ(r.extent, RegionExtent::k_z_span);
    EXPECT_LT(r.z_min_mm, r.z_max_mm);
}

// At the house's centre the ground is the carve's floor: the house's lowest z + carve_bottom_mm.
TEST(CarveSlopeSmoke, GroundAtTheHouseCentreIsTheCarveFloor) {
    RegionPoint const c = houseCentre();
    EXPECT_NEAR(groundTopMm(c.x_mm, c.y_mm), houseCarve().z_min_mm, k_height_eps);
}

// On the downhill (west) side inside the house the terrain lies below the floor and stays.
TEST(CarveSlopeSmoke, GroundInsideTheHouseDownhillIsTheTerrainBelowTheFloor) {
    RegionPoint const c = houseCentre();
    double const x = c.x_mm + 0.75 * (houseBox().min_x_mm - c.x_mm);
    double const terrain =
        sampleGround(carveSlope(), x * mm, c.y_mm * mm).height_mm.numerical_value_in(mm);
    EXPECT_LT(terrain, houseCarve().z_min_mm);
    EXPECT_NEAR(groundTopMm(x, c.y_mm), terrain, k_height_eps);
}

// From outside the west wall, walking east through the door reaches the flat floor and stops at
// the east inner wall; no tick moves the body farther than the same suit walks per tick on a
// flat floor.
TEST(CarveSlopeSmoke, EverySuitWalksInThroughTheDoorToTheEastInnerWall) {
    RegionPoint const c = houseCentre();
    double const floor_z = houseCarve().z_min_mm;
    double const wall_x = eastInnerWallX();
    ASSERT_TRUE(std::isfinite(wall_x));
    ASSERT_GT(wall_x, c.x_mm);
    auto const start_x = static_cast<std::int64_t>(houseBox().min_x_mm - 6000.0);
    auto const y = static_cast<std::int64_t>(c.y_mm);
    for (suit::SuitType const suit : k_suits) {
        std::vector<Sample> const run = runManeuver(carveSlope(), walkEast(suit, start_x, y));
        ASSERT_EQ(run.size(), static_cast<std::size_t>(k_ticks + 1)) << static_cast<int>(suit);
        std::vector<Sample> const flat = runManeuver(wideFlatFloor(), walkEast(suit, 0, 0));
        double const walk_step = maxStep(flat);
        ASSERT_GT(walk_step, 0.0);
        for (std::size_t i = 1; i < run.size(); ++i) {
            EXPECT_LE(horizontalStep(run[i - 1], run[i]), walk_step + 1.0)
                << "suit " << static_cast<int>(suit) << " tick " << i;
            EXPECT_LE(std::abs(run[i].z_mm - run[i - 1].z_mm), walk_step + 1.0)
                << "suit " << static_cast<int>(suit) << " tick " << i;
        }
        Sample const& end = run.back();
        double const radius_mm = static_cast<double>(
            suit::k_suits[static_cast<std::size_t>(suit)].radius.numerical_value_in(mm));
        EXPECT_TRUE(end.grounded) << static_cast<int>(suit);
        EXPECT_GT(static_cast<double>(end.x_mm), c.x_mm) << static_cast<int>(suit);
        EXPECT_NEAR(static_cast<double>(end.z_mm), floor_z, 2.0) << static_cast<int>(suit);
        EXPECT_NEAR(static_cast<double>(end.x_mm), wall_x - radius_mm, 20.0)
            << static_cast<int>(suit);
        EXPECT_NEAR(static_cast<double>(end.y_mm), c.y_mm, 20.0) << static_cast<int>(suit);
    }
}

// The ramp's flat bottom lies at or below the terrain everywhere under its footprint: no gap
// and no overhang under it.
TEST(CarveSlopeSmoke, RampBottomIsNowhereAboveTheTerrainUnderIt) {
    StructurePrimitive const& s = ramp();
    double const bottom = s.center_z_mm - s.half_z_mm;
    for (int i = 0; i <= k_ramp_steps; ++i) {
        for (int j = 0; j <= k_ramp_steps; ++j) {
            double const lx = s.half_x_mm * (2.0 * i / k_ramp_steps - 1.0);
            double const ly = s.half_y_mm * (2.0 * j / k_ramp_steps - 1.0);
            std::array<double, 2> const p = rampWorld(lx, ly);
            EXPECT_LE(bottom, terrainMm(p[0], p[1]) + k_height_eps) << lx << "," << ly;
        }
    }
}

// A kicker, not a bump: the least height of the ramp's high end above the terrain below it.
constexpr double k_min_lip_mm = 2000.0;

// Along every line up the ramp the terrain minus the top only falls: the top rises out of the
// slope once, with no step, is buried at its low end and its high end stands at least
// k_min_lip_mm clear of the terrain.
TEST(CarveSlopeSmoke, RampTopRisesOutOfTheSlopeOnceAndClearsItAtItsHighEnd) {
    StructurePrimitive const& s = ramp();
    for (int j = 0; j <= k_ramp_steps; ++j) {
        double const ly = s.half_y_mm * (2.0 * j / k_ramp_steps - 1.0);
        double previous = 1e300;
        for (int i = 0; i <= k_ramp_steps; ++i) {
            double const lx = s.half_x_mm * (2.0 * i / k_ramp_steps - 1.0);
            std::array<double, 2> const p = rampWorld(lx, ly);
            double const above_top = terrainMm(p[0], p[1]) - rampTopMm(lx);
            EXPECT_LT(above_top, previous) << lx << "," << ly;
            previous = above_top;
            if (i == 0) EXPECT_GT(above_top, 0.0) << "low end not buried at " << ly;
            if (i == k_ramp_steps) {
                EXPECT_LE(above_top, -k_min_lip_mm) << "no launch lip at " << ly;
            }
        }
    }
}

// The ramp carves: its carve is a void z-span from its bottom whose footprint lies inside the
// ramp's footprint (no moat beside it), reaches its high end and leaves its buried low end out;
// no terrain under the carve stands above the ramp's top.
TEST(CarveSlopeSmoke, RampCarveLiesInsideItsFootprintBelowItsTop) {
    StructurePrimitive const& s = ramp();
    Region const& r = rampCarve();
    ASSERT_EQ(r.sign, RegionSign::k_void);
    ASSERT_EQ(r.extent, RegionExtent::k_z_span);
    ASSERT_EQ(r.shape, RegionShape::k_polygon);
    ASSERT_EQ(r.point_count, 4u);
    EXPECT_NEAR(r.z_min_mm, s.center_z_mm - s.half_z_mm, 1.0);
    double lo_x = 1e300;
    double hi_x = -1e300;
    for (std::uint32_t k = 0; k < r.point_count; ++k) {
        RegionPoint const& q = carveSlope().region_points.at(r.first_point + k);
        std::array<double, 2> const l = rampLocal(q.x_mm, q.y_mm);
        EXPECT_LE(std::abs(l[0]), s.half_x_mm + 1.0);
        EXPECT_LE(std::abs(l[1]), s.half_y_mm + 1.0);
        lo_x = std::min(lo_x, l[0]);
        hi_x = std::max(hi_x, l[0]);
    }
    EXPECT_NEAR(hi_x, s.half_x_mm, 1.0);
    EXPECT_GT(lo_x, -s.half_x_mm);
    ASSERT_LT(lo_x, hi_x);
    for (int i = 0; i <= k_ramp_steps; ++i) {
        for (int j = 0; j <= k_ramp_steps; ++j) {
            double const lx = lo_x + (hi_x - lo_x) * i / k_ramp_steps;
            double const ly = s.half_y_mm * (2.0 * j / k_ramp_steps - 1.0);
            std::array<double, 2> const p = rampWorld(lx, ly);
            EXPECT_LE(terrainMm(p[0], p[1]), rampTopMm(lx) + k_height_eps) << lx << "," << ly;
        }
    }
}

}  // namespace
}  // namespace unbound::course_dims
