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

// -- bluntHitpoints / penetratingHitpoints boundaries ----------------

TEST(BluntHitpointsTest, ZeroIsTheBoundaryJustAboveItIsPositiveAndLinear) {
    EXPECT_EQ(bluntHitpoints(ns(0.0)), 0.0);
    double const tiny = 1e-9;
    EXPECT_GT(bluntHitpoints(ns(tiny)), 0.0);
    EXPECT_DOUBLE_EQ(bluntHitpoints(ns(tiny)), k_hitpoints_per_newton_second * tiny);
}

TEST(PenetratingHitpointsTest, DealsOneHitpointPerNewtonSecond) {
    for (double const j : {1e-9, 0.5, 1.0, 55.8, 200.0, 4000.0}) {
        EXPECT_NEAR(penetratingHitpoints(ns(j)), j, 1e-12 * j) << j;
    }
}

// -- k_explosion_extensions: relations between rows (no row value pinned) --

namespace {

double newtonSeconds(WeaponType w) {
    weapon::Explosion const* const e = extension<weapon::Explosion>(w);
    return e == nullptr ? -1.0 : e->peak_impulse.numerical_value_in(kg * m / s);
}

double yieldOf(WeaponType w) { return extension<weapon::Explosion>(w)->explosive_damage; }

constexpr std::array<WeaponType, 3> k_discs = {
    WeaponType::k_disc_launcher_s, WeaponType::k_disc_launcher_m, WeaponType::k_disc_launcher_l};

struct Chassis {
    WeaponType explosive;
    WeaponType impulse;
    WeaponType shock;
};

constexpr std::array<Chassis, 5> k_arm_chassis = {{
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

}  // namespace

TEST(ExplosionTableTest, DiscRowsSplitTheirCentreDamageHalfPushHalfYield) {
    for (WeaponType const w : k_discs) {
        ASSERT_GT(newtonSeconds(w), 0.0) << static_cast<int>(w);
        EXPECT_DOUBLE_EQ(bluntHitpoints(extension<weapon::Explosion>(w)->peak_impulse), yieldOf(w))
            << static_cast<int>(w);
    }
}

TEST(ExplosionTableTest, DiscRowsPushInProportionToTheirCentreDamage) {
    double const ratio_s = newtonSeconds(k_discs[0]) / blastCentreHitpoints(k_discs[0]);
    for (WeaponType const w : k_discs) {
        EXPECT_DOUBLE_EQ(newtonSeconds(w) / blastCentreHitpoints(w), ratio_s)
            << static_cast<int>(w);
    }
}

TEST(ExplosionTableTest, EveryImpulsePayloadRowHasNoYield) {
    int rows = 0;
    for (auto const& e : weapon::k_explosion_extensions) {
        if (weapon::describe(e.key).payload != weapon::PayloadType::k_impulse) continue;
        ++rows;
        EXPECT_EQ(e.value.explosive_damage, 0.0) << static_cast<int>(e.key);
        EXPECT_GT(e.value.peak_impulse, 0.0 * kg * m / s) << static_cast<int>(e.key);
    }
    EXPECT_GT(rows, 0);
}

TEST(ExplosionTableTest, ArmImpulseRowsAndTheGrenadeLauncherSPushAlike) {
    double const launcher_s = newtonSeconds(WeaponType::k_grenade_launcher_s);
    ASSERT_GT(launcher_s, 0.0);
    for (Chassis const& c : k_arm_chassis) {
        EXPECT_DOUBLE_EQ(newtonSeconds(c.impulse), launcher_s) << static_cast<int>(c.impulse);
    }
}

TEST(ExplosionTableTest, GrenadeLauncherMAndLPushTheirDocumentedMultiplesOfTheS) {
    double const launcher_s = newtonSeconds(WeaponType::k_grenade_launcher_s);
    EXPECT_NEAR(newtonSeconds(WeaponType::k_grenade_launcher_m) / launcher_s, 1.24, 1e-9);
    EXPECT_NEAR(newtonSeconds(WeaponType::k_grenade_launcher_l) / launcher_s, 1.5, 1e-9);
}

TEST(ExplosionTableTest, TheThumperPushesAsTheGrenadeLauncherL) {
    EXPECT_DOUBLE_EQ(newtonSeconds(WeaponType::k_thumper),
                     newtonSeconds(WeaponType::k_grenade_launcher_l));
}

TEST(ExplosionTableTest, ArmShockRowsPushHalfTheExplosiveRowOfTheirChassis) {
    for (Chassis const& c : k_arm_chassis) {
        ASSERT_GT(newtonSeconds(c.explosive), 0.0) << static_cast<int>(c.explosive);
        EXPECT_DOUBLE_EQ(newtonSeconds(c.shock), 0.5 * newtonSeconds(c.explosive))
            << static_cast<int>(c.shock);
    }
}

TEST(ExplosionTableTest, ArmExplosiveRowsKeepTheExTipRowsCentreDamage) {
    double const ex_tip = blastCentreHitpoints(WeaponType::k_wrist_crossbow_ex);
    ASSERT_GT(ex_tip, 0.0);
    for (WeaponType const t :
         {WeaponType::k_impaler_ex_s, WeaponType::k_impaler_ex_m, WeaponType::k_impaler_ex_l}) {
        EXPECT_DOUBLE_EQ(blastCentreHitpoints(t), ex_tip) << static_cast<int>(t);
    }
    for (Chassis const& c : k_arm_chassis) {
        EXPECT_DOUBLE_EQ(blastCentreHitpoints(c.explosive), ex_tip)
            << static_cast<int>(c.explosive);
    }
}

// The two rows that fix κ (damage.hpp): relations, never their literal values.
TEST(ExplosionTableTest, CornerstoneDiscSPushPartEqualsItsYield) {
    auto const* disc = extension<weapon::Explosion>(WeaponType::k_disc_launcher_s);
    ASSERT_NE(disc, nullptr);
    ASSERT_GT(disc->explosive_damage, 0.0);
    EXPECT_DOUBLE_EQ(bluntHitpoints(disc->peak_impulse), disc->explosive_damage);
}

TEST(ExplosionTableTest, CornerstoneImpulseGrenadeCentreDamageIsItsPushPart) {
    auto const* grenade = extension<weapon::Explosion>(WeaponType::k_grenade_impact_impulse);
    ASSERT_NE(grenade, nullptr);
    ASSERT_GT(bluntHitpoints(grenade->peak_impulse), 0.0);
    EXPECT_DOUBLE_EQ(blastCentreHitpoints(WeaponType::k_grenade_impact_impulse),
                     bluntHitpoints(grenade->peak_impulse));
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
