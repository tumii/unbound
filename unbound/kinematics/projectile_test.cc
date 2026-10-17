#include "unbound/kinematics/projectile.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>

namespace unbound {
namespace {

TEST(OutOfMapFadeTest, FullyOpaqueWhileInsideTheMap) {
    ProjectileState const p;
    EXPECT_DOUBLE_EQ(outOfMapFade(p, tickFromNanos(0)), 1.0);
    EXPECT_DOUBLE_EQ(outOfMapFade(p, tickFromNanos(5'000'000'000)), 1.0);
}

TEST(OutOfMapFadeTest, FadesLinearlyOverTheFadeWindow) {
    ProjectileState p;
    p.live.left_map_at = tickFromNanos(1'000);
    EXPECT_DOUBLE_EQ(outOfMapFade(p, *p.live.left_map_at), 1.0);
    EXPECT_NEAR(outOfMapFade(p, *p.live.left_map_at + k_out_of_map_fade / 2), 0.5, 1e-9);
    EXPECT_DOUBLE_EQ(outOfMapFade(p, *p.live.left_map_at + k_out_of_map_fade), 0.0);
    double const early = outOfMapFade(p, *p.live.left_map_at + k_out_of_map_fade / 4);
    double const late = outOfMapFade(p, *p.live.left_map_at + k_out_of_map_fade * 3 / 4);
    EXPECT_GT(early, late);
}

TEST(OutOfMapFadeTest, ClampsToZeroToOne) {
    ProjectileState p;
    p.live.left_map_at = tickFromNanos(2'000'000'000);
    EXPECT_DOUBLE_EQ(outOfMapFade(p, tickFromNanos(0)), 1.0);
    EXPECT_DOUBLE_EQ(outOfMapFade(p, *p.live.left_map_at + k_out_of_map_fade * 3), 0.0);
}

TEST(ProjectileIdentityTest, BodyBehaviorAndPayloadAreTheWeaponsOwn) {
    for (std::size_t i = 1; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        ProjectileState p;
        p.spawn.weapon = static_cast<weapon::WeaponType>(i);
        EXPECT_EQ(projectileBody(p), weapon::projectile(p.spawn.weapon)) << i;
        EXPECT_EQ(projectileBehavior(p), weapon::behavior(p.spawn.weapon)) << i;
        EXPECT_EQ(projectilePayload(p), weapon::payload(p.spawn.weapon)) << i;
    }
}

TEST(ProjectileIdentityTest, DefaultSpawnWeaponSatisfiesThePrecondition) {
    ProjectileState const p;
    EXPECT_NE(p.spawn.weapon, weapon::WeaponType::k_none);
    EXPECT_EQ(projectileBody(p), weapon::projectile(weapon::WeaponType::k_ball_launcher));
}

}  // namespace
}  // namespace unbound
