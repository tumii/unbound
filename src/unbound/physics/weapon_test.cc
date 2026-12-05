/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/weapon.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string_view>
#include <unordered_set>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"

namespace unbound {
namespace {

// --- weapon::describe/weapon::k_weapons: the one catalogue every lookup (and, later,
// the loadout screen) reads. ---

TEST(WeaponTableTest, RowCountMatchesEnumCount) {
    EXPECT_EQ(weapon::k_weapons.size(), toUnderlying(weapon::WeaponType::k_count));
}

TEST(WeaponTableTest, EveryRowTypeMatchesItsOwnIndex) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const t = static_cast<weapon::WeaponType>(i);
        EXPECT_EQ(weapon::describe(t).type, t);
    }
}

// The table follows unbound/common's weapon::WeaponType order: k_none first, every row at its own
// index.
TEST(WeaponTableTest, KNoneIsTheFirstEnumeratorAndEveryRowSitsAtItsOwnIndex) {
    EXPECT_EQ(static_cast<std::size_t>(weapon::WeaponType::k_none), 0u);
    for (std::size_t i = 0; i < weapon::k_weapons.size(); ++i) {
        EXPECT_EQ(static_cast<std::size_t>(weapon::k_weapons[i].type), i);
    }
}

TEST(WeaponTableTest, EveryNameIsUnique) {
    std::unordered_set<std::string_view> names;
    for (weapon::WeaponDescription const& spec : weapon::k_weapons) names.insert(spec.display_name);
    EXPECT_EQ(names.size(), weapon::k_weapons.size());
}
// --- weapon::name/weapon::weaponFromName: the loadouts config domain's
// on-disk representation of a weapon::WeaponType (lowercase snake_case, as opposed
// to weapon::describe(t).display_name's capitalized display text). ---

TEST(WeaponTableTest, WeaponConfigTokenIsExhaustiveLowercaseAndDistinct) {
    std::unordered_set<std::string_view> tokens;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const t = static_cast<weapon::WeaponType>(i);
        std::string_view const token = weapon::name(t);
        EXPECT_FALSE(token.empty()) << "index " << i;
        for (char c : token) {
            EXPECT_TRUE((c >= 'a' && c <= 'z') || c == '_')
                << "token '" << token << "' (index " << i << ") has a non-lowercase-snake char";
        }
        tokens.insert(token);
    }
    EXPECT_EQ(tokens.size(), toUnderlying(weapon::WeaponType::k_count))
        << "every weapon::WeaponType must get its own token";
}

TEST(WeaponTableTest, WeaponConfigTokenOfNoneIsNone) {
    EXPECT_EQ(weapon::name(weapon::WeaponType::k_none), "none");
}

TEST(WeaponTableTest, WeaponConfigTokenRoundTripsThroughWeaponFromConfigToken) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const t = static_cast<weapon::WeaponType>(i);
        EXPECT_EQ(weapon::weaponFromName(weapon::name(t)).value_or(weapon::WeaponType::k_none), t)
            << "index " << i;
    }
}

TEST(WeaponTableTest, WeaponFromConfigTokenRejectsAnUnknownTokenAsNone) {
    EXPECT_EQ(weapon::weaponFromName("frobnicator").value_or(weapon::WeaponType::k_none),
              weapon::WeaponType::k_none);
}

TEST(WeaponTableTest, NonePellersAndDamageAreZero) {
    weapon::WeaponDescription const& none = weapon::describe(weapon::WeaponType::k_none);
    EXPECT_EQ(none.firing.pellets, 0);
    EXPECT_EQ(none.firing.hit_yield, 0.0);
}

TEST(WeaponTableTest, EveryRowButNoneAndTheMeleeSlotWeaponsHasAtLeastOnePellet) {
    for (weapon::WeaponDescription const& spec : weapon::k_weapons) {
        if (spec.type == weapon::WeaponType::k_none || spec.type == weapon::WeaponType::k_sword ||
            spec.type == weapon::WeaponType::k_shock_baton ||
            spec.type == weapon::WeaponType::k_speed_lance ||
            spec.type == weapon::WeaponType::k_buckler ||
            spec.type == weapon::WeaponType::k_grapple ||
            spec.type == weapon::WeaponType::k_protector ||
            spec.type == weapon::WeaponType::k_flag_throw ||
            spec.behavior == weapon::ImpactBehavior::k_placed) {
            continue;
        }
        EXPECT_GE(spec.firing.pellets, 1) << spec.display_name;
    }
}

// Pellets == 0 is the documented marker (weapon::WeaponDescription's own doc
// comment) that this row never spawns a projectile at all -- resolveMeleeHits
// and melee_table.hpp own the melee slot's actual effect instead.
TEST(WeaponTableTest, MeleeRowHasZeroPelletsMarkingItAsNonSpawning) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_sword).firing.pellets, 0);
}

TEST(WeaponTableTest, ShotgunFiresOnePelletPerPatternRow) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shotgun).firing.pellets,
              k_shotgun_pattern.size());
}

TEST(WeaponTableTest, DiscLauncherSizesShareKindAndCooldownWithStrictlyIncreasingDamage) {
    weapon::WeaponDescription const& s = weapon::describe(weapon::WeaponType::k_disc_launcher_s);
    weapon::WeaponDescription const& m = weapon::describe(weapon::WeaponType::k_disc_launcher_m);
    weapon::WeaponDescription const& l = weapon::describe(weapon::WeaponType::k_disc_launcher_l);
    EXPECT_EQ(weapon::projectile(s.type), weapon::projectile(m.type));
    EXPECT_EQ(weapon::projectile(m.type), weapon::projectile(l.type));
    EXPECT_EQ(s.cooldown, m.cooldown);
    EXPECT_EQ(m.cooldown, l.cooldown);
    EXPECT_LT(blastCentreHitpoints(s.type), blastCentreHitpoints(m.type));
    EXPECT_LT(blastCentreHitpoints(m.type), blastCentreHitpoints(l.type));
}

// The shuriken family scales its size ladder through hit_yield
// (weapon::WeaponDescription's own doc comment on the shuriken rows) -- same kind and cooldown
// across s/m/l.
TEST(WeaponTableTest, ShurikenLauncherSizesShareKindAndCooldownWithStrictlyIncreasingHitYield) {
    weapon::WeaponDescription const& s =
        weapon::describe(weapon::WeaponType::k_shuriken_launcher_s);
    weapon::WeaponDescription const& m =
        weapon::describe(weapon::WeaponType::k_shuriken_launcher_m);
    weapon::WeaponDescription const& l =
        weapon::describe(weapon::WeaponType::k_shuriken_launcher_l);
    EXPECT_EQ(weapon::projectile(s.type), weapon::projectile(m.type));
    EXPECT_EQ(weapon::projectile(m.type), weapon::projectile(l.type));
    EXPECT_EQ(s.cooldown, m.cooldown);
    EXPECT_EQ(m.cooldown, l.cooldown);
    EXPECT_LT(s.firing.hit_yield, m.firing.hit_yield);
    EXPECT_LT(m.firing.hit_yield, l.firing.hit_yield);
}

// The rating rule (unbound/game/weapon_rating.hpp) reads this classification for every shuriken
// row.
TEST(WeaponTableTest, ShurikenLauncherRowsAreClassifiedDirectImpact) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shuriken_launcher_s).firing.profile,
              weapon::DamageProfile::k_direct_impact);
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shuriken_launcher_m).firing.profile,
              weapon::DamageProfile::k_direct_impact);
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shuriken_launcher_l).firing.profile,
              weapon::DamageProfile::k_direct_impact);
}

// The impaler and imploder families share the crossbow's magazine/burst shape
// -- same cooldown (the burst interval) across s/m/l/ex, magazine strictly increasing 2/4/6, and
// magazine_reload strictly increasing with size, per family.
TEST(WeaponTableTest, ImpalerSizesShareCooldownWithStrictlyIncreasingMagazineAndReload) {
    std::array<weapon::WeaponType, 3> const impaler = {weapon::WeaponType::k_impaler_s,
                                                       weapon::WeaponType::k_impaler_m,
                                                       weapon::WeaponType::k_impaler_l};
    std::array<weapon::WeaponType, 3> const imploder = {weapon::WeaponType::k_imploder_s,
                                                        weapon::WeaponType::k_imploder_m,
                                                        weapon::WeaponType::k_imploder_l};
    for (std::array<weapon::WeaponType, 3> const& family : {impaler, imploder}) {
        weapon::WeaponDescription const& s = weapon::describe(family[0]);
        weapon::WeaponDescription const& m = weapon::describe(family[1]);
        weapon::WeaponDescription const& l = weapon::describe(family[2]);
        EXPECT_EQ(s.cooldown, m.cooldown);
        EXPECT_EQ(m.cooldown, l.cooldown);
        EXPECT_LT(magazineRounds(s.type), magazineRounds(m.type));
        EXPECT_LT(magazineRounds(m.type), magazineRounds(l.type));
        EXPECT_LT(magazineReload(s.type), magazineReload(m.type));
        EXPECT_LT(magazineReload(m.type), magazineReload(l.type));
    }
}

// The two families fire the documented distinct kinds (direct-hit bolt vs. exploding bolt) and
// carry the profile the rating rule reads.
TEST(WeaponTableTest, ImpalerFiresBoltDirectImpactExTipFiresBoltExExplosive) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
          weapon::WeaponType::k_impaler_l}) {
        EXPECT_EQ(weapon::projectile(t), weapon::ProjectileType::k_bolt) << static_cast<int>(t);
        EXPECT_EQ(weapon::describe(t).firing.profile, weapon::DamageProfile::k_direct_impact)
            << static_cast<int>(t);
    }
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_imploder_s, weapon::WeaponType::k_imploder_m,
          weapon::WeaponType::k_imploder_l}) {
        EXPECT_EQ(weapon::projectile(t), weapon::ProjectileType::k_bolt) << static_cast<int>(t);
        EXPECT_EQ(weapon::describe(t).firing.profile, weapon::DamageProfile::k_explosive)
            << static_cast<int>(t);
    }
}

// Automatic is true, so holding fire empties the magazine at the burst interval.
TEST(WeaponTableTest, EveryImpalerRowIsAutomatic) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
          weapon::WeaponType::k_impaler_l, weapon::WeaponType::k_imploder_s,
          weapon::WeaponType::k_imploder_m, weapon::WeaponType::k_imploder_l}) {
        EXPECT_TRUE(weapon::describe(t).firing.automatic) << static_cast<int>(t);
    }
}

// hasMagazine (unbound/common/weapon/weapon_table.hpp): true for exactly the six impaler rows, the
// impaler XS, the pistol and the revolver, false for every other row (including k_none).
TEST(HasMagazineTest, TrueOnlyForTheCrossbowRowsAndTheSidearmMagazines) {
    std::array<weapon::WeaponType, 10> const magazine_weapons = {
        weapon::WeaponType::k_impaler_xs, weapon::WeaponType::k_imploder_xs,
        weapon::WeaponType::k_pistol,     weapon::WeaponType::k_revolver,
        weapon::WeaponType::k_impaler_s,  weapon::WeaponType::k_impaler_m,
        weapon::WeaponType::k_impaler_l,  weapon::WeaponType::k_imploder_s,
        weapon::WeaponType::k_imploder_m, weapon::WeaponType::k_imploder_l};
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const t = static_cast<weapon::WeaponType>(i);
        bool const expect_magazine = std::find(magazine_weapons.begin(), magazine_weapons.end(),
                                               t) != magazine_weapons.end();
        EXPECT_EQ(hasMagazine(t), expect_magazine) << "weapon index " << i;
        EXPECT_EQ(hasMagazine(t), magazineRounds(t) > 0) << "weapon index " << i;
    }
}

TEST(WeaponTableTest, ChainGunSizesHaveStrictlyDecreasingCooldown) {
    weapon::WeaponDescription const& s = weapon::describe(weapon::WeaponType::k_chaingun_s);
    weapon::WeaponDescription const& m = weapon::describe(weapon::WeaponType::k_chaingun_m);
    weapon::WeaponDescription const& l = weapon::describe(weapon::WeaponType::k_chaingun_l);
    EXPECT_GT(s.cooldown, m.cooldown);
    EXPECT_GT(m.cooldown, l.cooldown);
}

// --- weapon::displayName/category/projectile/
// firingPropertiesForWeapon: one-line table reads, callers unchanged. ---

TEST(WeaponLookupTest, NameSlotKindAndFiringPropertiesReadTheTable) {
    EXPECT_EQ(weapon::displayName(weapon::WeaponType::k_mortar),
              weapon::describe(weapon::WeaponType::k_mortar).display_name);
    EXPECT_EQ(weapon::category(weapon::WeaponType::k_mortar), weapon::WeaponCategoryType::k_large);
    EXPECT_EQ(weapon::projectile(weapon::WeaponType::k_mortar),
              weapon::ProjectileType::k_mortar_shell);
    WeaponFiringProperties const firing = firingPropertiesForWeapon(weapon::WeaponType::k_mortar);
    EXPECT_EQ(firing.fire_cooldown, weapon::describe(weapon::WeaponType::k_mortar).cooldown);
    EXPECT_DOUBLE_EQ(firing.launch_speed_mm_per_second,
                     launchSpeedMmPerSecond(weapon::WeaponType::k_mortar));
}

// --- The arm: a weapon::WeaponType that is never in a slot -- melee
// category (every suit satisfies it) so it needs no slot of its own, throws a
// grenade. Its cooldown/launch-speed are hand-tuned invented numbers and
// deliberately not pinned here, unlike the size-variant rows above. ---

TEST(ArmThrowTest, IdentifiesAsTheArmWeaponTypeAndFiresGrenades) {
    weapon::WeaponDescription const& arm = weapon::describe(weapon::k_default_arm_throw);
    EXPECT_EQ(arm.category, weapon::WeaponCategoryType::k_arm);
    EXPECT_EQ(weapon::projectile(arm.type), weapon::ProjectileType::k_grenade);
    EXPECT_GT(arm.cooldown, 0 * ns);
}

// Backlog: "less force" than the grenade launcher -- a relation on the two
// weapons' own rows, not either one's literal number.
TEST(ArmThrowTest, LaunchSpeedIsSlowerThanTheGrenadeLauncherSItSharesAProjectileWith) {
    EXPECT_LT(launchSpeedMmPerSecond(weapon::k_default_arm_throw),
              launchSpeedMmPerSecond(weapon::WeaponType::k_grenade_launcher_s));
}

}  // namespace
}  // namespace unbound
