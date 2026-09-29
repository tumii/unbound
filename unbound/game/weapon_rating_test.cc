#include "unbound/game/weapon_rating.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"

// PLAN-weapons-rating-baseline Test contract: sizeFactorPercent/profileFactorPercent/targetDps ARE
// the rating rule (pinning their eight values is the contract itself); nominalShotDamage/
// nominalDps are checked against the same tables they read, never against a re-derived literal;
// ratingApplies' exempt set; and the rating test itself -- every ratingApplies(t) row within
// k_rating_tolerance of targetDps.
namespace unbound {
namespace {

TEST(WeaponRatingTest, SizeFactorPercentMatchesTheDocumentedFactors) {
    EXPECT_EQ(sizeFactorPercent(weapon::WeaponCategoryType::k_side_arm), 75);
    EXPECT_EQ(sizeFactorPercent(weapon::WeaponCategoryType::k_small), 100);
    EXPECT_EQ(sizeFactorPercent(weapon::WeaponCategoryType::k_medium), 125);
    EXPECT_EQ(sizeFactorPercent(weapon::WeaponCategoryType::k_large), 150);
    EXPECT_EQ(sizeFactorPercent(weapon::WeaponCategoryType::k_melee), 0);
}

TEST(WeaponRatingTest, ProfileFactorPercentMatchesTheDocumentedFactors) {
    EXPECT_EQ(profileFactorPercent(weapon::DamageProfile::k_explosive), 100);
    EXPECT_EQ(profileFactorPercent(weapon::DamageProfile::k_direct_impact), 133);
    EXPECT_EQ(profileFactorPercent(weapon::DamageProfile::k_sustained), 66);
    EXPECT_EQ(profileFactorPercent(weapon::DamageProfile::k_alpha), 50);
}

TEST(WeaponRatingTest, TargetDpsOfASmallExplosiveRowIsTheBaseline) {
    EXPECT_DOUBLE_EQ(
        targetDps(weapon::WeaponCategoryType::k_small, weapon::DamageProfile::k_explosive,
                  weapon::PayloadType::k_explosive),
        k_baseline_dps);
}

TEST(WeaponRatingTest, TargetDpsIsZeroForAnyMeleeProfile) {
    EXPECT_EQ(targetDps(weapon::WeaponCategoryType::k_melee, weapon::DamageProfile::k_explosive,
                        weapon::PayloadType::k_explosive),
              0.0);
    EXPECT_EQ(targetDps(weapon::WeaponCategoryType::k_melee, weapon::DamageProfile::k_direct_impact,
                        weapon::PayloadType::k_explosive),
              0.0);
    EXPECT_EQ(targetDps(weapon::WeaponCategoryType::k_melee, weapon::DamageProfile::k_sustained,
                        weapon::PayloadType::k_explosive),
              0.0);
    EXPECT_EQ(targetDps(weapon::WeaponCategoryType::k_melee, weapon::DamageProfile::k_alpha,
                        weapon::PayloadType::k_explosive),
              0.0);
}

// PLAN-grenade-dps-and-sidearm-swap: the payload factor IS the rating rule -- impulse 50, every
// other payload (k_none and the k_count sentinel included) 100.
TEST(WeaponRatingTest, PayloadFactorPercentIsHalfForImpulseAndFullForEveryOtherPayload) {
    for (std::size_t i = 0; i <= toUnderlying(weapon::PayloadType::k_count); ++i) {
        auto const payload = static_cast<weapon::PayloadType>(i);
        int const expected = payload == weapon::PayloadType::k_impulse ? 50 : 100;
        EXPECT_EQ(payloadFactorPercent(payload), expected) << "payload index " << i;
    }
}

// targetDps is the documented product of the three factors, for a spread of triples.
TEST(WeaponRatingTest, TargetDpsIsTheProductOfSizeProfileAndPayloadFactors) {
    struct Triple {
        weapon::WeaponCategoryType category;
        weapon::DamageProfile profile;
        weapon::PayloadType payload;
    };
    std::array<Triple, 5> const triples = {{
        {weapon::WeaponCategoryType::k_small, weapon::DamageProfile::k_explosive,
         weapon::PayloadType::k_impulse},
        {weapon::WeaponCategoryType::k_large, weapon::DamageProfile::k_explosive,
         weapon::PayloadType::k_impulse},
        {weapon::WeaponCategoryType::k_medium, weapon::DamageProfile::k_direct_impact,
         weapon::PayloadType::k_kinetic},
        {weapon::WeaponCategoryType::k_side_arm, weapon::DamageProfile::k_sustained,
         weapon::PayloadType::k_shock},
        {weapon::WeaponCategoryType::k_medium, weapon::DamageProfile::k_alpha,
         weapon::PayloadType::k_none},
    }};
    for (Triple const& t : triples) {
        double const expected = k_baseline_dps * sizeFactorPercent(t.category) / 100.0 *
                                profileFactorPercent(t.profile) / 100.0 *
                                payloadFactorPercent(t.payload) / 100.0;
        EXPECT_DOUBLE_EQ(targetDps(t.category, t.profile, t.payload), expected)
            << static_cast<int>(t.category) << "/" << static_cast<int>(t.profile) << "/"
            << static_cast<int>(t.payload);
    }
}

TEST(WeaponRatingTest, AnImpulsePayloadHalvesTheTargetOfTheSameSizeAndProfile) {
    for (weapon::WeaponCategoryType const c :
         {weapon::WeaponCategoryType::k_side_arm, weapon::WeaponCategoryType::k_small,
          weapon::WeaponCategoryType::k_medium, weapon::WeaponCategoryType::k_large}) {
        EXPECT_DOUBLE_EQ(
            targetDps(c, weapon::DamageProfile::k_explosive, weapon::PayloadType::k_impulse),
            0.5 *
                targetDps(c, weapon::DamageProfile::k_explosive, weapon::PayloadType::k_explosive))
            << static_cast<int>(c);
    }
}

// An exploding kind's one-shot damage is the blast peak scaled by damage_percent, with the
// direct-hit extras ignored (disc S/M share one weapon::ProjectileType, so one peak, scaled by each
// row's own damage_percent -- never a hardcoded 500/625).
TEST(WeaponRatingTest, NominalShotDamageOfAnExplodingKindIsTheScaledBlastPeak) {
    weapon::WeaponDescription const& disc_s =
        weapon::describe(weapon::WeaponType::k_disc_launcher_s);
    weapon::WeaponDescription const& disc_m =
        weapon::describe(weapon::WeaponType::k_disc_launcher_m);
    ASSERT_EQ(weapon::projectile(disc_s.type), weapon::projectile(disc_m.type));
    ASSERT_TRUE(
        yieldPropertiesForWeapon(referenceWeapon(weapon::projectile(disc_s.type))).has_explosion);
    double const peak = yieldPropertiesForWeapon(referenceWeapon(weapon::projectile(disc_s.type)))
                            .explosion_peak_damage;
    EXPECT_DOUBLE_EQ(nominalShotDamage(weapon::WeaponType::k_disc_launcher_s),
                     peak * damagePercent(disc_s.type) / 100.0);
    EXPECT_DOUBLE_EQ(nominalShotDamage(weapon::WeaponType::k_disc_launcher_m),
                     peak * damagePercent(disc_m.type) / 100.0);
}

// A non-exploding (bullet) kind's one-shot damage is flat_hit_damage plus a modest kinetic term --
// only the relation is checked, never chaingun S's retuned flat_hit_damage literal itself.
TEST(WeaponRatingTest, NominalShotDamageOfABulletKindAddsAModestKineticTermToFlatDamage) {
    weapon::WeaponDescription const& chaingun_s =
        weapon::describe(weapon::WeaponType::k_chaingun_s);
    ASSERT_FALSE(yieldPropertiesForWeapon(referenceWeapon(weapon::projectile(chaingun_s.type)))
                     .has_explosion);
    double const damage_scale = static_cast<double>(damagePercent(chaingun_s.type)) / 100.0;
    double const flat_scaled = chaingun_s.firing.flat_hit_damage * damage_scale;
    double const damage = nominalShotDamage(weapon::WeaponType::k_chaingun_s);
    EXPECT_GT(damage, flat_scaled);
    EXPECT_LT(damage, flat_scaled + 10.0 * damage_scale);
}

TEST(WeaponRatingTest, NominalShotDamageIsZeroWhenPelletsIsZero) {
    ASSERT_EQ(weapon::describe(weapon::WeaponType::k_melee).firing.pellets, 0);
    ASSERT_EQ(weapon::describe(weapon::WeaponType::k_none).firing.pellets, 0);
    EXPECT_EQ(nominalShotDamage(weapon::WeaponType::k_melee), 0.0);
    EXPECT_EQ(nominalShotDamage(weapon::WeaponType::k_none), 0.0);
}

// The shotgun's documented 6 pellets (weapon::WeaponDescription::pellets' own doc comment) must
// multiply nominalShotDamage, not just add a flat count -- re-derived from the row's own
// pellets/cooldown, never a hardcoded 0.9s.
TEST(WeaponRatingTest, NominalDpsScalesLinearlyWithPelletCount) {
    weapon::WeaponDescription const& shotgun = weapon::describe(weapon::WeaponType::k_shotgun);
    ASSERT_EQ(shotgun.firing.pellets, 6);
    double const cooldown_ns = static_cast<double>(toNanos(shotgun.cooldown));
    double const expected = static_cast<double>(shotgun.firing.pellets) *
                            nominalShotDamage(weapon::WeaponType::k_shotgun) * 1e9 / cooldown_ns;
    EXPECT_NEAR(nominalDps(weapon::WeaponType::k_shotgun), expected, 1e-6);
}

TEST(WeaponRatingTest, NominalDpsIsZeroWhenPelletsIsZero) {
    EXPECT_EQ(nominalDps(weapon::WeaponType::k_none), 0.0);
    EXPECT_EQ(nominalDps(weapon::WeaponType::k_melee), 0.0);
}

// PLAN-impaler: a magazine weapon's nominalDps rates one full burst-then-reload cycle, not a
// single shot's own cooldown -- re-derived from the row's own magazine/fire_cooldown/
// magazine_reload fields, never a hardcoded burst interval or reload literal.
TEST(WeaponRatingTest, NominalDpsOfAMagazineWeaponUsesTheBurstThenReloadCycle) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
          weapon::WeaponType::k_impaler_l, weapon::WeaponType::k_impaler_ex_s,
          weapon::WeaponType::k_impaler_ex_m, weapon::WeaponType::k_impaler_ex_l}) {
        weapon::WeaponDescription const& spec = weapon::describe(t);
        ASSERT_GT(magazineRounds(spec.type), 0)
            << "test setup: " << static_cast<int>(t) << " must be a magazine weapon";
        double const cooldown_s = static_cast<double>(toNanos(spec.cooldown)) * 1e-9;
        double const reload_s = static_cast<double>(toNanos(magazineReload(spec.type))) * 1e-9;
        double const cycle_s =
            static_cast<double>(magazineRounds(spec.type) - 1) * cooldown_s + reload_s;
        double const expected =
            static_cast<double>(magazineRounds(spec.type)) * nominalShotDamage(t) / cycle_s;
        EXPECT_NEAR(nominalDps(t), expected, 1e-6) << static_cast<int>(t);
    }
}

// A magazine weapon's own cycle is strictly longer than a single-shot weapon sharing the same
// cooldown would take per shot -- proof the magazine branch is actually exercised (a row that
// silently fell back to the plain pellet/cooldown formula would read `magazine` times too high).
TEST(WeaponRatingTest, MagazineCycleCoversMoreThanJustOneBurstInterval) {
    weapon::WeaponDescription const& impaler_m = weapon::describe(weapon::WeaponType::k_impaler_m);
    double const plain_formula = static_cast<double>(impaler_m.firing.pellets) *
                                 nominalShotDamage(weapon::WeaponType::k_impaler_m) * 1e9 /
                                 static_cast<double>(toNanos(impaler_m.cooldown));
    EXPECT_LT(nominalDps(weapon::WeaponType::k_impaler_m), plain_formula);
}

// PLAN-night4-weapon-pips-pistol-magazine: the pistol joins the exempt set (a magazine sidearm
// tuned by the developer, not the size x profile band).
TEST(WeaponRatingTest, RatingAppliesIsFalseForExactlyTheDocumentedExemptRowsAndTrueForEveryOther) {
    std::array<weapon::WeaponType, 7> const exempt = {
        weapon::WeaponType::k_melee,         weapon::WeaponType::k_shock_lance,
        weapon::WeaponType::k_ball_launcher, weapon::WeaponType::k_railgun,
        weapon::WeaponType::k_mortar,        weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_none,
    };
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const t = static_cast<weapon::WeaponType>(i);
        // every arm item (throwables, grapple, protector) is exempt too
        bool const is_exempt = std::find(exempt.begin(), exempt.end(), t) != exempt.end() ||
                               weapon::isArmItemWeapon(t);
        EXPECT_EQ(ratingApplies(t), !is_exempt) << "weapon index " << i;
    }
    EXPECT_TRUE(ratingApplies(weapon::WeaponType::k_disc_launcher_s));
}

// Acceptance criterion: the disc launcher S IS the 100% reference.
TEST(WeaponRatingTest, DiscLauncherSMatchesTheBaselineDpsWithinOneHitpointPerSecond) {
    EXPECT_NEAR(nominalDps(weapon::WeaponType::k_disc_launcher_s), k_baseline_dps, 1.0);
}

// PLAN-chaingun-mass-mortar-unique: the compensation (flat_hit_damage raised per row to offset the
// lighter k_bullet_light) must not disturb the intended small/medium/large dps ordering -- a
// relation on nominalDps itself, never the retuned flat_hit_damage/target literals.
TEST(WeaponRatingTest, ChaingunNominalDpsStrictlyIncreasesBySize) {
    EXPECT_LT(nominalDps(weapon::WeaponType::k_chaingun_s),
              nominalDps(weapon::WeaponType::k_chaingun_m));
    EXPECT_LT(nominalDps(weapon::WeaponType::k_chaingun_m),
              nominalDps(weapon::WeaponType::k_chaingun_l));
}

// The rating test itself (acceptance criterion): every rated row's nominalDps sits within
// k_rating_tolerance of the rule's own targetDps for its slot/profile. Only the relation is
// checked -- never a rated row's own retuned flat_hit_damage/cooldown literal.
TEST(WeaponRatingTest, EveryRatedRowIsWithinToleranceOfItsTargetDps) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const t = static_cast<weapon::WeaponType>(i);
        if (!ratingApplies(t)) continue;
        weapon::WeaponDescription const& spec = weapon::describe(t);
        double const target = targetDps(spec.category, spec.firing.profile, spec.payload);
        double const actual = nominalDps(t);
        EXPECT_NEAR(actual, target, k_rating_tolerance * target)
            << "weapon index " << i << " (" << spec.display_name << ")";
    }
}

// Acceptance criterion 1 as a relation: per size, the grenade launcher rates at about half the
// disc launcher's nominalDps (0.5 within k_rating_tolerance), never a cooldown literal.
TEST(WeaponRatingTest, GrenadeLauncherNominalDpsIsAboutHalfTheDiscLauncherOfTheSameSize) {
    std::array<std::pair<weapon::WeaponType, weapon::WeaponType>, 3> const pairs = {{
        {weapon::WeaponType::k_grenade_launcher_s, weapon::WeaponType::k_disc_launcher_s},
        {weapon::WeaponType::k_grenade_launcher_m, weapon::WeaponType::k_disc_launcher_m},
        {weapon::WeaponType::k_grenade_launcher_l, weapon::WeaponType::k_disc_launcher_l},
    }};
    for (auto const& [grenade, disc] : pairs) {
        ASSERT_TRUE(ratingApplies(grenade));
        ASSERT_TRUE(ratingApplies(disc));
        double const ratio = nominalDps(grenade) / nominalDps(disc);
        EXPECT_NEAR(ratio, 0.5, 0.5 * k_rating_tolerance) << static_cast<int>(grenade);
    }
}

}  // namespace
}  // namespace unbound
