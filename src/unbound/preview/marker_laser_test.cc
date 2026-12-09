/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/preview/marker_laser.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <vector>

#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

constexpr double k_range_mm = 50'000.0;
Vec3<double> const k_plus_x{1.0, 0.0, 0.0};
// Inside flatFloor's 16 m square, on the cylinder part of a light suit standing on the floor.
Vec3<Length> const k_eye{0.0 * mm, 0.0 * mm, 1000.0 * mm};

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm, std::int64_t y_mm = 0) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, 0 * mm};
    return agent;
}

WorldState worldWith(std::initializer_list<PlayerState> agents) {
    WorldState world;
    world.agents = agents;
    return world;
}

void expectPointNear(Vec3<Length> const& expected, Vec3<Length> const& actual,
                     MilliMeterF64 tol = 1e-6 * mm) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tol);
}

TEST(CastMarkerLaserTest, EmptyWorldAimedDownEndsOnTheGroundWithinOneSolidStep) {
    GameMap const map = flatFloor();
    MarkerLaserHit const hit =
        castMarkerLaser(WorldState{}, map, 0, k_eye, Vec3<double>{0.0, 0.0, -1.0}, k_range_mm);
    EXPECT_FALSE(hit.agent_id.has_value());
    EXPECT_QUANTITY_NEAR(0.0 * mm, hit.end.z, k_marker_laser_solid_step_mm * mm);
    EXPECT_QUANTITY_NEAR(0.0 * mm, hit.end.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(0.0 * mm, hit.end.y, 1e-6 * mm);
}

TEST(CastMarkerLaserTest, AimedAtTheSkyEndsAtFullRangeWithNoAgent) {
    GameMap const map = flatFloor();
    Vec3<double> const up{0.0, 0.0, 1.0};
    MarkerLaserHit const hit = castMarkerLaser(WorldState{}, map, 0, k_eye, up, k_range_mm);
    EXPECT_FALSE(hit.agent_id.has_value());
    expectPointNear(k_eye + up * (k_range_mm * mm), hit.end);
}

TEST(CastMarkerLaserTest, OneAgentAheadIsHitOnItsCapsuleSurface) {
    GameMap const map = flatFloor();
    WorldState const world = worldWith({agentAt(0, 0), agentAt(4, 5000)});
    MarkerLaserHit const hit = castMarkerLaser(world, map, 0, k_eye, k_plus_x, k_range_mm);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_EQ(*hit.agent_id, 4u);
    Length const to_axis = magnitude(Vec3<Length>{hit.end.x - 5000.0 * mm, hit.end.y, 0.0 * mm});
    EXPECT_QUANTITY_NEAR(suitCapsule(suit::SuitType::k_light).radius_mm, to_axis, 1.0 * mm);
    EXPECT_LT(hit.end.x, 5000.0 * mm);
}

TEST(CastMarkerLaserTest, TwoAgentsInLineGiveTheNearer) {
    GameMap const map = flatFloor();
    WorldState const world = worldWith({agentAt(0, 0), agentAt(9, 6000), agentAt(5, 3000)});
    MarkerLaserHit const hit = castMarkerLaser(world, map, 0, k_eye, k_plus_x, k_range_mm);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_EQ(*hit.agent_id, 5u);
}

TEST(CastMarkerLaserTest, AnAgentBehindAStructureGivesTheStructure) {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 2500.0;
    wall.center_z_mm = 1500.0;
    wall.half_x_mm = 250.0;
    wall.half_y_mm = 2000.0;
    wall.half_z_mm = 1500.0;
    map.structures.push_back(wall);
    WorldState const world = worldWith({agentAt(0, 0), agentAt(4, 5000)});
    MarkerLaserHit const hit = castMarkerLaser(world, map, 0, k_eye, k_plus_x, k_range_mm);
    EXPECT_FALSE(hit.agent_id.has_value());
    // The wall's near face is at x = 2250: the end is a solid sample within a step of it.
    EXPECT_LE(hit.end.x, (2250.0 + k_marker_laser_solid_step_mm) * mm);
    EXPECT_GE(hit.end.x, (2250.0 - k_marker_laser_solid_step_mm) * mm);
}

TEST(CastMarkerLaserTest, AnAgentBeyondRangeIsNotHit) {
    GameMap const map = flatFloor();
    WorldState const world = worldWith({agentAt(4, 5000)});
    double const short_range_mm = 3000.0;
    MarkerLaserHit const hit = castMarkerLaser(world, map, 0, k_eye, k_plus_x, short_range_mm);
    EXPECT_FALSE(hit.agent_id.has_value());
    expectPointNear(k_eye + k_plus_x * (short_range_mm * mm), hit.end);
}

TEST(CastMarkerLaserTest, TheShootersOwnCapsuleAroundTheEyeIsIgnored) {
    GameMap const map = flatFloor();
    WorldState const world = worldWith({agentAt(2, 0), agentAt(4, 5000)});
    MarkerLaserHit const hit = castMarkerLaser(world, map, 2, k_eye, k_plus_x, k_range_mm);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_EQ(*hit.agent_id, 4u);
}

TEST(CastMarkerLaserTest, ARayStartingInsideAnotherAgentsCapsuleDoesNotHitIt) {
    GameMap const map = flatFloor();
    // Agent 7 stands where the eye is; the shooter (id 1) is not in the world at all.
    WorldState const world = worldWith({agentAt(7, 0), agentAt(4, 5000)});
    MarkerLaserHit const hit = castMarkerLaser(world, map, 1, k_eye, k_plus_x, k_range_mm);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_EQ(*hit.agent_id, 4u);
}

TEST(CastMarkerLaserTest, TwoCallsWithEqualInputsAreEqual) {
    GameMap const map = flatFloor();
    WorldState const world = worldWith({agentAt(0, 0), agentAt(4, 5000, 150)});
    Vec3<double> const aim = normalized(Vec3<double>{1.0, 0.02, -0.05});
    MarkerLaserHit const a = castMarkerLaser(world, map, 0, k_eye, aim, k_range_mm);
    MarkerLaserHit const b = castMarkerLaser(world, map, 0, k_eye, aim, k_range_mm);
    EXPECT_EQ(a.agent_id, b.agent_id);
    expectPointNear(a.end, b.end, 0.0 * mm);
}

// CastMarkerLaser is castLaserRay with the shooter excluded and the marker
// laser's own solid step, on this file's own inputs.
TEST(CastMarkerLaserTest, MatchesCastLaserRayExcludingTheShooterWithTheMarkerStep) {
    GameMap walled = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 2500.0;
    wall.center_z_mm = 1500.0;
    wall.half_x_mm = 250.0;
    wall.half_y_mm = 2000.0;
    wall.half_z_mm = 1500.0;
    walled.structures.push_back(wall);
    GameMap const open = flatFloor();
    struct Case {
        GameMap const* map;
        WorldState world;
        std::uint64_t shooter;
        Vec3<double> aim;
        double range_mm;
    };
    std::vector<Case> const cases{
        {&open, WorldState{}, 0, Vec3<double>{0.0, 0.0, -1.0}, k_range_mm},
        {&open, WorldState{}, 0, Vec3<double>{0.0, 0.0, 1.0}, k_range_mm},
        {&open, worldWith({agentAt(0, 0), agentAt(4, 5000)}), 0, k_plus_x, k_range_mm},
        {&open, worldWith({agentAt(0, 0), agentAt(9, 6000), agentAt(5, 3000)}), 0, k_plus_x,
         k_range_mm},
        {&walled, worldWith({agentAt(0, 0), agentAt(4, 5000)}), 0, k_plus_x, k_range_mm},
        {&open, worldWith({agentAt(4, 5000)}), 0, k_plus_x, 3000.0},
        {&open, worldWith({agentAt(2, 0), agentAt(4, 5000)}), 2, k_plus_x, k_range_mm},
        {&open, worldWith({agentAt(7, 0), agentAt(4, 5000)}), 1, k_plus_x, k_range_mm},
        {&open, worldWith({agentAt(0, 0), agentAt(4, 5000, 150)}), 0,
         normalized(Vec3<double>{1.0, 0.02, -0.05}), k_range_mm},
    };
    for (std::size_t i = 0; i < cases.size(); ++i) {
        Case const& c = cases[i];
        MarkerLaserHit const laser =
            castMarkerLaser(c.world, *c.map, c.shooter, k_eye, c.aim, c.range_mm);
        LaserRayHit const ray = castLaserRay(c.world.agents, *c.map, c.shooter, k_eye, c.aim,
                                             c.range_mm, k_marker_laser_solid_step_mm);
        EXPECT_EQ(laser.agent_id, ray.agent_id) << "case " << i;
        expectPointNear(ray.end, laser.end, (ray.solid ? k_marker_laser_solid_step_mm : 0.0) * mm);
    }
}

TEST(CastMarkerLaserHitFlagTest, AnAgentHitSetsHitWithTheAgent) {
    GameMap const map = flatFloor();
    MarkerLaserHit const hit =
        castMarkerLaser(worldWith({agentAt(4, 5000)}), map, 0, k_eye, k_plus_x, k_range_mm);
    EXPECT_TRUE(hit.hit);
    EXPECT_EQ(hit.agent_id, std::optional<std::uint64_t>{4u});
}

TEST(CastMarkerLaserHitFlagTest, ATerrainHitSetsHitWithoutAnAgent) {
    GameMap const map = flatFloor();
    MarkerLaserHit const hit =
        castMarkerLaser(WorldState{}, map, 0, k_eye, Vec3<double>{0.0, 0.0, -1.0}, k_range_mm);
    EXPECT_TRUE(hit.hit);
    EXPECT_FALSE(hit.agent_id.has_value());
}

TEST(CastMarkerLaserHitFlagTest, AStructureHitSetsHitWithoutAnAgent) {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 2500.0;
    wall.center_z_mm = 1500.0;
    wall.half_x_mm = 250.0;
    wall.half_y_mm = 2000.0;
    wall.half_z_mm = 1500.0;
    map.structures.push_back(wall);
    MarkerLaserHit const hit =
        castMarkerLaser(worldWith({agentAt(4, 5000)}), map, 0, k_eye, k_plus_x, k_range_mm);
    EXPECT_TRUE(hit.hit);
    EXPECT_FALSE(hit.agent_id.has_value());
}

TEST(CastMarkerLaserHitFlagTest, OpenSkyWithinRangeClearsHitAndEndsAtRange) {
    GameMap const map = flatFloor();
    Vec3<double> const up{0.0, 0.0, 1.0};
    MarkerLaserHit const hit = castMarkerLaser(WorldState{}, map, 0, k_eye, up, k_range_mm);
    EXPECT_FALSE(hit.hit);
    EXPECT_FALSE(hit.agent_id.has_value());
    expectPointNear(k_eye + up * (k_range_mm * mm), hit.end);
}

TEST(CastMarkerLaserHitFlagTest, AnAgentBeyondRangeClearsHit) {
    GameMap const map = flatFloor();
    MarkerLaserHit const hit =
        castMarkerLaser(worldWith({agentAt(4, 5000)}), map, 0, k_eye, k_plus_x, 2000.0);
    EXPECT_FALSE(hit.hit);
}

// A solid hit's end lies on the clear side of the surface, within the documented tolerance.
TEST(CastMarkerLaserSurfaceTest, AGroundHitEndsJustAboveTheFloor) {
    GameMap const map = flatFloor();
    MarkerLaserHit const hit =
        castMarkerLaser(WorldState{}, map, 0, k_eye, Vec3<double>{0.0, 0.0, -1.0}, k_range_mm);
    ASSERT_TRUE(hit.hit);
    EXPECT_GE(hit.end.z, 0.0 * mm);
    EXPECT_LE(hit.end.z, k_marker_laser_surface_tolerance_mm * mm);
}

TEST(CastMarkerLaserSurfaceTest, AWallHitEndsJustInFrontOfItsNearFace) {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 2500.0;
    wall.center_z_mm = 1500.0;
    wall.half_x_mm = 250.0;
    wall.half_y_mm = 2000.0;
    wall.half_z_mm = 1500.0;
    map.structures.push_back(wall);
    MarkerLaserHit const hit = castMarkerLaser(WorldState{}, map, 0, k_eye, k_plus_x, k_range_mm);
    ASSERT_TRUE(hit.hit);
    double const face_mm = wall.center_x_mm - wall.half_x_mm;
    EXPECT_LE(hit.end.x, face_mm * mm);
    EXPECT_GE(hit.end.x, (face_mm - k_marker_laser_surface_tolerance_mm) * mm);
}

}  // namespace
}  // namespace unbound
