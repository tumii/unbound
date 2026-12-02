/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/projectile.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "unbound/common/weapon/impact_behavior.hpp"
#include "unbound/common/weapon/payload_type.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/projectile.hpp"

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

ProjectileState roundOf(weapon::WeaponType w, ProjectileMotion motion) {
    ProjectileState p;
    p.spawn.weapon = w;
    p.live.motion = motion;
    return p;
}

constexpr weapon::WeaponType k_hover_mine =
    weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive);
constexpr weapon::WeaponType k_sticky_round =
    weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky, weapon::PayloadType::k_explosive);

TEST(SettledHoverMineTest, AHoverRoundHoveringIsSettled) {
    ASSERT_NE(k_hover_mine, weapon::WeaponType::k_none);
    EXPECT_TRUE(settledHoverMine(roundOf(k_hover_mine, ProjectileMotion::k_hover)));
}

TEST(SettledHoverMineTest, AHoverRoundInFlightIsNotSettled) {
    EXPECT_FALSE(settledHoverMine(roundOf(k_hover_mine, ProjectileMotion::k_free)));
}

TEST(SettledHoverMineTest, ANonHoverRoundIsNeverSettledInAnyMotion) {
    ASSERT_NE(k_sticky_round, weapon::WeaponType::k_none);
    for (ProjectileMotion const m : {ProjectileMotion::k_free, ProjectileMotion::k_stuck,
                                     ProjectileMotion::k_hover, ProjectileMotion::k_attached}) {
        EXPECT_FALSE(settledHoverMine(roundOf(k_sticky_round, m))) << static_cast<int>(m);
    }
}

TEST(SettledHoverMineTest, EveryWeaponFollowsItsBehaviourAndMotion) {
    for (std::size_t i = 1; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::projectile(w) == weapon::ProjectileType::k_none) continue;
        bool const hover = weapon::behavior(w) == weapon::ImpactBehavior::k_hover;
        EXPECT_EQ(settledHoverMine(roundOf(w, ProjectileMotion::k_hover)), hover) << i;
        EXPECT_FALSE(settledHoverMine(roundOf(w, ProjectileMotion::k_free))) << i;
    }
}

}  // namespace
}  // namespace unbound
