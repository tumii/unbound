#include "src/unbound/physics/laser_ray.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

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

}  // namespace
}  // namespace unbound
