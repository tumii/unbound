/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/landing_approach.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"

// landingApproach (render/landing_approach.hpp \detail): the range below the feet, the reach of
// the flight path over the horizon and its cap, against flat ground and a structure wall. Heights
// and speeds are chosen well clear of each documented range's end.
namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

PlayerState flying(suit::SuitType t, std::int32_t x_mm, std::int32_t y_mm, std::int32_t z_mm,
                   std::int32_t vx = 0, std::int32_t vy = 0, std::int32_t vz = 0) {
    PlayerState a;
    a.spawn.suit_type = t;
    a.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
    a.live.body.prev_position = a.live.body.position;
    a.live.body.velocity = Vec3<ExactSpeed>{vx * mm / s, vy * mm / s, vz * mm / s};
    return a;
}

TEST(LandingApproachTest, StandingOnTheGroundIsNear) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) EXPECT_TRUE(landingApproach(flying(t, 0, 0, 0), map));
}

TEST(LandingApproachTest, StillFeetJustInsideTheRangeBelowAreNearAndJustOutsideAreNot) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) {
        EXPECT_TRUE(landingApproach(flying(t, 500, -300, 1400), map));
        EXPECT_FALSE(landingApproach(flying(t, 500, -300, 1600), map));
    }
}

TEST(LandingApproachTest, FallingFastEnoughToReachTheGroundWithinTheHorizonIsNear) {
    GameMap const map = wideFlatFloor();
    for (suit::SuitType const t : k_suits) {
        // 10 m up: 40 m/s covers 16 m in 0.4 s, 5 m/s only 2 m.
        EXPECT_TRUE(landingApproach(flying(t, 0, 0, 10'000, 0, 0, -40'000), map));
        EXPECT_FALSE(landingApproach(flying(t, 0, 0, 10'000, 0, 0, -5'000), map));
    }
}

TEST(LandingApproachTest, FlyingFastAtAWallIsNearAndAwayFromItIsNot) {
    GameMap const map = flatFloorWithWall();
    auto const x = static_cast<std::int32_t>(k_fixture_wall_face_x_mm) - 2500;
    for (suit::SuitType const t : k_suits) {
        // 3 m over the floor, below the 6 m wall top: 10 m/s covers 4 m in 0.4 s.
        EXPECT_TRUE(landingApproach(flying(t, x, 0, 3000, 10'000, 0, 0), map));
        EXPECT_FALSE(landingApproach(flying(t, x, 0, 3000, -10'000, 0, 0), map));
        EXPECT_FALSE(landingApproach(flying(t, x, 0, 3000), map));
    }
}

TEST(LandingApproachTest, RisingFastInOpenAirIsNotNear) {
    GameMap const map = wideFlatFloor();
    for (suit::SuitType const t : k_suits) {
        EXPECT_FALSE(landingApproach(flying(t, 0, 0, 10'000, 0, 0, 60'000), map));
        EXPECT_FALSE(landingApproach(flying(t, 0, 0, 10'000, 20'000, 0, 30'000), map));
    }
}

// 100 m/s would reach 40 m in the horizon; the cast's cap stops it short of ground 25 m out.
TEST(LandingApproachTest, AVeryFastFlightDoesNotSeeGroundBeyondTheCap) {
    GameMap const map = kilometreFlatFloor();
    for (suit::SuitType const t : k_suits) {
        EXPECT_FALSE(landingApproach(flying(t, 0, 0, 25'000, 0, 0, -100'000), map));
        // The same flight 15 m up is within the cap.
        EXPECT_TRUE(landingApproach(flying(t, 0, 0, 15'000, 0, 0, -100'000), map));
    }
}

TEST(LandingApproachTest, OnlyPositionAndVelocityMatter) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) {
        for (std::int32_t const z : {1400, 1600, 5000}) {
            PlayerState plain = flying(t, 0, 0, z, 0, 0, -2000);
            PlayerState busy = plain;
            busy.live.body.grounded = true;
            busy.live.body.jetting = true;
            busy.live.body.skiing = true;
            busy.live.look.view_yaw = 12345;
            busy.live.look.view_pitch = -3000;
            EXPECT_EQ(landingApproach(plain, map), landingApproach(busy, map)) << z;
        }
    }
}

}  // namespace
}  // namespace unbound::render
