#include "src/unbound/physics/weapon_rating.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// PLAN-weapons-rating-baseline Test contract: sizeFactorPercent/profileFactorPercent/targetDps ARE
// the rating rule (pinning their eight values is the contract itself); nominalShotDamage/
// nominalDps are checked against the same tables they read, never against a re-derived literal;
// ratingApplies' exempt set; and the rating test itself -- every ratingApplies(t) row within
// k_rating_tolerance of targetDps.
namespace unbound {
namespace {

TEST(WeaponRatingTest, SizeFactorPercentMatchesTheDocumentedFactors) {
    EXPECT_EQ(sizeFactorPercent(SlotCategory::k_sidearm), 75);
    EXPECT_EQ(sizeFactorPercent(SlotCategory::k_small), 100);
    EXPECT_EQ(sizeFactorPercent(SlotCategory::k_medium), 125);
    EXPECT_EQ(sizeFactorPercent(SlotCategory::k_large), 150);
    EXPECT_EQ(sizeFactorPercent(SlotCategory::k_melee), 0);
}

TEST(WeaponRatingTest, ProfileFactorPercentMatchesTheDocumentedFactors) {
    EXPECT_EQ(profileFactorPercent(DamageProfile::k_explosive), 100);
    EXPECT_EQ(profileFactorPercent(DamageProfile::k_direct_impact), 133);
    EXPECT_EQ(profileFactorPercent(DamageProfile::k_sustained), 66);
    EXPECT_EQ(profileFactorPercent(DamageProfile::k_alpha), 50);
}

TEST(WeaponRatingTest, TargetDpsOfASmallExplosiveRowIsTheBaseline) {
    EXPECT_DOUBLE_EQ(targetDps(SlotCategory::k_small, DamageProfile::k_explosive), k_baseline_dps);
}

TEST(WeaponRatingTest, TargetDpsIsZeroForAnyMeleeProfile) {
    EXPECT_EQ(targetDps(SlotCategory::k_melee, DamageProfile::k_explosive), 0.0);
    EXPECT_EQ(targetDps(SlotCategory::k_melee, DamageProfile::k_direct_impact), 0.0);
    EXPECT_EQ(targetDps(SlotCategory::k_melee, DamageProfile::k_sustained), 0.0);
    EXPECT_EQ(targetDps(SlotCategory::k_melee, DamageProfile::k_alpha), 0.0);
}

// An exploding kind's one-shot damage is the blast peak scaled by damage_percent, with the
// direct-hit extras ignored (disc S/M share one ProjectileKind, so one peak, scaled by each row's
// own damage_percent -- never a hardcoded 500/625).
TEST(WeaponRatingTest, NominalShotDamageOfAnExplodingKindIsTheScaledBlastPeak) {
    WeaponSpec const& disc_s = weaponSpec(WeaponType::k_disc_launcher_s);
    WeaponSpec const& disc_m = weaponSpec(WeaponType::k_disc_launcher_m);
    ASSERT_EQ(disc_s.kind, disc_m.kind);
    ASSERT_TRUE(yieldPropertiesForProjectile(disc_s.kind).has_explosion);
    double const peak = yieldPropertiesForProjectile(disc_s.kind).explosion_peak_damage;
    EXPECT_DOUBLE_EQ(nominalShotDamage(WeaponType::k_disc_launcher_s),
                     peak * disc_s.damage_percent / 100.0);
    EXPECT_DOUBLE_EQ(nominalShotDamage(WeaponType::k_disc_launcher_m),
                     peak * disc_m.damage_percent / 100.0);
}

// A non-exploding (bullet) kind's one-shot damage is flat_hit_damage plus a modest kinetic term --
// only the relation is checked, never chaingun S's retuned flat_hit_damage literal itself.
TEST(WeaponRatingTest, NominalShotDamageOfABulletKindAddsAModestKineticTermToFlatDamage) {
    WeaponSpec const& chaingun_s = weaponSpec(WeaponType::k_chaingun_s);
    ASSERT_FALSE(yieldPropertiesForProjectile(chaingun_s.kind).has_explosion);
    double const damage_scale = static_cast<double>(chaingun_s.damage_percent) / 100.0;
    double const flat_scaled = chaingun_s.flat_hit_damage * damage_scale;
    double const damage = nominalShotDamage(WeaponType::k_chaingun_s);
    EXPECT_GT(damage, flat_scaled);
    EXPECT_LT(damage, flat_scaled + 10.0 * damage_scale);
}

TEST(WeaponRatingTest, NominalShotDamageIsZeroWhenPelletsIsZero) {
    ASSERT_EQ(weaponSpec(WeaponType::k_melee).pellets, 0);
    ASSERT_EQ(weaponSpec(WeaponType::k_none).pellets, 0);
    EXPECT_EQ(nominalShotDamage(WeaponType::k_melee), 0.0);
    EXPECT_EQ(nominalShotDamage(WeaponType::k_none), 0.0);
}

// The shotgun's documented 6 pellets (WeaponSpec::pellets' own doc comment) must multiply
// nominalShotDamage, not just add a flat count -- re-derived from the row's own pellets/cooldown,
// never a hardcoded 0.9s.
TEST(WeaponRatingTest, NominalDpsScalesLinearlyWithPelletCount) {
    WeaponSpec const& shotgun = weaponSpec(WeaponType::k_shotgun);
    ASSERT_EQ(shotgun.pellets, 6);
    double const cooldown_ns = static_cast<double>(toNanos(shotgun.fire_cooldown));
    double const expected = static_cast<double>(shotgun.pellets) *
                            nominalShotDamage(WeaponType::k_shotgun) * 1e9 / cooldown_ns;
    EXPECT_NEAR(nominalDps(WeaponType::k_shotgun), expected, 1e-6);
}

TEST(WeaponRatingTest, NominalDpsIsZeroWhenPelletsIsZero) {
    EXPECT_EQ(nominalDps(WeaponType::k_none), 0.0);
    EXPECT_EQ(nominalDps(WeaponType::k_melee), 0.0);
}

// PLAN-impaler: a magazine weapon's nominalDps rates one full burst-then-reload cycle, not a
// single shot's own cooldown -- re-derived from the row's own magazine/fire_cooldown/
// magazine_reload fields, never a hardcoded burst interval or reload literal.
TEST(WeaponRatingTest, NominalDpsOfAMagazineWeaponUsesTheBurstThenReloadCycle) {
    for (WeaponType const t :
         {WeaponType::k_impaler_s, WeaponType::k_impaler_m, WeaponType::k_impaler_l,
          WeaponType::k_impaler_ex_s, WeaponType::k_impaler_ex_m, WeaponType::k_impaler_ex_l}) {
        WeaponSpec const& spec = weaponSpec(t);
        ASSERT_GT(spec.magazine, 0)
            << "test setup: " << static_cast<int>(t) << " must be a magazine weapon";
        double const cooldown_s = static_cast<double>(toNanos(spec.fire_cooldown)) * 1e-9;
        double const reload_s = static_cast<double>(toNanos(spec.magazine_reload)) * 1e-9;
        double const cycle_s = static_cast<double>(spec.magazine - 1) * cooldown_s + reload_s;
        double const expected = static_cast<double>(spec.magazine) * nominalShotDamage(t) / cycle_s;
        EXPECT_NEAR(nominalDps(t), expected, 1e-6) << static_cast<int>(t);
    }
}

// A magazine weapon's own cycle is strictly longer than a single-shot weapon sharing the same
// cooldown would take per shot -- proof the magazine branch is actually exercised (a row that
// silently fell back to the plain pellet/cooldown formula would read `magazine` times too high).
TEST(WeaponRatingTest, MagazineCycleCoversMoreThanJustOneBurstInterval) {
    WeaponSpec const& impaler_m = weaponSpec(WeaponType::k_impaler_m);
    double const plain_formula = static_cast<double>(impaler_m.pellets) *
                                 nominalShotDamage(WeaponType::k_impaler_m) * 1e9 /
                                 static_cast<double>(toNanos(impaler_m.fire_cooldown));
    EXPECT_LT(nominalDps(WeaponType::k_impaler_m), plain_formula);
}

// PLAN-night4-weapon-pips-pistol-magazine: the pistol joins the exempt set (a magazine sidearm
// tuned by the developer, not the size x profile band).
TEST(WeaponRatingTest, RatingAppliesIsFalseForExactlyTheDocumentedExemptRowsAndTrueForEveryOther) {
    std::array<WeaponType, 8> const exempt = {
        WeaponType::k_melee,   WeaponType::k_shock_lance, WeaponType::k_ball_launcher,
        WeaponType::k_railgun, WeaponType::k_mortar,      WeaponType::k_arm_throw,
        WeaponType::k_pistol,  WeaponType::k_none,
    };
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const t = static_cast<WeaponType>(i);
        bool const is_exempt = std::find(exempt.begin(), exempt.end(), t) != exempt.end();
        EXPECT_EQ(ratingApplies(t), !is_exempt) << "weapon index " << i;
    }
    EXPECT_TRUE(ratingApplies(WeaponType::k_disc_launcher_s));
}

// Acceptance criterion: the disc launcher S IS the 100% reference.
TEST(WeaponRatingTest, DiscLauncherSMatchesTheBaselineDpsWithinOneHitpointPerSecond) {
    EXPECT_NEAR(nominalDps(WeaponType::k_disc_launcher_s), k_baseline_dps, 1.0);
}

// PLAN-chaingun-mass-mortar-unique: the compensation (flat_hit_damage raised per row to offset the
// lighter k_chaingun_round) must not disturb the intended small/medium/large dps ordering -- a
// relation on nominalDps itself, never the retuned flat_hit_damage/target literals.
TEST(WeaponRatingTest, ChaingunNominalDpsStrictlyIncreasesBySize) {
    EXPECT_LT(nominalDps(WeaponType::k_chaingun_s), nominalDps(WeaponType::k_chaingun_m));
    EXPECT_LT(nominalDps(WeaponType::k_chaingun_m), nominalDps(WeaponType::k_chaingun_l));
}

// The rating test itself (acceptance criterion): every rated row's nominalDps sits within
// k_rating_tolerance of the rule's own targetDps for its slot/profile. Only the relation is
// checked -- never a rated row's own retuned flat_hit_damage/cooldown literal.
TEST(WeaponRatingTest, EveryRatedRowIsWithinToleranceOfItsTargetDps) {
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const t = static_cast<WeaponType>(i);
        if (!ratingApplies(t)) continue;
        WeaponSpec const& spec = weaponSpec(t);
        double const target = targetDps(spec.slot, spec.profile);
        double const actual = nominalDps(t);
        EXPECT_NEAR(actual, target, k_rating_tolerance * target)
            << "weapon index " << i << " (" << spec.name << ")";
    }
}

}  // namespace
}  // namespace unbound
