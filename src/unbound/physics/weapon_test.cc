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

// --- weaponSpec/k_weapon_table: the one catalogue every lookup (and, later,
// the loadout screen) reads. ---

TEST(WeaponTableTest, RowCountMatchesEnumCount) {
    EXPECT_EQ(k_weapon_table.size(), k_weapon_type_count);
}

TEST(WeaponTableTest, EveryRowTypeMatchesItsOwnIndex) {
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const t = static_cast<WeaponType>(i);
        EXPECT_EQ(weaponSpec(t).type, t);
    }
}

TEST(WeaponTableTest, EveryNameIsUnique) {
    std::unordered_set<std::string_view> names;
    for (WeaponSpec const& spec : k_weapon_table) names.insert(spec.name);
    EXPECT_EQ(names.size(), k_weapon_table.size());
}

// --- weaponConfigToken/weaponFromConfigToken: the loadouts config domain's
// on-disk representation of a WeaponType (lowercase snake_case, as opposed
// to weaponSpec(t).name's capitalized display text). ---

TEST(WeaponTableTest, WeaponConfigTokenIsExhaustiveLowercaseAndDistinct) {
    std::unordered_set<std::string_view> tokens;
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const t = static_cast<WeaponType>(i);
        std::string_view const token = weaponConfigToken(t);
        EXPECT_FALSE(token.empty()) << "index " << i;
        for (char c : token) {
            EXPECT_TRUE((c >= 'a' && c <= 'z') || c == '_')
                << "token '" << token << "' (index " << i << ") has a non-lowercase-snake char";
        }
        tokens.insert(token);
    }
    EXPECT_EQ(tokens.size(), k_weapon_type_count) << "every WeaponType must get its own token";
}

TEST(WeaponTableTest, WeaponConfigTokenOfNoneIsNone) {
    EXPECT_EQ(weaponConfigToken(WeaponType::k_none), "none");
}

TEST(WeaponTableTest, WeaponConfigTokenRoundTripsThroughWeaponFromConfigToken) {
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const t = static_cast<WeaponType>(i);
        EXPECT_EQ(weaponFromConfigToken(weaponConfigToken(t)), t) << "index " << i;
    }
}

TEST(WeaponTableTest, WeaponFromConfigTokenRejectsAnUnknownTokenAsNone) {
    EXPECT_EQ(weaponFromConfigToken("frobnicator"), WeaponType::k_none);
}

TEST(WeaponTableTest, NonePellersAndDamageAreZero) {
    WeaponSpec const& none = weaponSpec(WeaponType::k_none);
    EXPECT_EQ(none.pellets, 0);
    EXPECT_EQ(none.damage_percent, 0);
}

TEST(WeaponTableTest, EveryRowButNoneAndMeleeHasAtLeastOnePellet) {
    for (WeaponSpec const& spec : k_weapon_table) {
        if (spec.type == WeaponType::k_none || spec.type == WeaponType::k_melee) continue;
        EXPECT_GE(spec.pellets, 1) << spec.name;
    }
}

// PLAN-melee-slot: pellets == 0 is the documented marker (WeaponSpec's own doc
// comment) that this row never spawns a projectile at all -- resolveMeleeHits
// and melee_table.hpp own the melee slot's actual effect instead.
TEST(WeaponTableTest, MeleeRowHasZeroPelletsMarkingItAsNonSpawning) {
    EXPECT_EQ(weaponSpec(WeaponType::k_melee).pellets, 0);
}

TEST(WeaponTableTest, ShotgunFiresSixPellets) {
    EXPECT_EQ(weaponSpec(WeaponType::k_shotgun).pellets, 6);
}

TEST(WeaponTableTest, DiscLauncherSizesShareKindAndCooldownWithStrictlyIncreasingDamage) {
    WeaponSpec const& s = weaponSpec(WeaponType::k_disc_launcher_s);
    WeaponSpec const& m = weaponSpec(WeaponType::k_disc_launcher_m);
    WeaponSpec const& l = weaponSpec(WeaponType::k_disc_launcher_l);
    EXPECT_EQ(s.kind, m.kind);
    EXPECT_EQ(m.kind, l.kind);
    EXPECT_EQ(s.fire_cooldown, m.fire_cooldown);
    EXPECT_EQ(m.fire_cooldown, l.fire_cooldown);
    EXPECT_LT(s.damage_percent, m.damage_percent);
    EXPECT_LT(m.damage_percent, l.damage_percent);
}

// PLAN-shuriken-launcher: unlike the disc launcher (which scales damage_percent per size), the
// shuriken family keeps damage_percent uniform and scales its size ladder through flat_hit_damage
// instead (WeaponSpec's own doc comment on the shuriken rows) -- same kind and cooldown across
// s/m/l.
TEST(WeaponTableTest,
     ShurikenLauncherSizesShareKindCooldownAndDamagePercentWithStrictlyIncreasingFlatHitDamage) {
    WeaponSpec const& s = weaponSpec(WeaponType::k_shuriken_launcher_s);
    WeaponSpec const& m = weaponSpec(WeaponType::k_shuriken_launcher_m);
    WeaponSpec const& l = weaponSpec(WeaponType::k_shuriken_launcher_l);
    EXPECT_EQ(s.kind, m.kind);
    EXPECT_EQ(m.kind, l.kind);
    EXPECT_EQ(s.fire_cooldown, m.fire_cooldown);
    EXPECT_EQ(m.fire_cooldown, l.fire_cooldown);
    EXPECT_EQ(s.damage_percent, m.damage_percent);
    EXPECT_EQ(m.damage_percent, l.damage_percent);
    EXPECT_LT(s.flat_hit_damage, m.flat_hit_damage);
    EXPECT_LT(m.flat_hit_damage, l.flat_hit_damage);
}

// The rating rule (physics/weapon_rating.hpp) reads this classification for every shuriken row.
TEST(WeaponTableTest, ShurikenLauncherRowsAreClassifiedDirectImpact) {
    EXPECT_EQ(weaponSpec(WeaponType::k_shuriken_launcher_s).profile,
              DamageProfile::k_direct_impact);
    EXPECT_EQ(weaponSpec(WeaponType::k_shuriken_launcher_m).profile,
              DamageProfile::k_direct_impact);
    EXPECT_EQ(weaponSpec(WeaponType::k_shuriken_launcher_l).profile,
              DamageProfile::k_direct_impact);
}

// PLAN-impaler: the impaler and ex-tip impaler families share the crossbow's magazine/burst shape
// -- same cooldown (the burst interval) across s/m/l/ex, magazine strictly increasing 2/4/6, and
// magazine_reload strictly increasing with size, per family.
TEST(WeaponTableTest, ImpalerSizesShareCooldownWithStrictlyIncreasingMagazineAndReload) {
    std::array<WeaponType, 3> const impaler = {WeaponType::k_impaler_s, WeaponType::k_impaler_m,
                                               WeaponType::k_impaler_l};
    std::array<WeaponType, 3> const impaler_ex = {
        WeaponType::k_impaler_ex_s, WeaponType::k_impaler_ex_m, WeaponType::k_impaler_ex_l};
    for (std::array<WeaponType, 3> const& family : {impaler, impaler_ex}) {
        WeaponSpec const& s = weaponSpec(family[0]);
        WeaponSpec const& m = weaponSpec(family[1]);
        WeaponSpec const& l = weaponSpec(family[2]);
        EXPECT_EQ(s.fire_cooldown, m.fire_cooldown);
        EXPECT_EQ(m.fire_cooldown, l.fire_cooldown);
        EXPECT_LT(s.magazine, m.magazine);
        EXPECT_LT(m.magazine, l.magazine);
        EXPECT_LT(s.magazine_reload, m.magazine_reload);
        EXPECT_LT(m.magazine_reload, l.magazine_reload);
    }
}

// The two families fire the documented distinct kinds (direct-hit bolt vs. exploding bolt) and
// carry the profile the rating rule reads.
TEST(WeaponTableTest, ImpalerFiresBoltDirectImpactExTipFiresBoltExExplosive) {
    for (WeaponType const t :
         {WeaponType::k_impaler_s, WeaponType::k_impaler_m, WeaponType::k_impaler_l}) {
        EXPECT_EQ(weaponSpec(t).kind, ProjectileKind::k_bolt) << static_cast<int>(t);
        EXPECT_EQ(weaponSpec(t).profile, DamageProfile::k_direct_impact) << static_cast<int>(t);
    }
    for (WeaponType const t :
         {WeaponType::k_impaler_ex_s, WeaponType::k_impaler_ex_m, WeaponType::k_impaler_ex_l}) {
        EXPECT_EQ(weaponSpec(t).kind, ProjectileKind::k_bolt_ex) << static_cast<int>(t);
        EXPECT_EQ(weaponSpec(t).profile, DamageProfile::k_explosive) << static_cast<int>(t);
    }
}

// The design's own decision: automatic true, so holding fire empties the magazine at the burst
// interval (CSV "fast burst").
TEST(WeaponTableTest, EveryImpalerRowIsAutomatic) {
    for (WeaponType const t :
         {WeaponType::k_impaler_s, WeaponType::k_impaler_m, WeaponType::k_impaler_l,
          WeaponType::k_impaler_ex_s, WeaponType::k_impaler_ex_m, WeaponType::k_impaler_ex_l}) {
        EXPECT_TRUE(weaponSpec(t).automatic) << static_cast<int>(t);
    }
}

// hasMagazine (physics/weapon_table.hpp): true for exactly the six impaler rows, false for every
// other row (including k_none and every pre-existing weapon).
TEST(HasMagazineTest, TrueOnlyForTheSixImpalerRows) {
    std::array<WeaponType, 6> const magazine_weapons = {
        WeaponType::k_impaler_s,    WeaponType::k_impaler_m,    WeaponType::k_impaler_l,
        WeaponType::k_impaler_ex_s, WeaponType::k_impaler_ex_m, WeaponType::k_impaler_ex_l};
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const t = static_cast<WeaponType>(i);
        bool const expect_magazine = std::find(magazine_weapons.begin(), magazine_weapons.end(),
                                               t) != magazine_weapons.end();
        EXPECT_EQ(hasMagazine(t), expect_magazine) << "weapon index " << i;
        EXPECT_EQ(hasMagazine(t), weaponSpec(t).magazine > 0) << "weapon index " << i;
    }
}

TEST(WeaponTableTest, ChainGunSizesShareDamageWithStrictlyDecreasingCooldown) {
    WeaponSpec const& s = weaponSpec(WeaponType::k_chaingun_s);
    WeaponSpec const& m = weaponSpec(WeaponType::k_chaingun_m);
    WeaponSpec const& l = weaponSpec(WeaponType::k_chaingun_l);
    EXPECT_EQ(s.damage_percent, m.damage_percent);
    EXPECT_EQ(m.damage_percent, l.damage_percent);
    EXPECT_GT(s.fire_cooldown, m.fire_cooldown);
    EXPECT_GT(m.fire_cooldown, l.fire_cooldown);
}

TEST(WeaponTableTest, EveryRowsSlotIsANamedSlotCategory) {
    for (WeaponSpec const& spec : k_weapon_table) {
        EXPECT_TRUE(spec.slot == SlotCategory::k_melee || spec.slot == SlotCategory::k_sidearm ||
                    spec.slot == SlotCategory::k_small || spec.slot == SlotCategory::k_medium ||
                    spec.slot == SlotCategory::k_large)
            << spec.name;
    }
}

// --- weaponName/slotCategoryForWeapon/projectileKindForWeapon/
// firingPropertiesForWeapon: one-line table reads, callers unchanged. ---

TEST(WeaponLookupTest, NameSlotKindAndFiringPropertiesReadTheTable) {
    EXPECT_EQ(weaponName(WeaponType::k_mortar), weaponSpec(WeaponType::k_mortar).name);
    EXPECT_EQ(slotCategoryForWeapon(WeaponType::k_mortar), SlotCategory::k_large);
    EXPECT_EQ(projectileKindForWeapon(WeaponType::k_mortar), ProjectileKind::k_mortar);
    WeaponFiringProperties const firing = firingPropertiesForWeapon(WeaponType::k_mortar);
    EXPECT_EQ(firing.fire_cooldown, weaponSpec(WeaponType::k_mortar).fire_cooldown);
    EXPECT_DOUBLE_EQ(firing.launch_speed_mm_per_second,
                     weaponSpec(WeaponType::k_mortar).launch_speed_mm_per_second);
}

// --- The arm (PLAN-arm-weapon): a WeaponType that is never in a slot -- melee
// category (every suit satisfies it) so it needs no slot of its own, throws a
// grenade. Its cooldown/launch-speed are hand-tuned invented numbers and
// deliberately not pinned here, unlike the size-variant rows above. ---

TEST(ArmThrowTest, IdentifiesAsTheArmWeaponTypeAndFiresGrenades) {
    WeaponSpec const& arm = weaponSpec(WeaponType::k_arm_throw);
    EXPECT_EQ(arm.slot, SlotCategory::k_melee);
    EXPECT_EQ(arm.kind, ProjectileKind::k_grenade);
    EXPECT_GT(arm.fire_cooldown, 0 * ns);
}

// Backlog: "less force" than the grenade launcher -- a relation on the two
// weapons' own rows, not either one's literal number.
TEST(ArmThrowTest, LaunchSpeedIsSlowerThanTheGrenadeLauncherSItSharesAProjectileWith) {
    EXPECT_LT(weaponSpec(WeaponType::k_arm_throw).launch_speed_mm_per_second,
              weaponSpec(WeaponType::k_grenade_launcher_s).launch_speed_mm_per_second);
}

TEST(ProjectileKindForTest, GrenadeArmItemBecomesAGrenadeProjectile) {
    EXPECT_EQ(projectileKindFor(ArmItem::k_grenade), ProjectileKind::k_grenade);
}

// PLAN-flag: k_flag's row is documented as unread (stepWorld's throw loop branches on k_flag
// before ever calling this), but the table entry itself must still answer -- k_grenade, like
// every other never-reached row.
TEST(ProjectileKindForTest, FlagArmItemAnswersGrenadeThoughItIsNeverActuallyReached) {
    EXPECT_EQ(projectileKindFor(ArmItem::k_flag), ProjectileKind::k_grenade);
}

// --- armItemName: the HUD's name for what the arm currently holds -- kept
// apart from weaponName(k_arm_throw) ("Arm"), which names the throw
// mechanism itself, not the item (see armItemName's own doc comment). ---

TEST(ArmItemNameTest, DiffersFromTheArmWeaponsOwnCatalogueName) {
    EXPECT_NE(armItemName(ArmItem::k_grenade), weaponName(WeaponType::k_arm_throw));
}

TEST(ArmItemNameTest, IsNeverEmpty) { EXPECT_FALSE(armItemName(ArmItem::k_grenade).empty()); }

// PLAN-flag: the HUD arm row reads "Flag" with one full pip while carrying (armCapacity(_,
// k_flag) == 1 makes that "one full pip").
TEST(ArmItemNameTest, FlagIsNamedFlag) { EXPECT_EQ(armItemName(ArmItem::k_flag), "Flag"); }

// --- weaponFitsSlot: capacity ranking (a large slot may hold a small
// weapon, never the reverse), suit gating, and the k_none/k_arm_throw
// special cases. ---

TEST(WeaponFitsSlotTest, DiscLauncherSFitsLightsSmallSlotButNotItsMediumSlot) {
    EXPECT_TRUE(
        weaponFitsSlot(WeaponType::k_disc_launcher_s, SuitType::k_light, InventorySlot::k_small));
    EXPECT_FALSE(
        weaponFitsSlot(WeaponType::k_disc_launcher_m, SuitType::k_light, InventorySlot::k_small));
}

TEST(WeaponFitsSlotTest, DiscLauncherSFitsHeavysLargeSlotByCapacityRanking) {
    EXPECT_TRUE(
        weaponFitsSlot(WeaponType::k_disc_launcher_s, SuitType::k_heavy, InventorySlot::k_large));
}

// PLAN-shuriken-launcher acceptance criterion: S fits a light's small slot, M a medium slot, L
// only a heavy's large slot -- the same size-ladder shape as the disc launcher's own fit rules.
TEST(WeaponFitsSlotTest, ShurikenLauncherSFitsLightsSmallSlotButNotItsMediumSlot) {
    EXPECT_TRUE(weaponFitsSlot(WeaponType::k_shuriken_launcher_s, SuitType::k_light,
                               InventorySlot::k_small));
    EXPECT_FALSE(weaponFitsSlot(WeaponType::k_shuriken_launcher_m, SuitType::k_light,
                                InventorySlot::k_small));
}

// PLAN-impaler acceptance criterion: the same size-ladder shape as the disc/shuriken launcher's
// own fit rules -- S fits a light's small slot, L only a heavy's large slot.
TEST(WeaponFitsSlotTest, ImpalerSFitsLightsSmallSlotButNotItsMediumSlot) {
    EXPECT_TRUE(weaponFitsSlot(WeaponType::k_impaler_s, SuitType::k_light, InventorySlot::k_small));
    EXPECT_FALSE(
        weaponFitsSlot(WeaponType::k_impaler_m, SuitType::k_light, InventorySlot::k_small));
}

TEST(WeaponFitsSlotTest, ImpalerMFitsAMediumSuitsMediumSlot) {
    EXPECT_TRUE(
        weaponFitsSlot(WeaponType::k_impaler_m, SuitType::k_medium, InventorySlot::k_medium));
}

TEST(WeaponFitsSlotTest, ImpalerLFitsOnlyHeavysLargeSlot) {
    EXPECT_FALSE(
        weaponFitsSlot(WeaponType::k_impaler_l, SuitType::k_light, InventorySlot::k_small));
    EXPECT_FALSE(
        weaponFitsSlot(WeaponType::k_impaler_l, SuitType::k_medium, InventorySlot::k_medium));
    EXPECT_TRUE(weaponFitsSlot(WeaponType::k_impaler_l, SuitType::k_heavy, InventorySlot::k_large));
}

TEST(WeaponFitsSlotTest, ShurikenLauncherMFitsAMediumSuitsMediumSlot) {
    EXPECT_TRUE(weaponFitsSlot(WeaponType::k_shuriken_launcher_m, SuitType::k_medium,
                               InventorySlot::k_medium));
}

TEST(WeaponFitsSlotTest, ShurikenLauncherLFitsOnlyHeavysLargeSlot) {
    EXPECT_FALSE(weaponFitsSlot(WeaponType::k_shuriken_launcher_l, SuitType::k_light,
                                InventorySlot::k_small));
    EXPECT_FALSE(weaponFitsSlot(WeaponType::k_shuriken_launcher_l, SuitType::k_medium,
                                InventorySlot::k_medium));
    EXPECT_TRUE(weaponFitsSlot(WeaponType::k_shuriken_launcher_l, SuitType::k_heavy,
                               InventorySlot::k_large));
}

// sidearm/small/medium/large form one capacity ladder (PLAN-weapons-balance): a sidearm weapon
// like the pistol fits every non-melee slot the suit has, never the melee slot.
TEST(WeaponFitsSlotTest, PistolFitsSidearmAndEveryLargerNonMeleeSlotOfEverySuit) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        EXPECT_FALSE(weaponFitsSlot(WeaponType::k_pistol, suit, InventorySlot::k_melee));
        for (std::size_t i = 1; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            EXPECT_EQ(weaponFitsSlot(WeaponType::k_pistol, suit, slot), suitHasSlot(suit, slot))
                << "slot index " << i;
        }
    }
}

TEST(WeaponFitsSlotTest, MortarFitsOnlyHeavysLargeSlot) {
    EXPECT_FALSE(weaponFitsSlot(WeaponType::k_mortar, SuitType::k_light, InventorySlot::k_small));
    EXPECT_FALSE(weaponFitsSlot(WeaponType::k_mortar, SuitType::k_medium, InventorySlot::k_medium));
    EXPECT_TRUE(weaponFitsSlot(WeaponType::k_mortar, SuitType::k_heavy, InventorySlot::k_large));
}

TEST(WeaponFitsSlotTest, ArmThrowFitsNoSlotOnAnySuit) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            EXPECT_FALSE(
                weaponFitsSlot(WeaponType::k_arm_throw, suit, static_cast<InventorySlot>(i)));
        }
    }
}

TEST(WeaponFitsSlotTest, NoneFitsExactlyTheSlotsTheSuitHas) {
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        EXPECT_EQ(weaponFitsSlot(WeaponType::k_none, SuitType::k_light, slot),
                  suitHasSlot(SuitType::k_light, slot));
        EXPECT_EQ(weaponFitsSlot(WeaponType::k_none, SuitType::k_heavy, slot),
                  suitHasSlot(SuitType::k_heavy, slot));
    }
}

// --- PLAN-arm-alternatives: the railgun (arm_only) and the arm slot's own capacity table -------

TEST(WeaponFitsSlotTest, RailgunFitsOnlyTheArmSlotOnEverySuit) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        EXPECT_TRUE(weaponFitsSlot(WeaponType::k_railgun, suit, InventorySlot::k_arm))
            << static_cast<int>(suit);
        EXPECT_FALSE(weaponFitsSlot(WeaponType::k_railgun, suit, InventorySlot::k_sidearm))
            << static_cast<int>(suit);
        EXPECT_FALSE(weaponFitsSlot(WeaponType::k_railgun, suit, InventorySlot::k_small))
            << static_cast<int>(suit);
        EXPECT_FALSE(weaponFitsSlot(WeaponType::k_railgun, suit, InventorySlot::k_medium))
            << static_cast<int>(suit);
        EXPECT_FALSE(weaponFitsSlot(WeaponType::k_railgun, suit, InventorySlot::k_large))
            << static_cast<int>(suit);
        EXPECT_FALSE(weaponFitsSlot(WeaponType::k_railgun, suit, InventorySlot::k_melee))
            << static_cast<int>(suit);
    }
}

TEST(WeaponFitsSlotTest, RailgunRowIsMarkedArmOnly) {
    EXPECT_TRUE(weaponSpec(WeaponType::k_railgun).arm_only);
}

// The arm slot's own capacity is small -- a chaingun S (small category) fits it, a chaingun M
// (medium) does not, and melee never fits any slot but its own.
TEST(WeaponFitsSlotTest, ArmSlotAcceptsSidearmAndSmallCategoryWeaponsNotMediumOrMelee) {
    EXPECT_TRUE(weaponFitsSlot(WeaponType::k_pistol, SuitType::k_light, InventorySlot::k_arm));
    EXPECT_TRUE(weaponFitsSlot(WeaponType::k_chaingun_s, SuitType::k_light, InventorySlot::k_arm));
    EXPECT_FALSE(weaponFitsSlot(WeaponType::k_chaingun_m, SuitType::k_light, InventorySlot::k_arm));
    EXPECT_FALSE(weaponFitsSlot(WeaponType::k_melee, SuitType::k_light, InventorySlot::k_arm));
}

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
    NanosecondI64 const throw_cooldown = weaponSpec(WeaponType::k_arm_throw).fire_cooldown;
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_grenade), throw_cooldown);
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_protector_turret), throw_cooldown);
}

TEST(ArmFireCooldownNsTest, GrappleUsesItsOwnDedicatedFireCooldown) {
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_grapple), k_grapple_fire_cooldown_ns);
    // Distinct from the grenade/protector throw cooldown -- a real per-item value, not an alias.
    EXPECT_NE(armFireCooldownNs(ArmItem::k_grapple),
              weaponSpec(WeaponType::k_arm_throw).fire_cooldown);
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
              weaponSpec(WeaponType::k_arm_throw).fire_cooldown);
}

TEST(ArmUsesThrowKeyTest, FlagUsesTheThrowKeyLikeEveryNonWeaponItem) {
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_flag));
}

TEST(ArmPlacesTest, FlagNeverPlacesRegardlessOfTheCarriedGrenadeChassis) {
    for (GrenadeChassis const chassis :
         {GrenadeChassis::k_impact, GrenadeChassis::k_bouncy, GrenadeChassis::k_sticky,
          GrenadeChassis::k_mine, GrenadeChassis::k_ground_mine}) {
        EXPECT_FALSE(armPlaces(ArmItem::k_flag, GrenadeSpec{chassis, GrenadePayload::k_explosive}))
            << static_cast<int>(chassis);
    }
}

TEST(ArmCarriesMinesTest, FlagNeverCarriesMinesRegardlessOfTheCarriedGrenadeChassis) {
    EXPECT_FALSE(armCarriesMines(ArmItem::k_flag,
                                 GrenadeSpec{GrenadeChassis::k_mine, GrenadePayload::k_explosive}));
    EXPECT_FALSE(armCarriesMines(
        ArmItem::k_flag, GrenadeSpec{GrenadeChassis::k_ground_mine, GrenadePayload::k_explosive}));
}

// --- armCarriesMines (PLAN-protector-arm-mines-findings finding 4): true exactly for a grenade
// arm item whose chassis is k_mine or k_ground_mine -- the pouch items that outlive their own
// throw as DeployableKind::k_mine deployables. ---

TEST(ArmCarriesMinesTest, TrueForAGrenadeItemWithMineOrGroundMineChassisOnly) {
    EXPECT_TRUE(armCarriesMines(ArmItem::k_grenade,
                                GrenadeSpec{GrenadeChassis::k_mine, GrenadePayload::k_explosive}));
    EXPECT_TRUE(armCarriesMines(ArmItem::k_grenade, GrenadeSpec{GrenadeChassis::k_ground_mine,
                                                                GrenadePayload::k_explosive}));
}

TEST(ArmCarriesMinesTest, FalseForAGrenadeItemWithEveryOtherChassis) {
    for (GrenadeChassis const chassis :
         {GrenadeChassis::k_impact, GrenadeChassis::k_bouncy, GrenadeChassis::k_sticky}) {
        EXPECT_FALSE(
            armCarriesMines(ArmItem::k_grenade, GrenadeSpec{chassis, GrenadePayload::k_explosive}))
            << static_cast<int>(chassis);
    }
}

TEST(ArmCarriesMinesTest, FalseForEveryNonGrenadeItemEvenWithAMineChassis) {
    GrenadeSpec const mine_spec{GrenadeChassis::k_mine, GrenadePayload::k_explosive};
    EXPECT_FALSE(armCarriesMines(ArmItem::k_protector_turret, mine_spec));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_weapon, mine_spec));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_grapple, mine_spec));
}

// The payload never matters, only the chassis.
TEST(ArmCarriesMinesTest, PayloadDoesNotAffectTheResult) {
    EXPECT_TRUE(armCarriesMines(ArmItem::k_grenade,
                                GrenadeSpec{GrenadeChassis::k_mine, GrenadePayload::k_kinetic}));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_grenade,
                                 GrenadeSpec{GrenadeChassis::k_bouncy, GrenadePayload::k_kinetic}));
}

}  // namespace
}  // namespace unbound
