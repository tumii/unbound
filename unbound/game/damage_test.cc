#include "unbound/game/damage.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/speed_lance.hpp"

// Test contract for the momentum-to-hitpoints conversion: relations only,
// never the value of κ, the penetration factor or a row's impulse.
namespace unbound {
namespace {

using weapon::WeaponType;

MomentumF64 ns(double v) { return MomentumF64{v * kg * m / s}; }

TEST(BluntHitpointsTest, ZeroAndNegativeImpulseGiveZero) {
    EXPECT_EQ(bluntHitpoints(ns(0.0)), 0.0);
    EXPECT_EQ(bluntHitpoints(ns(-10.0)), 0.0);
    EXPECT_EQ(penetratingHitpoints(ns(0.0)), 0.0);
    EXPECT_EQ(penetratingHitpoints(ns(-10.0)), 0.0);
}

TEST(BluntHitpointsTest, PositiveImpulseGivesPositiveHitpoints) {
    EXPECT_GT(bluntHitpoints(ns(1.0)), 0.0);
    EXPECT_GT(penetratingHitpoints(ns(1.0)), 0.0);
}

TEST(BluntHitpointsTest, IsLinearAndAdditiveOnNonNegatives) {
    for (double const a : {0.0, 1.0, 37.5, 4000.0}) {
        EXPECT_DOUBLE_EQ(bluntHitpoints(ns(2.0 * a)), 2.0 * bluntHitpoints(ns(a))) << a;
        for (double const b : {0.0, 2.5, 300.0}) {
            EXPECT_DOUBLE_EQ(bluntHitpoints(ns(a + b)),
                             bluntHitpoints(ns(a)) + bluntHitpoints(ns(b)))
                << a << " + " << b;
        }
    }
}

TEST(BluntHitpointsTest, IsTheBluntConstantTimesTheImpulseInNewtonSeconds) {
    EXPECT_DOUBLE_EQ(bluntHitpoints(ns(100.0)), k_hitpoints_per_newton_second * 100.0);
}

TEST(PenetratingHitpointsTest, IsThePenetrationFactorTimesBluntEverywhere) {
    for (double const j : {-5.0, 0.0, 0.5, 1.0, 55.8, 200.0, 4000.0}) {
        EXPECT_DOUBLE_EQ(penetratingHitpoints(ns(j)), k_penetration_factor * bluntHitpoints(ns(j)))
            << j;
    }
}

TEST(BlastCentreHitpointsTest, AWeaponWithoutAnExplosionGivesZero) {
    ASSERT_FALSE(hasExtension<weapon::Explosion>(WeaponType::k_pistol));
    EXPECT_EQ(blastCentreHitpoints(WeaponType::k_pistol), 0.0);
    EXPECT_EQ(blastCentreHitpoints(WeaponType::k_none), 0.0);
}

TEST(BlastCentreHitpointsTest, EveryExplodingRowIsItsPushPlusItsExplosiveDamage) {
    for (auto const& e : weapon::k_explosion_extensions) {
        EXPECT_DOUBLE_EQ(blastCentreHitpoints(e.key),
                         bluntHitpoints(e.value.peak_impulse) + e.value.explosive_damage)
            << static_cast<int>(e.key);
    }
}

TEST(BlastCentreHitpointsTest, ImpulseAndShockRowsDealOnlyTheirPush) {
    for (auto const& e : weapon::k_explosion_extensions) {
        weapon::PayloadType const p = weapon::describe(e.key).payload;
        if (p != weapon::PayloadType::k_impulse && p != weapon::PayloadType::k_shock) continue;
        EXPECT_EQ(e.value.explosive_damage, 0.0) << static_cast<int>(e.key);
        EXPECT_DOUBLE_EQ(blastCentreHitpoints(e.key), bluntHitpoints(e.value.peak_impulse))
            << static_cast<int>(e.key);
    }
}

TEST(BlastCentreHitpointsTest, OnlyExplosivePayloadRowsCarryExplosiveDamage) {
    for (auto const& e : weapon::k_explosion_extensions) {
        if (e.value.explosive_damage > 0.0) {
            EXPECT_EQ(weapon::describe(e.key).payload, weapon::PayloadType::k_explosive)
                << static_cast<int>(e.key);
        }
    }
}

// AC3 / explosion.hpp's table note: per arm throwable behaviour, the impulse row pushes twice and
// deals half the explosive row's centre damage, the shock row pushes half.
TEST(BlastCentreHitpointsTest, ArmThrowableImpulseAndShockRowsRelateToTheExplosiveRow) {
    struct Behaviour {
        WeaponType explosive;
        WeaponType impulse;
        WeaponType shock;
    };
    std::array<Behaviour, 5> const behaviours = {{
        {WeaponType::k_grenade_impact_explosive, WeaponType::k_grenade_impact_impulse,
         WeaponType::k_grenade_impact_shock},
        {WeaponType::k_grenade_bouncy_explosive, WeaponType::k_grenade_bouncy_impulse,
         WeaponType::k_grenade_bouncy_shock},
        {WeaponType::k_grenade_sticky_explosive, WeaponType::k_grenade_sticky_impulse,
         WeaponType::k_grenade_sticky_shock},
        {WeaponType::k_mine_explosive, WeaponType::k_mine_impulse, WeaponType::k_mine_shock},
        {WeaponType::k_ground_mine_explosive, WeaponType::k_ground_mine_impulse,
         WeaponType::k_ground_mine_shock},
    }};
    for (Behaviour const& b : behaviours) {
        auto const* ex = extension<weapon::Explosion>(b.explosive);
        auto const* im = extension<weapon::Explosion>(b.impulse);
        auto const* sh = extension<weapon::Explosion>(b.shock);
        ASSERT_NE(ex, nullptr);
        ASSERT_NE(im, nullptr);
        ASSERT_NE(sh, nullptr);
        EXPECT_DOUBLE_EQ(im->peak_impulse.numerical_value_in(kg * m / s),
                         2.0 * ex->peak_impulse.numerical_value_in(kg * m / s))
            << static_cast<int>(b.impulse);
        EXPECT_DOUBLE_EQ(blastCentreHitpoints(b.impulse), bluntHitpoints(im->peak_impulse))
            << static_cast<int>(b.impulse);
        EXPECT_LT(blastCentreHitpoints(b.impulse), blastCentreHitpoints(b.explosive))
            << static_cast<int>(b.impulse);
        EXPECT_DOUBLE_EQ(sh->peak_impulse.numerical_value_in(kg * m / s),
                         0.5 * ex->peak_impulse.numerical_value_in(kg * m / s))
            << static_cast<int>(b.shock);
    }
}

TEST(WeaponTableTest, EveryRowWithAHitImpulseLaunchesRounds) {
    for (auto const& w : weapon::k_weapons) {
        if (w.firing.hit_impulse > 0.0 * kg * m / s) {
            EXPECT_GT(w.launch_speed, 0 * mm / s) << static_cast<int>(w.type);
        }
    }
}

// -- meleeHitArmorDamage -----------------------------------------

TEST(MeleeHitArmorDamageTest, EqualsRoundedPenetratingHitpointsOfTheMeleeImpulse) {
    for (WeaponType const t : {WeaponType::k_sword, WeaponType::k_shock_baton}) {
        EXPECT_EQ(meleeHitArmorDamage(t),
                  std::llround(penetratingHitpoints(meleeOf(t).hit_impulse)))
            << static_cast<int>(t);
    }
}

TEST(MeleeHitArmorDamageTest, IsPositiveForTheBladeAndTheLance) {
    EXPECT_GT(meleeHitArmorDamage(WeaponType::k_sword), 0);
    EXPECT_GT(meleeHitArmorDamage(WeaponType::k_shock_baton), 0);
}

TEST(MeleeHitArmorDamageTest, TheSpeedLanceDemandsItsBaseOnly) {
    EXPECT_EQ(meleeHitArmorDamage(WeaponType::k_speed_lance), k_speed_lance_base_hitpoints);
}

TEST(MeleeHitArmorDamageTest, NonMeleeTypeReadsTheBlade) {
    EXPECT_EQ(meleeHitArmorDamage(WeaponType::k_pistol), meleeHitArmorDamage(WeaponType::k_sword));
}

}  // namespace
}  // namespace unbound
