#include "unbound/game/weapon_rating.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"

// Test contract: sizeFactorPercent/profileFactorPercent/targetDps ARE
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

// The payload factor IS the rating rule -- impulse below full, every
// other payload (k_none and the k_count sentinel included) 100.
TEST(WeaponRatingTest, PayloadFactorPercentIsReducedForImpulseAndFullForEveryOtherPayload) {
    int const impulse = payloadFactorPercent(weapon::PayloadType::k_impulse);
    EXPECT_GT(impulse, 0);
    EXPECT_LT(impulse, 100);
    for (std::size_t i = 0; i <= toUnderlying(weapon::PayloadType::k_count); ++i) {
        auto const payload = static_cast<weapon::PayloadType>(i);
        if (payload == weapon::PayloadType::k_impulse) continue;
        EXPECT_EQ(payloadFactorPercent(payload), 100) << "payload index " << i;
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

TEST(WeaponRatingTest, AnImpulsePayloadScalesTheTargetOfTheSameSizeAndProfileByItsFactor) {
    for (weapon::WeaponCategoryType const c :
         {weapon::WeaponCategoryType::k_side_arm, weapon::WeaponCategoryType::k_small,
          weapon::WeaponCategoryType::k_medium, weapon::WeaponCategoryType::k_large}) {
        EXPECT_DOUBLE_EQ(
            targetDps(c, weapon::DamageProfile::k_explosive, weapon::PayloadType::k_impulse),
            payloadFactorPercent(weapon::PayloadType::k_impulse) / 100.0 *
                targetDps(c, weapon::DamageProfile::k_explosive, weapon::PayloadType::k_explosive))
            << static_cast<int>(c);
    }
}

// An exploding row's one-shot damage is its blast-centre hitpoints, with the direct-hit extras
// ignored.
TEST(WeaponRatingTest, NominalShotDamageOfAnExplodingKindIsTheBlastCentre) {
    for (weapon::WeaponType t :
         {weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
          weapon::WeaponType::k_impaler_ex_s}) {
        ASSERT_TRUE(yieldPropertiesForWeapon(t).has_explosion);
        EXPECT_DOUBLE_EQ(nominalShotDamage(t), blastCentreHitpoints(t));
    }
}

// A non-exploding row's one-shot damage is its nominal direct hit (a light at rest, launch speed).
TEST(WeaponRatingTest, NominalShotDamageOfADirectRowIsItsNominalDirectHit) {
    for (weapon::WeaponType t : {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_pistol,
                                 weapon::WeaponType::k_railgun}) {
        ASSERT_FALSE(yieldPropertiesForWeapon(t).has_explosion);
        EXPECT_DOUBLE_EQ(nominalShotDamage(t), nominalDirectHitDemand(t));
    }
}

TEST(WeaponRatingTest, NominalShotDamageIsZeroWhenPelletsIsZero) {
    ASSERT_EQ(weapon::describe(weapon::WeaponType::k_sword).firing.pellets, 0);
    ASSERT_EQ(weapon::describe(weapon::WeaponType::k_none).firing.pellets, 0);
    EXPECT_EQ(nominalShotDamage(weapon::WeaponType::k_sword), 0.0);
    EXPECT_EQ(nominalShotDamage(weapon::WeaponType::k_none), 0.0);
}

// The shotgun's pellets (weapon::WeaponDescription::pellets' own doc comment) must
// multiply nominalShotDamage, not just add a flat count -- re-derived from the row's own
// pellets/cooldown, never a hardcoded 0.9s.
TEST(WeaponRatingTest, NominalDpsScalesLinearlyWithPelletCount) {
    weapon::WeaponDescription const& shotgun = weapon::describe(weapon::WeaponType::k_shotgun);
    ASSERT_GT(shotgun.firing.pellets, 1);
    double const cooldown_ns = static_cast<double>(toNanos(shotgun.cooldown));
    double const expected = static_cast<double>(shotgun.firing.pellets) *
                            nominalShotDamage(weapon::WeaponType::k_shotgun) * 1e9 / cooldown_ns;
    EXPECT_NEAR(nominalDps(weapon::WeaponType::k_shotgun), expected, 1e-6);
}

TEST(WeaponRatingTest, NominalDpsIsZeroWhenPelletsIsZero) {
    EXPECT_EQ(nominalDps(weapon::WeaponType::k_none), 0.0);
    EXPECT_EQ(nominalDps(weapon::WeaponType::k_sword), 0.0);
}

// A magazine weapon's nominalDps rates one full burst-then-reload cycle, not a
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

// The pistol, the revolver and the wrist crossbows are in the exempt set (sidearms
// tuned by hand, not the size x profile band).
TEST(WeaponRatingTest, RatingAppliesIsFalseForExactlyTheDocumentedExemptRowsAndTrueForEveryOther) {
    std::array<weapon::WeaponType, 13> const exempt = {
        weapon::WeaponType::k_sword,
        weapon::WeaponType::k_shock_baton,
        weapon::WeaponType::k_speed_lance,
        weapon::WeaponType::k_buckler,
        weapon::WeaponType::k_ball_launcher,
        weapon::WeaponType::k_railgun,
        weapon::WeaponType::k_mortar,
        weapon::WeaponType::k_boom_blaster,
        weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_revolver,
        weapon::WeaponType::k_none,
        weapon::WeaponType::k_wrist_crossbow,
        weapon::WeaponType::k_wrist_crossbow_ex,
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

// The per-row hit_yield must not disturb the intended
// small/medium/large dps ordering -- a relation on nominalDps itself, never the
// hit_yield/target literals.
TEST(WeaponRatingTest, ChaingunNominalDpsStrictlyIncreasesBySize) {
    EXPECT_LT(nominalDps(weapon::WeaponType::k_chaingun_s),
              nominalDps(weapon::WeaponType::k_chaingun_m));
    EXPECT_LT(nominalDps(weapon::WeaponType::k_chaingun_m),
              nominalDps(weapon::WeaponType::k_chaingun_l));
}

// The rating test itself (acceptance criterion): every rated row's nominalDps sits within
// k_rating_tolerance of the rule's own targetDps for its slot/profile. Only the relation is
// checked -- never a rated row's own retuned hit_yield/cooldown literal.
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

// Per size, the grenade launcher rates at about the impulse payload factor of the disc
// launcher's nominalDps (within k_rating_tolerance), never a cooldown literal.
TEST(WeaponRatingTest, GrenadeLauncherNominalDpsIsTheImpulseFactorOfTheDiscLauncherOfTheSameSize) {
    std::array<std::pair<weapon::WeaponType, weapon::WeaponType>, 3> const pairs = {{
        {weapon::WeaponType::k_grenade_launcher_s, weapon::WeaponType::k_disc_launcher_s},
        {weapon::WeaponType::k_grenade_launcher_m, weapon::WeaponType::k_disc_launcher_m},
        {weapon::WeaponType::k_grenade_launcher_l, weapon::WeaponType::k_disc_launcher_l},
    }};
    for (auto const& [grenade, disc] : pairs) {
        ASSERT_TRUE(ratingApplies(grenade));
        ASSERT_TRUE(ratingApplies(disc));
        double const ratio = nominalDps(grenade) / nominalDps(disc);
        double const factor = payloadFactorPercent(weapon::PayloadType::k_impulse) / 100.0;
        EXPECT_NEAR(ratio, factor, factor * k_rating_tolerance) << static_cast<int>(grenade);
    }
}

// -- nominalShotImpulse -------------------------------------------------------------------

TEST(NominalShotImpulseTest, NominalShotDamageIsTheBlastOrTheNominalDirectHit) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const t = static_cast<weapon::WeaponType>(i);
        if (weapon::describe(t).firing.pellets == 0) continue;
        if (yieldPropertiesForWeapon(t).has_explosion) {
            EXPECT_DOUBLE_EQ(nominalShotDamage(t), blastCentreHitpoints(t)) << i;
        } else {
            EXPECT_DOUBLE_EQ(nominalShotDamage(t), nominalDirectHitDemand(t)) << i;
        }
    }
}

TEST(NominalShotImpulseTest, ExplodingRowIsItsPeakImpulseAndDirectRowItsNominalDirectHitPush) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const t = static_cast<weapon::WeaponType>(i);
        if (weapon::describe(t).firing.pellets == 0) continue;
        if (yieldPropertiesForWeapon(t).has_explosion) {
            weapon::Explosion const* const e = extension<weapon::Explosion>(t);
            if (e == nullptr) continue;
            EXPECT_TRUE(nominalShotImpulse(t) == e->peak_impulse) << i;
        } else {
            EXPECT_TRUE(nominalShotImpulse(t) == nominalDirectHitImpulse(t)) << i;
        }
    }
}

TEST(NominalShotImpulseTest, ZeroForRowsWithoutPellets) {
    EXPECT_TRUE(nominalShotImpulse(weapon::WeaponType::k_sword) == 0.0 * kg * m / s);
    EXPECT_TRUE(nominalShotImpulse(weapon::WeaponType::k_none) == 0.0 * kg * m / s);
}

// Plan test contract: an impulse-payload arm throwable pushes twice as hard as the explosive one of
// the same chassis.
TEST(NominalShotImpulseTest, ImpulseArmRowIsTwiceTheExplosiveRowOfTheSameChassis) {
    int pairs = 0;
    for (weapon::ImpactBehavior const b :
         {weapon::ImpactBehavior::k_impact, weapon::ImpactBehavior::k_bouncy,
          weapon::ImpactBehavior::k_sticky}) {
        weapon::WeaponType const ex = weapon::armThrowWeapon(b, weapon::PayloadType::k_explosive);
        weapon::WeaponType const im = weapon::armThrowWeapon(b, weapon::PayloadType::k_impulse);
        if (ex == weapon::WeaponType::k_none || im == weapon::WeaponType::k_none) continue;
        ++pairs;
        EXPECT_TRUE(nominalShotImpulse(ex) > 0.0 * kg * m / s);
        EXPECT_TRUE(nominalShotImpulse(im) == 2.0 * nominalShotImpulse(ex)) << static_cast<int>(b);
    }
    EXPECT_GT(pairs, 0);
}

TEST(WristCrossbowRatingTest, BothAreExemptFromTheRating) {
    EXPECT_FALSE(ratingApplies(weapon::WeaponType::k_wrist_crossbow));
    EXPECT_FALSE(ratingApplies(weapon::WeaponType::k_wrist_crossbow_ex));
}

TEST(WristCrossbowRatingTest, ThePlainBoltTheRateOfFireAndTheBlastFollowTheSmallImpaler) {
    weapon::WeaponType const small = weapon::WeaponType::k_impaler_s;
    EXPECT_LE(nominalShotDamage(weapon::WeaponType::k_wrist_crossbow), nominalShotDamage(small));
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_wrist_crossbow, weapon::WeaponType::k_wrist_crossbow_ex}) {
        EXPECT_GT(2 * magazineReload(w), weapon::describe(small).cooldown + magazineReload(small))
            << weapon::name(w);
    }
    EXPECT_EQ(extension<weapon::Explosion>(weapon::WeaponType::k_wrist_crossbow_ex)->radius,
              extension<weapon::Explosion>(weapon::WeaponType::k_impaler_ex_s)->radius);
}

// --- The pistol: an automatic side arm on the light chaingun's bullet and rate. ---

TEST(PistolRowTest, IsAutomaticOnTheChaingunSBulletYieldAndCooldown) {
    weapon::WeaponDescription const& pistol = weapon::describe(weapon::WeaponType::k_pistol);
    weapon::WeaponDescription const& chaingun = weapon::describe(weapon::WeaponType::k_chaingun_s);
    EXPECT_TRUE(pistol.firing.automatic);
    EXPECT_EQ(pistol.projectile, weapon::ProjectileType::k_bullet_light);
    EXPECT_EQ(pistol.firing.hit_yield, chaingun.firing.hit_yield);
    EXPECT_EQ(pistol.cooldown, chaingun.cooldown);
}

TEST(PistolRowTest, ReloadsFasterThanItEmptiesItsMagazine) {
    weapon::WeaponType const t = weapon::WeaponType::k_pistol;
    ASSERT_GT(magazineRounds(t), 0);
    EXPECT_GT(magazineReload(t), 0 * ns);
    EXPECT_LT(magazineReload(t), weapon::describe(t).cooldown * magazineRounds(t));
}

// --- the revolver row, against the pistol's ---

TEST(RevolverRowTest, IsASemiAutomaticSideArmOnTheHeavyBullet) {
    weapon::WeaponDescription const& revolver = weapon::describe(weapon::WeaponType::k_revolver);
    weapon::WeaponDescription const& pistol = weapon::describe(weapon::WeaponType::k_pistol);
    EXPECT_EQ(revolver.type, weapon::WeaponType::k_revolver);
    EXPECT_EQ(revolver.category, weapon::WeaponCategoryType::k_side_arm);
    EXPECT_FALSE(revolver.firing.automatic);
    EXPECT_EQ(revolver.projectile, weapon::ProjectileType::k_bullet_heavy);
    EXPECT_EQ(revolver.launch_speed, pistol.launch_speed);
    EXPECT_EQ(revolver.lifetime, pistol.lifetime);
}

TEST(RevolverRowTest, HitsHarderAndFiresSlowerThanThePistol) {
    weapon::WeaponDescription const& revolver = weapon::describe(weapon::WeaponType::k_revolver);
    weapon::WeaponDescription const& pistol = weapon::describe(weapon::WeaponType::k_pistol);
    EXPECT_GT(revolver.firing.hit_yield, pistol.firing.hit_yield);
    EXPECT_GT(revolver.cooldown, pistol.cooldown);
}

TEST(RevolverRowTest, CarriesASmallerMagazineThanThePistolWithAReload) {
    EXPECT_GT(magazineRounds(weapon::WeaponType::k_revolver), 0);
    EXPECT_LT(magazineRounds(weapon::WeaponType::k_revolver),
              magazineRounds(weapon::WeaponType::k_pistol));
    EXPECT_GT(magazineReload(weapon::WeaponType::k_revolver), 0 * ns);
}

TEST(RevolverRowTest, IsNotRated) { EXPECT_FALSE(ratingApplies(weapon::WeaponType::k_revolver)); }

// --- magazineSidearmOnTarget ---

TEST(MagazineSidearmOnTargetTest, ThePistolIsOnTarget) {
    EXPECT_TRUE(magazineSidearmOnTarget(weapon::WeaponType::k_pistol));
}

TEST(MagazineSidearmOnTargetTest, TheRevolverIsOnTarget) {
    EXPECT_TRUE(magazineSidearmOnTarget(weapon::WeaponType::k_revolver));
}

TEST(MagazineSidearmOnTargetTest, RowsWithoutADamageRateAreOffTarget) {
    for (weapon::WeaponType const t : {weapon::WeaponType::k_none, weapon::WeaponType::k_sword}) {
        ASSERT_EQ(nominalDps(t), 0.0) << "test setup: " << weapon::name(t);
        EXPECT_FALSE(magazineSidearmOnTarget(t)) << weapon::name(t);
    }
}

TEST(MagazineSidearmOnTargetTest, EveryRowFollowsTheDocumentedBand) {
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        double const deviation = nominalDps(row.type) / k_magazine_sidearm_target_dps - 1.0;
        bool const expected = std::abs(deviation) <= k_magazine_sidearm_dps_tolerance;
        EXPECT_EQ(magazineSidearmOnTarget(row.type), expected) << weapon::name(row.type);
    }
}

}  // namespace
}  // namespace unbound
