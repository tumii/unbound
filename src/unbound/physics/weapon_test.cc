#include "src/unbound/physics/weapon.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string_view>
#include <unordered_set>

#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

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
    EXPECT_EQ(damagePercent(none.type), 0);
}

TEST(WeaponTableTest, EveryRowButNoneAndTheTwoMeleeSlotWeaponsHasAtLeastOnePellet) {
    for (weapon::WeaponDescription const& spec : weapon::k_weapons) {
        if (spec.type == weapon::WeaponType::k_none || spec.type == weapon::WeaponType::k_melee ||
            spec.type == weapon::WeaponType::k_shock_lance ||
            spec.type == weapon::WeaponType::k_grapple ||
            spec.type == weapon::WeaponType::k_protector ||
            spec.behavior == weapon::ImpactBehavior::k_placed) {
            continue;
        }
        EXPECT_GE(spec.firing.pellets, 1) << spec.display_name;
    }
}

// PLAN-melee-slot: pellets == 0 is the documented marker (weapon::WeaponDescription's own doc
// comment) that this row never spawns a projectile at all -- resolveMeleeHits
// and melee_table.hpp own the melee slot's actual effect instead.
TEST(WeaponTableTest, MeleeRowHasZeroPelletsMarkingItAsNonSpawning) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_melee).firing.pellets, 0);
}

TEST(WeaponTableTest, ShotgunFiresSixPellets) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shotgun).firing.pellets, 6);
}

TEST(WeaponTableTest, DiscLauncherSizesShareKindAndCooldownWithStrictlyIncreasingDamage) {
    weapon::WeaponDescription const& s = weapon::describe(weapon::WeaponType::k_disc_launcher_s);
    weapon::WeaponDescription const& m = weapon::describe(weapon::WeaponType::k_disc_launcher_m);
    weapon::WeaponDescription const& l = weapon::describe(weapon::WeaponType::k_disc_launcher_l);
    EXPECT_EQ(weapon::projectile(s.type), weapon::projectile(m.type));
    EXPECT_EQ(weapon::projectile(m.type), weapon::projectile(l.type));
    EXPECT_EQ(s.cooldown, m.cooldown);
    EXPECT_EQ(m.cooldown, l.cooldown);
    EXPECT_LT(damagePercent(s.type), damagePercent(m.type));
    EXPECT_LT(damagePercent(m.type), damagePercent(l.type));
}

// PLAN-shuriken-launcher: unlike the disc launcher (which scales damage_percent per size), the
// shuriken family keeps damage_percent uniform and scales its size ladder through flat_hit_damage
// instead (weapon::WeaponDescription's own doc comment on the shuriken rows) -- same kind and
// cooldown across s/m/l.
TEST(WeaponTableTest,
     ShurikenLauncherSizesShareKindCooldownAndDamagePercentWithStrictlyIncreasingFlatHitDamage) {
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
    EXPECT_EQ(damagePercent(s.type), damagePercent(m.type));
    EXPECT_EQ(damagePercent(m.type), damagePercent(l.type));
    EXPECT_LT(s.firing.flat_hit_damage, m.firing.flat_hit_damage);
    EXPECT_LT(m.firing.flat_hit_damage, l.firing.flat_hit_damage);
}

// The rating rule (physics/weapon_rating.hpp) reads this classification for every shuriken row.
TEST(WeaponTableTest, ShurikenLauncherRowsAreClassifiedDirectImpact) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shuriken_launcher_s).firing.profile,
              weapon::DamageProfile::k_direct_impact);
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shuriken_launcher_m).firing.profile,
              weapon::DamageProfile::k_direct_impact);
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shuriken_launcher_l).firing.profile,
              weapon::DamageProfile::k_direct_impact);
}

// PLAN-impaler: the impaler and ex-tip impaler families share the crossbow's magazine/burst shape
// -- same cooldown (the burst interval) across s/m/l/ex, magazine strictly increasing 2/4/6, and
// magazine_reload strictly increasing with size, per family.
TEST(WeaponTableTest, ImpalerSizesShareCooldownWithStrictlyIncreasingMagazineAndReload) {
    std::array<weapon::WeaponType, 3> const impaler = {weapon::WeaponType::k_impaler_s,
                                                       weapon::WeaponType::k_impaler_m,
                                                       weapon::WeaponType::k_impaler_l};
    std::array<weapon::WeaponType, 3> const impaler_ex = {weapon::WeaponType::k_impaler_ex_s,
                                                          weapon::WeaponType::k_impaler_ex_m,
                                                          weapon::WeaponType::k_impaler_ex_l};
    for (std::array<weapon::WeaponType, 3> const& family : {impaler, impaler_ex}) {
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
         {weapon::WeaponType::k_impaler_ex_s, weapon::WeaponType::k_impaler_ex_m,
          weapon::WeaponType::k_impaler_ex_l}) {
        EXPECT_EQ(weapon::projectile(t), weapon::ProjectileType::k_bolt) << static_cast<int>(t);
        EXPECT_EQ(weapon::describe(t).firing.profile, weapon::DamageProfile::k_explosive)
            << static_cast<int>(t);
    }
}

// The design's own decision: automatic true, so holding fire empties the magazine at the burst
// interval (CSV "fast burst").
TEST(WeaponTableTest, EveryImpalerRowIsAutomatic) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
          weapon::WeaponType::k_impaler_l, weapon::WeaponType::k_impaler_ex_s,
          weapon::WeaponType::k_impaler_ex_m, weapon::WeaponType::k_impaler_ex_l}) {
        EXPECT_TRUE(weapon::describe(t).firing.automatic) << static_cast<int>(t);
    }
}

// hasMagazine (physics/weapon_table.hpp): true for exactly the six impaler rows plus the pistol
// (PLAN-night4-weapon-pips-pistol-magazine), false for every other row (including k_none).
TEST(HasMagazineTest, TrueOnlyForTheSixImpalerRowsAndThePistol) {
    std::array<weapon::WeaponType, 7> const magazine_weapons = {
        weapon::WeaponType::k_pistol,       weapon::WeaponType::k_impaler_s,
        weapon::WeaponType::k_impaler_m,    weapon::WeaponType::k_impaler_l,
        weapon::WeaponType::k_impaler_ex_s, weapon::WeaponType::k_impaler_ex_m,
        weapon::WeaponType::k_impaler_ex_l};
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const t = static_cast<weapon::WeaponType>(i);
        bool const expect_magazine = std::find(magazine_weapons.begin(), magazine_weapons.end(),
                                               t) != magazine_weapons.end();
        EXPECT_EQ(hasMagazine(t), expect_magazine) << "weapon index " << i;
        EXPECT_EQ(hasMagazine(t), magazineRounds(t) > 0) << "weapon index " << i;
    }
}

TEST(WeaponTableTest, ChainGunSizesShareDamageWithStrictlyDecreasingCooldown) {
    weapon::WeaponDescription const& s = weapon::describe(weapon::WeaponType::k_chaingun_s);
    weapon::WeaponDescription const& m = weapon::describe(weapon::WeaponType::k_chaingun_m);
    weapon::WeaponDescription const& l = weapon::describe(weapon::WeaponType::k_chaingun_l);
    EXPECT_EQ(damagePercent(s.type), damagePercent(m.type));
    EXPECT_EQ(damagePercent(m.type), damagePercent(l.type));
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

// --- The arm (PLAN-arm-weapon): a weapon::WeaponType that is never in a slot -- melee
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

TEST(ProjectileKindForTest, GrenadeArmItemBecomesAGrenadeProjectile) {
    EXPECT_EQ(projectileKindFor(ArmItem::k_grenade), weapon::ProjectileType::k_grenade);
}

// PLAN-flag: k_flag's row is documented as unread (stepWorld's throw loop branches on k_flag
// before ever calling this), but the table entry itself must still answer -- k_grenade, like
// every other never-reached row.
TEST(ProjectileKindForTest, FlagArmItemAnswersGrenadeThoughItIsNeverActuallyReached) {
    EXPECT_EQ(projectileKindFor(ArmItem::k_flag), weapon::ProjectileType::k_grenade);
}

// --- armItemName: the HUD's name for what the arm currently holds -- kept
// apart from weapon::displayName(an arm throwable) ("Arm"), which names the throw
// mechanism itself, not the item (see armItemName's own doc comment). ---

TEST(ArmItemNameTest, DiffersFromTheArmWeaponsOwnCatalogueName) {
    EXPECT_NE(armItemName(ArmItem::k_grenade), weapon::displayName(weapon::k_default_arm_throw));
}

TEST(ArmItemNameTest, IsNeverEmpty) { EXPECT_FALSE(armItemName(ArmItem::k_grenade).empty()); }

// PLAN-flag: the HUD arm row reads "Flag" with one full pip while carrying (armCapacity(_,
// k_flag) == 1 makes that "one full pip").
TEST(ArmItemNameTest, FlagIsNamedFlag) { EXPECT_EQ(armItemName(ArmItem::k_flag), "Flag"); }

// --- PLAN-arm-alternatives: armSpinupNs/armFireCooldownNs/armUsesThrowKey/armCapacity/
// armReloadNs, across all four ArmItem values. ---

TEST(ArmSpinupNsTest, GrenadeAndProtectorSpinUpTheSharedArmSpinup) {
    EXPECT_EQ(armSpinupNs(ArmItem::k_grenade), k_arm_spinup_ns);
    EXPECT_EQ(armSpinupNs(ArmItem::k_protector_turret), k_arm_spinup_ns);
}

TEST(ArmSpinupNsTest, GrappleAndWeaponHaveNoSpinup) {
    EXPECT_EQ(armSpinupNs(ArmItem::k_grapple), 0 * ns);
    EXPECT_EQ(armSpinupNs(ArmItem::k_weapon), 0 * ns);
}

TEST(ArmFireCooldownNsTest, GrenadeAndProtectorShareTheArmThrowsOwnFireCooldown) {
    NanosecondI64 const throw_cooldown = weapon::describe(weapon::k_default_arm_throw).cooldown;
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_grenade), throw_cooldown);
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_protector_turret), throw_cooldown);
}

TEST(ArmFireCooldownNsTest, GrappleUsesItsOwnDedicatedFireCooldown) {
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_grapple), k_grapple_fire_cooldown_ns);
    // Distinct from the grenade/protector throw cooldown -- a real per-item value, not an alias.
    EXPECT_NE(armFireCooldownNs(ArmItem::k_grapple),
              weapon::describe(weapon::k_default_arm_throw).cooldown);
}

TEST(ArmFireCooldownNsTest, WeaponIsZero) {
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_weapon), 0 * ns);
}

TEST(ArmUsesThrowKeyTest, FalseOnlyForWeaponTrueForEveryOtherItem) {
    EXPECT_FALSE(armUsesThrowKey(ArmItem::k_weapon));
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_grenade));
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_protector_turret));
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_grapple));
}

TEST(ArmCapacityTest, WeaponAndGrappleShareTheGrenadePouchSizeLadder) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        EXPECT_EQ(armCapacity(suit, ArmItem::k_weapon), grenadeCountForSuit(suit))
            << static_cast<int>(suit);
        EXPECT_EQ(armCapacity(suit, ArmItem::k_grapple), grenadeCountForSuit(suit))
            << static_cast<int>(suit);
    }
}

TEST(ArmReloadNsTest, WeaponAndGrappleShareTheirOwnDedicatedThirtySecondReload) {
    EXPECT_EQ(armReloadNs(ArmItem::k_weapon), k_railgun_reload_ns);
    EXPECT_EQ(armReloadNs(ArmItem::k_grapple), k_grapple_reload_ns);
    // Distinct from the grenade's own (much shorter) reload -- a real per-item value.
    EXPECT_NE(armReloadNs(ArmItem::k_weapon), armReloadNs(ArmItem::k_grenade));
}

// --- PLAN-flag: the flag's own six-table row (armCapacity/armReloadNs/armSpinupNs/
// armFireCooldownNs/armPlaces/armCarriesMines/armUsesThrowKey), per the plan's Design section. ---

TEST(ArmCapacityTest, FlagCapacityIsExactlyOneOnEverySuit) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        EXPECT_EQ(armCapacity(suit, ArmItem::k_flag), 1) << static_cast<int>(suit);
    }
}

TEST(ArmSpinupNsTest, FlagSharesTheGrenadeAndProtectorsSpinup) {
    EXPECT_EQ(armSpinupNs(ArmItem::k_flag), k_arm_spinup_ns);
}

TEST(ArmFireCooldownNsTest, FlagSharesTheArmThrowsOwnFireCooldownLikeGrenadeAndProtector) {
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_flag),
              weapon::describe(weapon::k_default_arm_throw).cooldown);
}

TEST(ArmUsesThrowKeyTest, FlagUsesTheThrowKeyLikeEveryNonWeaponItem) {
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_flag));
}

TEST(ArmPlacesTest, FlagNeverPlacesRegardlessOfTheCarriedGrenadeChassis) {
    for (weapon::ImpactBehavior const chassis :
         {weapon::ImpactBehavior::k_impact, weapon::ImpactBehavior::k_bouncy,
          weapon::ImpactBehavior::k_sticky, weapon::ImpactBehavior::k_hover,
          weapon::ImpactBehavior::k_placed}) {
        EXPECT_FALSE(
            armPlaces(ArmItem::k_flag, GrenadeSpec{chassis, weapon::PayloadType::k_explosive}))
            << static_cast<int>(chassis);
    }
}

TEST(ArmCarriesMinesTest, FlagNeverCarriesMinesRegardlessOfTheCarriedGrenadeChassis) {
    EXPECT_FALSE(armCarriesMines(ArmItem::k_flag, GrenadeSpec{weapon::ImpactBehavior::k_hover,
                                                              weapon::PayloadType::k_explosive}));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_flag, GrenadeSpec{weapon::ImpactBehavior::k_placed,
                                                              weapon::PayloadType::k_explosive}));
}

// --- armCarriesMines (PLAN-protector-arm-mines-findings finding 4): true exactly for a grenade
// arm item whose chassis is k_mine or k_ground_mine -- the pouch items that outlive their own
// throw as DeployableKind::k_mine deployables. ---

TEST(ArmCarriesMinesTest, TrueForAGrenadeItemWithMineOrGroundMineChassisOnly) {
    EXPECT_TRUE(armCarriesMines(ArmItem::k_grenade, GrenadeSpec{weapon::ImpactBehavior::k_hover,
                                                                weapon::PayloadType::k_explosive}));
    EXPECT_TRUE(armCarriesMines(ArmItem::k_grenade, GrenadeSpec{weapon::ImpactBehavior::k_placed,
                                                                weapon::PayloadType::k_explosive}));
}

TEST(ArmCarriesMinesTest, FalseForAGrenadeItemWithEveryOtherChassis) {
    for (weapon::ImpactBehavior const chassis :
         {weapon::ImpactBehavior::k_impact, weapon::ImpactBehavior::k_bouncy,
          weapon::ImpactBehavior::k_sticky}) {
        EXPECT_FALSE(armCarriesMines(ArmItem::k_grenade,
                                     GrenadeSpec{chassis, weapon::PayloadType::k_explosive}))
            << static_cast<int>(chassis);
    }
}

TEST(ArmCarriesMinesTest, FalseForEveryNonGrenadeItemEvenWithAMineChassis) {
    GrenadeSpec const mine_spec{weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive};
    EXPECT_FALSE(armCarriesMines(ArmItem::k_protector_turret, mine_spec));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_weapon, mine_spec));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_grapple, mine_spec));
}

// The payload never matters, only the chassis.
TEST(ArmCarriesMinesTest, PayloadDoesNotAffectTheResult) {
    EXPECT_TRUE(armCarriesMines(ArmItem::k_grenade, GrenadeSpec{weapon::ImpactBehavior::k_hover,
                                                                weapon::PayloadType::k_impulse}));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_grenade, GrenadeSpec{weapon::ImpactBehavior::k_bouncy,
                                                                 weapon::PayloadType::k_impulse}));
}

}  // namespace
}  // namespace unbound
