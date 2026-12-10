/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/laser_ray.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <thread>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// laser_ray.hpp's own contract: the exclusion is optional (nullopt excludes nobody) and the solid
// sample spacing is a parameter. castMarkerLaser's equivalence with it lives in
// preview/marker_laser_test.cc.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

constexpr double k_range_mm = 50'000.0;
Vec3<double> const k_plus_x{1.0, 0.0, 0.0};
Vec3<double> const k_down{0.0, 0.0, -1.0};

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    return agent;
}

TEST(CastLaserRayTest, NoExclusionHitsAnAgentWhoseCapsuleTheOriginIsOutsideOf) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const agents{agentAt(0, 0), agentAt(4, 5000)};
    // The origin sits 1 m in front of agent 0, outside its capsule: with nobody excluded the ray
    // back toward agent 0 hits it.
    Vec3<Length> const origin{1000.0 * mm, 0.0 * mm, 1000.0 * mm};
    LaserRayHit const hit =
        castLaserRay(agents, map, std::nullopt, origin, Vec3<double>{-1.0, 0.0, 0.0}, k_range_mm,
                     k_marker_laser_solid_step_mm);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_EQ(*hit.agent_id, 0u);
}

TEST(CastLaserRayTest, ExcludingAnAgentLetsTheRayPassThroughIt) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const agents{agentAt(2, 2000), agentAt(4, 5000)};
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, 1000.0 * mm};
    LaserRayHit const none_excluded = castLaserRay(agents, map, std::nullopt, origin, k_plus_x,
                                                   k_range_mm, k_marker_laser_solid_step_mm);
    ASSERT_TRUE(none_excluded.agent_id.has_value());
    EXPECT_EQ(*none_excluded.agent_id, 2u);
    LaserRayHit const excluded = castLaserRay(agents, map, std::uint64_t{2}, origin, k_plus_x,
                                              k_range_mm, k_marker_laser_solid_step_mm);
    ASSERT_TRUE(excluded.agent_id.has_value());
    EXPECT_EQ(*excluded.agent_id, 4u);
}

// A ray straight down onto the floor ends on the first solid sample: within one step of the
// ground for each step size, so a coarser step lands its end deeper.
TEST(CastLaserRayTest, TheSolidEndLiesWithinOneStepOfTheSurfaceForEachStep) {
    GameMap const map = flatFloor();
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, 1030.0 * mm};
    LaserRayHit const fine = castLaserRay({}, map, std::nullopt, origin, k_down, k_range_mm, 100.0);
    LaserRayHit const coarse =
        castLaserRay({}, map, std::nullopt, origin, k_down, k_range_mm, 700.0);
    EXPECT_FALSE(fine.agent_id.has_value());
    EXPECT_FALSE(coarse.agent_id.has_value());
    EXPECT_QUANTITY_NEAR(0.0 * mm, fine.end.z, 100.0 * mm);
    EXPECT_QUANTITY_NEAR(0.0 * mm, coarse.end.z, 700.0 * mm);
    EXPECT_LT(coarse.end.z, fine.end.z);
}

TEST(CastLaserRayTest, NothingInRangeEndsAtFullRange) {
    GameMap const map = flatFloor();
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, 1000.0 * mm};
    Vec3<double> const up{0.0, 0.0, 1.0};
    LaserRayHit const hit =
        castLaserRay({}, map, std::nullopt, origin, up, k_range_mm, k_marker_laser_solid_step_mm);
    EXPECT_FALSE(hit.agent_id.has_value());
    EXPECT_QUANTITY_NEAR((1000.0 + k_range_mm) * mm, hit.end.z, 1e-6 * mm);
    EXPECT_FALSE(hit.solid);
}

TEST(CastLaserRayTest, ATerrainEndIsSolid) {
    GameMap const map = flatFloor();
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, 1030.0 * mm};
    LaserRayHit const hit = castLaserRay({}, map, std::nullopt, origin, k_down, k_range_mm,
                                         k_marker_laser_solid_step_mm);
    EXPECT_TRUE(hit.solid);
    EXPECT_FALSE(hit.agent_id.has_value());
}

TEST(CastLaserRayTest, AnAgentEndIsNotSolid) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const agents{agentAt(2, 2000)};
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, 1000.0 * mm};
    LaserRayHit const hit = castLaserRay(agents, map, std::nullopt, origin, k_plus_x, k_range_mm,
                                         k_marker_laser_solid_step_mm);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_FALSE(hit.solid);
}

// --- Agent against solid: the nearer wins, ties go to the agent. ---

// A wall box across the +x ray at z around the capsule's middle, near face at `near_x_mm`.
GameMap floorWithWall(double near_x_mm, double thickness_mm) {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = near_x_mm + thickness_mm / 2.0;
    wall.center_z_mm = 1500.0;
    wall.half_x_mm = thickness_mm / 2.0;
    wall.half_y_mm = 3000.0;
    wall.half_z_mm = 1500.0;
    map.structures.push_back(wall);
    return map;
}

// The height of the light suit's capsule centre above its feet: a horizontal ray there meets the
// capsule's cylinder head on.
Length capsuleMiddle() { return suitCapsule(suit::SuitType::k_light).heightMm() / 2.0; }

Length capsuleRadius() { return suitCapsule(suit::SuitType::k_light).radius_mm; }

TEST(CastLaserRayTest, AnAgentInFrontOfAWallWins) {
    GameMap const map = floorWithWall(5000.0, 400.0);
    std::vector<PlayerState> const agents{agentAt(2, 2000)};
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, capsuleMiddle()};
    LaserRayHit const hit = castLaserRay(agents, map, std::nullopt, origin, k_plus_x, k_range_mm,
                                         k_marker_laser_solid_step_mm);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_EQ(*hit.agent_id, 2u);
    EXPECT_FALSE(hit.solid);
    EXPECT_LT(hit.end.x, 5000.0 * mm);
}

TEST(CastLaserRayTest, AWallInFrontOfAnAgentWinsAtTheDocumentedSolidDistance) {
    GameMap const map = floorWithWall(1800.0, 600.0);
    std::vector<PlayerState> const agents{agentAt(2, 5000)};
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, capsuleMiddle()};
    LaserRayHit const hit = castLaserRay(agents, map, std::nullopt, origin, k_plus_x, k_range_mm,
                                         k_marker_laser_solid_step_mm);
    EXPECT_TRUE(hit.solid);
    EXPECT_FALSE(hit.agent_id.has_value());
    Vec3<double> const origin_mm{0.0, 0.0, capsuleMiddle().numerical_value_in(mm)};
    ClearanceHit const march =
        clearanceAlong(map, origin_mm, k_plus_x, k_range_mm, k_marker_laser_solid_step_mm,
                       k_marker_laser_solid_step_mm);
    ASSERT_TRUE(march.hit);
    double const distance = std::max(march.distance_mm, k_marker_laser_solid_step_mm);
    EXPECT_QUANTITY_NEAR(distance * mm, hit.end.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(origin.z, hit.end.z, 1e-6 * mm);
}

TEST(CastLaserRayTest, AnAgentNearerThanOneStepBeatsASolidAtTheProbe) {
    // The probe sample (one step out) is already inside the wall; the agent's entry lies nearer.
    constexpr double k_step = 2000.0;
    GameMap const map = floorWithWall(1700.0, 1500.0);
    std::vector<PlayerState> const agents{agentAt(2, 1000)};
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, capsuleMiddle()};
    ASSERT_LT(capsuleRadius(), 1000.0 * mm);  // the origin is outside the capsule
    Vec3<double> const origin_mm{0.0, 0.0, capsuleMiddle().numerical_value_in(mm)};
    ClearanceHit const march = clearanceAlong(map, origin_mm, k_plus_x, k_range_mm, k_step, k_step);
    ASSERT_TRUE(march.hit);
    ASSERT_EQ(march.distance_mm, 0.0);
    LaserRayHit const hit =
        castLaserRay(agents, map, std::nullopt, origin, k_plus_x, k_range_mm, k_step);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_EQ(*hit.agent_id, 2u);
    EXPECT_FALSE(hit.solid);
}

TEST(CastLaserRayTest, AnAgentAndASolidAtEqualDistanceGiveTheAgent) {
    // The third sample (3 steps out) is the first solid one, and the agent's entry lies exactly
    // there: the capsule's axis is one radius beyond it.
    constexpr double k_step = 1000.0;
    constexpr std::int64_t k_agent_x = 6000;
    double const radius = capsuleRadius().numerical_value_in(mm);
    double const origin_x = static_cast<double>(k_agent_x) - radius - 3.0 * k_step;
    GameMap const map = floorWithWall(origin_x + 2.5 * k_step, k_step);
    std::vector<PlayerState> const agents{agentAt(2, k_agent_x)};
    Vec3<Length> const origin{origin_x * mm, 0.0 * mm, capsuleMiddle()};
    Vec3<double> const origin_mm{origin_x, 0.0, capsuleMiddle().numerical_value_in(mm)};
    ClearanceHit const march = clearanceAlong(map, origin_mm, k_plus_x, k_range_mm, k_step, k_step);
    ASSERT_TRUE(march.hit);
    ASSERT_EQ(march.distance_mm, 3.0 * k_step);
    LaserRayHit const hit =
        castLaserRay(agents, map, std::nullopt, origin, k_plus_x, k_range_mm, k_step);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_EQ(*hit.agent_id, 2u);
    EXPECT_FALSE(hit.solid);
}

TEST(CastLaserRayTest, AFarAgentWinsOverTerrainRisingIntoTheRayBeyondIt) {
    // 80 m of flat ground, rising steeply past x = 30 m into the ray's height.
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [](double x_mm, double) { return std::max(0.0, x_mm - 30'000.0); }));
    buildRegionIndex(&map);
    std::vector<PlayerState> const agents{agentAt(2, 25'000)};
    Vec3<Length> const origin{-10'000.0 * mm, 0.0 * mm, capsuleMiddle()};
    // Without the agent the ray ends on the rising terrain.
    LaserRayHit const bare = castLaserRay({}, map, std::nullopt, origin, k_plus_x, k_range_mm,
                                          k_marker_laser_solid_step_mm);
    ASSERT_TRUE(bare.solid);
    LaserRayHit const hit = castLaserRay(agents, map, std::nullopt, origin, k_plus_x, k_range_mm,
                                         k_marker_laser_solid_step_mm);
    ASSERT_TRUE(hit.agent_id.has_value());
    EXPECT_EQ(*hit.agent_id, 2u);
    EXPECT_FALSE(hit.solid);
    EXPECT_LT(hit.end.x, bare.end.x);
}

TEST(CastLaserRayTest, ConcurrentCastsGiveTheSingleThreadResult) {
    GameMap const map = floorWithWall(5000.0, 400.0);
    std::vector<PlayerState> const agents{agentAt(2, 2000), agentAt(4, 3000)};
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, capsuleMiddle()};
    std::vector<Vec3<double>> dirs;
    for (double a = -0.6; a <= 0.6; a += 0.01) {
        dirs.push_back(Vec3<double>{std::cos(a), std::sin(a), 0.0});
    }
    auto cast_all = [&] {
        std::vector<LaserRayHit> out;
        for (Vec3<double> const& d : dirs) {
            out.push_back(castLaserRay(agents, map, std::nullopt, origin, d, k_range_mm,
                                       k_marker_laser_solid_step_mm));
        }
        return out;
    };
    std::vector<LaserRayHit> const expected = cast_all();
    std::vector<LaserRayHit> a;
    std::vector<LaserRayHit> b;
    std::thread ta([&] { a = cast_all(); });
    std::thread tb([&] { b = cast_all(); });
    ta.join();
    tb.join();
    for (std::size_t i = 0; i < dirs.size(); ++i) {
        for (std::vector<LaserRayHit> const* got : {&a, &b}) {
            EXPECT_EQ((*got)[i].agent_id, expected[i].agent_id);
            EXPECT_EQ((*got)[i].solid, expected[i].solid);
            EXPECT_QUANTITY_EQ((*got)[i].end.x, expected[i].end.x);
            EXPECT_QUANTITY_EQ((*got)[i].end.y, expected[i].end.y);
        }
    }
}

// --- laserRayAgent: always castLaserRay(...).agent_id on the same arguments. ---

// Returns laserRayAgent's answer after checking it equals castLaserRay's agent_id, and that
// laserRayReachesAgent agrees with it for every agent.
std::optional<std::uint64_t> agentOnRay(std::vector<PlayerState> const& agents, GameMap const& map,
                                        std::optional<std::uint64_t> excluded,
                                        Vec3<Length> const& origin, Vec3<double> const& dir,
                                        double range_mm = k_range_mm,
                                        double step_mm = k_marker_laser_solid_step_mm) {
    std::optional<std::uint64_t> const fast =
        laserRayAgent(agents, map, excluded, origin, dir, range_mm, step_mm);
    LaserRayHit const full = castLaserRay(agents, map, excluded, origin, dir, range_mm, step_mm);
    EXPECT_EQ(fast, full.agent_id);
    for (PlayerState const& agent : agents) {
        std::uint64_t const id = agent.spawn.agent_id;
        EXPECT_EQ(laserRayReachesAgent(agents, map, excluded, origin, dir, range_mm, step_mm, id),
                  fast == std::optional<std::uint64_t>{id})
            << "agent " << id;
    }
    return fast;
}

Vec3<Length> middleOrigin() { return Vec3<Length>{0.0 * mm, 0.0 * mm, capsuleMiddle()}; }

TEST(LaserRayAgentTest, AClearRayEndsOnTheAgent) {
    GameMap const map = flatFloor();
    EXPECT_EQ(agentOnRay({agentAt(2, 5000)}, map, std::nullopt, middleOrigin(), k_plus_x),
              std::optional<std::uint64_t>{2});
}

TEST(LaserRayAgentTest, ABoxNearerThanTheAgentGivesNothing) {
    GameMap const map = floorWithWall(1800.0, 600.0);
    EXPECT_EQ(agentOnRay({agentAt(2, 5000)}, map, std::nullopt, middleOrigin(), k_plus_x),
              std::nullopt);
}

TEST(LaserRayAgentTest, AnAgentInFrontOfABoxWins) {
    GameMap const map = floorWithWall(5000.0, 400.0);
    EXPECT_EQ(agentOnRay({agentAt(2, 2000)}, map, std::nullopt, middleOrigin(), k_plus_x),
              std::optional<std::uint64_t>{2});
}

TEST(LaserRayAgentTest, AnEntryWithinOneStepBeatsASolidAtTheProbe) {
    constexpr double k_step = 2000.0;
    GameMap const map = floorWithWall(1700.0, 1500.0);
    EXPECT_EQ(agentOnRay({agentAt(2, 1000)}, map, std::nullopt, middleOrigin(), k_plus_x,
                         k_range_mm, k_step),
              std::optional<std::uint64_t>{2});
}

TEST(LaserRayAgentTest, AnAgentAndASolidAtEqualDistanceGiveTheAgent) {
    constexpr double k_step = 1000.0;
    constexpr std::int64_t k_agent_x = 6000;
    double const radius = capsuleRadius().numerical_value_in(mm);
    double const origin_x = static_cast<double>(k_agent_x) - radius - 3.0 * k_step;
    GameMap const map = floorWithWall(origin_x + 2.5 * k_step, k_step);
    Vec3<Length> const origin{origin_x * mm, 0.0 * mm, capsuleMiddle()};
    EXPECT_EQ(agentOnRay({agentAt(2, k_agent_x)}, map, std::nullopt, origin, k_plus_x, k_range_mm,
                         k_step),
              std::optional<std::uint64_t>{2});
}

TEST(LaserRayAgentTest, OpenSkyAndGroundAheadGiveNothing) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const agents{agentAt(2, 5000)};
    EXPECT_EQ(agentOnRay(agents, map, std::nullopt, middleOrigin(), Vec3<double>{0.0, 0.0, 1.0}),
              std::nullopt);
    EXPECT_EQ(agentOnRay(agents, map, std::nullopt, middleOrigin(), k_down), std::nullopt);
    double const s = std::sqrt(0.5);
    EXPECT_EQ(agentOnRay(agents, map, std::nullopt, middleOrigin(), Vec3<double>{-s, 0.0, -s}),
              std::nullopt);
}

TEST(LaserRayAgentTest, TheExcludedAgentIsSkippedAndTheOneBehindCounts) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const agents{agentAt(2, 2000), agentAt(4, 5000)};
    EXPECT_EQ(agentOnRay(agents, map, std::uint64_t{2}, middleOrigin(), k_plus_x),
              std::optional<std::uint64_t>{4});
}

TEST(LaserRayAgentTest, AnOriginInsideACapsuleIsNoHitOnIt) {
    GameMap const map = flatFloor();
    // The origin is agent 0's capsule middle; nobody is excluded.
    std::vector<PlayerState> const agents{agentAt(0, 0), agentAt(4, 5000)};
    EXPECT_EQ(agentOnRay(agents, map, std::nullopt, middleOrigin(), k_plus_x),
              std::optional<std::uint64_t>{4});
    EXPECT_EQ(agentOnRay({agentAt(0, 0)}, map, std::nullopt, middleOrigin(), k_plus_x),
              std::nullopt);
}

TEST(LaserRayAgentTest, OfTwoAgentsOnTheRayTheNearerWins) {
    GameMap const map = flatFloor();
    EXPECT_EQ(agentOnRay({agentAt(4, 6000), agentAt(2, 3000)}, map, std::nullopt, middleOrigin(),
                         k_plus_x),
              std::optional<std::uint64_t>{2});
}

TEST(LaserRayAgentTest, AnAgentBeyondTheRangeIsNotHit) {
    GameMap const map = flatFloor();
    EXPECT_EQ(agentOnRay({agentAt(2, 5000)}, map, std::nullopt, middleOrigin(), k_plus_x, 3000.0),
              std::nullopt);
}

TEST(LaserRayAgentTest, AFanAroundTheSilhouetteAgreesWithTheFullCast) {
    GameMap const map = floorWithWall(5600.0, 400.0);
    std::vector<PlayerState> const agents{agentAt(2, 5000)};
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, capsuleMiddle()};
    bool saw_hit = false;
    bool saw_miss = false;
    for (double yaw = -0.08; yaw <= 0.08; yaw += 0.002) {
        for (double pitch = -0.3; pitch <= 0.3; pitch += 0.02) {
            Vec3<double> const d{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw),
                                 std::sin(pitch)};
            std::optional<std::uint64_t> const got =
                agentOnRay(agents, map, std::nullopt, origin, d);
            (got ? saw_hit : saw_miss) = true;
        }
    }
    EXPECT_TRUE(saw_hit);
    EXPECT_TRUE(saw_miss);
}

TEST(LaserRayAgentTest, AFanOverAgentsBehindOneAnotherAndAWallAgreesForEveryAgent) {
    GameMap const map = floorWithWall(7600.0, 400.0);
    std::vector<PlayerState> agents{agentAt(5, 3000), agentAt(2, 5000), agentAt(9, 9000)};
    agents[1].live.body.position.y = 800 * mm;
    Vec3<Length> const origin{0.0 * mm, 0.0 * mm, capsuleMiddle()};
    std::vector<bool> seen(3, false);
    for (double yaw = -0.12; yaw <= 0.26; yaw += 0.004) {
        for (double pitch = -0.3; pitch <= 0.3; pitch += 0.03) {
            Vec3<double> const d{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw),
                                 std::sin(pitch)};
            std::optional<std::uint64_t> const got =
                agentOnRay(agents, map, std::nullopt, origin, d);
            for (std::size_t i = 0; i < agents.size(); ++i) {
                if (got == std::optional<std::uint64_t>{agents[i].spawn.agent_id}) seen[i] = true;
            }
        }
    }
    EXPECT_TRUE(seen[0]);
    EXPECT_TRUE(seen[1]);
    EXPECT_FALSE(seen[2]) << "the wall stands in front of agent 9";
}

}  // namespace
}  // namespace unbound
