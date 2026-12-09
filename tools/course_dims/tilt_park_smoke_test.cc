/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/structure_section.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The baked tilt_park map: every exhibit is tilted, the ramp's top is walkable and the slab's is
// not, the tumbler's mirror copy is its reflection, team 1 spawns on the ramp's top, and a body of
// each suit stands on the ramp, slides off the slab and walks under the overhang, end to end
// through GameServer::tick(). Every position is read from the baked map, never from its source.
namespace unbound::course_dims {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

GameMap const& tiltPark() {
    static GameMap const k_map = loadMap("maps/ubdev_tilt_park.map.ubd");
    return k_map;
}

// The generator's documented structure order.
StructurePrimitive const& ramp() { return tiltPark().structures.at(0); }
StructurePrimitive const& slab() { return tiltPark().structures.at(1); }
StructurePrimitive const& overhang() { return tiltPark().structures.at(2); }
StructurePrimitive const& tumbler() { return tiltPark().structures.at(4); }
StructurePrimitive const& tumblerCopy() { return tiltPark().structures.at(5); }

PlanShape const& teamOneZone() { return tiltPark().spawn_zones.at(0).footprint; }

double radiusMm(suit::SuitType suit) {
    return suit::k_suits[static_cast<std::size_t>(suit)].radius.numerical_value_in(mm);
}

double heightMm(suit::SuitType suit) {
    return suit::k_suits[static_cast<std::size_t>(suit)].height.numerical_value_in(mm);
}

double rampTopMm(double x, double y) {
    std::optional<ColumnSpan> const span = structureColumnSpan(ramp(), x, y);
    EXPECT_TRUE(span.has_value()) << x << ", " << y;
    return span ? span->top_mm : std::nan("");
}

double lowestCornerZ(StructurePrimitive const& s) {
    StructureCorners const c = structureCorners(s);
    double low = 1e300;
    for (std::size_t i = 0; i < c.count; ++i)
        low = std::min(low, structureWorldPoint(s, c.points[i]).z);
    return low;
}

Maneuver idle(suit::SuitType suit, std::int32_t ticks) {
    Maneuver m;
    m.suit = suit;
    m.max_ticks = ticks;
    m.plan.forward = false;
    m.plan.jump_tick = ticks;
    m.plan.jet_ticks = 0;
    return m;
}

TEST(TiltParkSmoke, HasSixStructuresAndTeamOneSpawnsFirst) {
    ASSERT_EQ(tiltPark().structures.size(), 6u);
    ASSERT_GE(tiltPark().spawn_zones.size(), 1u);
    EXPECT_EQ(tiltPark().spawn_zones[0].team_id, 1);
    EXPECT_EQ(teamOneZone().shape, RegionShape::k_circle);
}

TEST(TiltParkSmoke, EveryStructureIsTilted) {
    for (StructurePrimitive const& s : tiltPark().structures) EXPECT_TRUE(structureTilted(s));
}

TEST(TiltParkSmoke, RampTopIsWalkableAndSlabTopIsNot) {
    EXPECT_GE(structureAxes(ramp()).z.z, k_walk_support_cos);
    EXPECT_LT(structureAxes(slab()).z.z, k_walk_support_cos);
}

TEST(TiltParkSmoke, TumblerCopyIsItsReflection) {
    StructurePrimitive const& a = tumbler();
    StructurePrimitive const& b = tumblerCopy();
    EXPECT_DOUBLE_EQ(b.pitch_rad, a.pitch_rad);
    EXPECT_NEAR(b.roll_rad, -a.roll_rad, 1e-12);
    double const seam_x = 0.5 * (a.center_x_mm + b.center_x_mm);
    double const reach = std::max({a.half_x_mm, a.half_y_mm, a.half_z_mm}) * 2.0;
    int mismatches = 0;
    int inside = 0;
    for (double x = a.center_x_mm - reach; x <= a.center_x_mm + reach; x += 73.0) {
        for (double y = a.center_y_mm - reach; y <= a.center_y_mm + reach; y += 89.0) {
            for (double z = a.center_z_mm - reach; z <= a.center_z_mm + reach; z += 211.0) {
                bool const in_a = structureContainsPoint(a, Vec3<double>{x, y, z});
                bool const in_b = structureContainsPoint(b, Vec3<double>{2.0 * seam_x - x, y, z});
                inside += in_a ? 1 : 0;
                mismatches += (in_a != in_b) ? 1 : 0;
            }
        }
    }
    EXPECT_GT(inside, 0);
    EXPECT_EQ(mismatches, 0);
}

TEST(TiltParkSmoke, TeamOneSpawnSurfaceIsTheRampTop) {
    PlanShape const& z = teamOneZone();
    std::vector<std::array<double, 2>> points = {{z.center_x_mm, z.center_y_mm}};
    for (int i = 0; i < 8; ++i) {
        double const a = i * std::numbers::pi / 4.0;
        points.push_back({z.center_x_mm + 0.95 * z.radius_mm * std::cos(a),
                          z.center_y_mm + 0.95 * z.radius_mm * std::sin(a)});
    }
    for (auto const& [x, y] : points) {
        double const surface =
            spawnSurfaceHeight(tiltPark(), x * mm, y * mm).numerical_value_in(mm);
        EXPECT_NEAR(surface, rampTopMm(x, y), 1e-6) << x << ", " << y;
    }
}

// A sphere of radius r resting on a plane tilted by p sits r(1/cos p - 1) above the column top
// through its centre; 2 mm covers the position grid.
TEST(TiltParkSmoke, EverySuitStandsStillOnTheRamp) {
    PlanShape const& z = teamOneZone();
    double const top = rampTopMm(z.center_x_mm, z.center_y_mm);
    double const tilt = std::acos(structureAxes(ramp()).z.z);
    for (suit::SuitType const suit : k_suits) {
        Maneuver m = idle(suit, 300);
        m.feet_x_mm = static_cast<std::int64_t>(z.center_x_mm);
        m.feet_y_mm = static_cast<std::int64_t>(z.center_y_mm);
        m.feet_z_mm = static_cast<std::int64_t>(top + 50.0);
        std::vector<Sample> const run = runManeuver(tiltPark(), m);
        ASSERT_EQ(run.size(), 301u) << static_cast<int>(suit);
        Sample const& first = run.front();
        Sample const& last = run.back();
        EXPECT_TRUE(last.grounded) << static_cast<int>(suit);
        EXPECT_LE(std::hypot(static_cast<double>(last.x_mm - first.x_mm),
                             static_cast<double>(last.y_mm - first.y_mm)),
                  50.0)
            << static_cast<int>(suit);
        double const end_top =
            rampTopMm(static_cast<double>(last.x_mm), static_cast<double>(last.y_mm));
        double const gap = static_cast<double>(last.z_mm) - end_top;
        EXPECT_GE(gap, 0.0) << static_cast<int>(suit);
        EXPECT_LE(gap, radiusMm(suit) * (1.0 / std::cos(tilt) - 1.0) + 2.0)
            << static_cast<int>(suit);
    }
}

TEST(TiltParkSmoke, EverySuitSlidesOffTheSlabFace) {
    StructurePrimitive const& s = slab();
    Vec3<double> const face = structureWorldPoint(s, Vec3<double>{0.0, 0.0, s.half_z_mm});
    Vec3<double> const n = structureAxes(s).z;
    for (suit::SuitType const suit : k_suits) {
        double const r = radiusMm(suit);
        double const off = r + 30.0;  // the lower sphere's surface 30 mm off the face
        Maneuver m = idle(suit, 400);
        m.airborne = true;
        m.feet_x_mm = std::llround(face.x + n.x * off);
        m.feet_y_mm = std::llround(face.y + n.y * off);
        m.feet_z_mm = std::llround(face.z + n.z * off - r);
        std::vector<Sample> const run = runManeuver(tiltPark(), m);
        ASSERT_FALSE(run.empty());
        EXPECT_LE(run.back().z_mm, 100) << static_cast<int>(suit);
        for (std::size_t i = 0; i < run.size(); ++i) {
            EXPECT_FALSE(run[i].grounded && run[i].z_mm > 300)
                << "suit " << static_cast<int>(suit) << " tick " << i << " z " << run[i].z_mm;
        }
    }
}

TEST(TiltParkSmoke, OverhangClearsTheHeavySuit) {
    EXPECT_GT(lowestCornerZ(overhang()), heightMm(suit::SuitType::k_heavy));
}

TEST(TiltParkSmoke, EverySuitWalksUnderTheOverhang) {
    StructurePrimitive const& o = overhang();
    double const goal_x = o.center_x_mm + o.half_x_mm + 2000.0;
    for (suit::SuitType const suit : k_suits) {
        Maneuver m;
        m.suit = suit;
        m.feet_x_mm = static_cast<std::int64_t>(o.center_x_mm - 14000.0);
        m.feet_y_mm = static_cast<std::int64_t>(o.center_y_mm);
        m.max_ticks = 2500;
        m.plan.forward = true;
        m.plan.jump_tick = 2500;
        m.plan.jet_ticks = 0;
        std::vector<Sample> const run = runManeuver(tiltPark(), m);
        ASSERT_FALSE(run.empty());
        bool passed = false;
        for (Sample const& p : run) {
            EXPECT_LE(p.z_mm, 50) << static_cast<int>(suit) << " at x " << p.x_mm;
            passed = passed || static_cast<double>(p.x_mm) >= goal_x;
        }
        EXPECT_TRUE(passed) << static_cast<int>(suit);
    }
}

}  // namespace
}  // namespace unbound::course_dims
