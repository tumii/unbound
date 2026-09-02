#include "src/unbound/physics/weapon.hpp"

#include <gtest/gtest.h>

#include "src/unbound/physics/suit.hpp"

namespace unbound {
namespace {

// --- WeaponEntityType: every concrete weapon must satisfy the
// CRTP+concept contract. ---

static_assert(WeaponEntityType<Melee>);
static_assert(WeaponEntityType<Chaingun>);
static_assert(WeaponEntityType<DiscLauncher>);
static_assert(WeaponEntityType<GrenadeLauncher>);
static_assert(WeaponEntityType<Mortar>);
static_assert(WeaponEntityType<ArmThrow>);

// --- CRTP class accessors -- pin the chosen (invented, clearly-flagged
// assumption) numbers, same regression-pin spirit as suit_test.cc. Each
// weapon's own physical-body numbers (mass/shape/drag/restitution/
// lifetime/explosion) are pinned in projectile_test.cc instead, against
// the ProjectileKind it fires. ---

TEST(MeleeTest, MatchesChosenConstants) {
    EXPECT_EQ(Melee::weaponType(), WeaponType::k_melee);
    EXPECT_EQ(Melee::name(), "Melee");
    EXPECT_EQ(Melee::slotCategory(), SlotCategory::k_melee);
    EXPECT_EQ(Melee::fireCooldown(), 0 * ns);
    EXPECT_NEAR(Melee::launchSpeedMmPerSecond(), 130'000.0, 1e-2);  // 130 m/s
    EXPECT_EQ(Melee::projectileKind(), ProjectileKind::k_test_ball);
}

TEST(ChaingunTest, MatchesChosenConstants) {
    EXPECT_EQ(Chaingun::weaponType(), WeaponType::k_chaingun);
    EXPECT_EQ(Chaingun::name(), "Chaingun");
    EXPECT_EQ(Chaingun::slotCategory(), SlotCategory::k_sidearm);
    EXPECT_EQ(Chaingun::fireCooldown(), 66'666'667 * ns);
    EXPECT_NEAR(Chaingun::launchSpeedMmPerSecond(), 833'333.33, 1e-2);  // 3000 kph
    EXPECT_EQ(Chaingun::projectileKind(), ProjectileKind::k_chaingun_round);
}

TEST(DiscLauncherTest, MatchesChosenConstants) {
    EXPECT_EQ(DiscLauncher::weaponType(), WeaponType::k_disc_launcher);
    EXPECT_EQ(DiscLauncher::name(), "Disc Launcher");
    EXPECT_EQ(DiscLauncher::slotCategory(), SlotCategory::k_small);
    EXPECT_EQ(DiscLauncher::fireCooldown(), 666'666'667 * ns);
    EXPECT_NEAR(DiscLauncher::launchSpeedMmPerSecond(), 138'888.89, 1e-2);  // 500 kph
    EXPECT_EQ(DiscLauncher::projectileKind(), ProjectileKind::k_disc);
}

TEST(GrenadeLauncherTest, MatchesChosenConstants) {
    EXPECT_EQ(GrenadeLauncher::weaponType(), WeaponType::k_grenade_launcher);
    EXPECT_EQ(GrenadeLauncher::name(), "Grenade Launcher");
    EXPECT_EQ(GrenadeLauncher::slotCategory(), SlotCategory::k_medium);
    EXPECT_EQ(GrenadeLauncher::fireCooldown(), 666'666'667 * ns);
    EXPECT_NEAR(GrenadeLauncher::launchSpeedMmPerSecond(), 69'444.44, 1e-2);  // 250 kph
    EXPECT_EQ(GrenadeLauncher::projectileKind(), ProjectileKind::k_grenade);
}

TEST(MortarTest, MatchesChosenConstants) {
    EXPECT_EQ(Mortar::weaponType(), WeaponType::k_mortar);
    EXPECT_EQ(Mortar::name(), "Mortar");
    EXPECT_EQ(Mortar::slotCategory(), SlotCategory::k_large);
    EXPECT_EQ(Mortar::fireCooldown(), 1'500'000'000 * ns);
    EXPECT_NEAR(Mortar::launchSpeedMmPerSecond(), 55'555.56, 1e-2);  // 200 kph
    EXPECT_EQ(Mortar::projectileKind(), ProjectileKind::k_mortar);
}

// --- weaponAvailableForSuit: melee/sidearm/small are universal; medium
// needs Medium/Heavy; large needs Heavy only -- see slot.hpp's
// slotMeetsCapacity and each suit's own slots() in suit.hpp. ---

TEST(WeaponAvailableForSuitTest, MeleeSidearmAndSmallAreUniversal) {
    EXPECT_TRUE(weaponAvailableForSuit<LightSuit>(WeaponType::k_melee));
    EXPECT_TRUE(weaponAvailableForSuit<LightSuit>(WeaponType::k_chaingun));
    EXPECT_TRUE(weaponAvailableForSuit<LightSuit>(WeaponType::k_disc_launcher));
    EXPECT_TRUE(weaponAvailableForSuit<MediumSuit>(WeaponType::k_melee));
    EXPECT_TRUE(weaponAvailableForSuit<MediumSuit>(WeaponType::k_chaingun));
    EXPECT_TRUE(weaponAvailableForSuit<MediumSuit>(WeaponType::k_disc_launcher));
    EXPECT_TRUE(weaponAvailableForSuit<HeavySuit>(WeaponType::k_melee));
    EXPECT_TRUE(weaponAvailableForSuit<HeavySuit>(WeaponType::k_chaingun));
    EXPECT_TRUE(weaponAvailableForSuit<HeavySuit>(WeaponType::k_disc_launcher));
}

TEST(WeaponAvailableForSuitTest, GrenadeLauncherNeedsMediumOrHeavy) {
    EXPECT_FALSE(weaponAvailableForSuit<LightSuit>(WeaponType::k_grenade_launcher));
    EXPECT_TRUE(weaponAvailableForSuit<MediumSuit>(WeaponType::k_grenade_launcher));
    EXPECT_TRUE(weaponAvailableForSuit<HeavySuit>(WeaponType::k_grenade_launcher));
}

TEST(WeaponAvailableForSuitTest, MortarNeedsHeavyOnly) {
    EXPECT_FALSE(weaponAvailableForSuit<LightSuit>(WeaponType::k_mortar));
    EXPECT_FALSE(weaponAvailableForSuit<MediumSuit>(WeaponType::k_mortar));
    EXPECT_TRUE(weaponAvailableForSuit<HeavySuit>(WeaponType::k_mortar));
}

// --- The arm (PLAN-arm-weapon): a WeaponType that is never in hand -- melee
// slot (every suit satisfies it) so it needs no slot of its own, throws a
// grenade, and never appears in the hand-weapon cycle. Its cooldown/launch-
// speed are hand-tuned invented numbers (per the plan's Numbers table) and
// deliberately not pinned here, unlike the hand weapons above. ---

TEST(ArmThrowTest, IdentifiesAsTheArmWeaponTypeAndFiresGrenades) {
    EXPECT_EQ(ArmThrow::weaponType(), WeaponType::k_arm_throw);
    EXPECT_EQ(ArmThrow::slotCategory(), SlotCategory::k_melee);
    EXPECT_EQ(ArmThrow::projectileKind(), ProjectileKind::k_grenade);
    EXPECT_GT(ArmThrow::fireCooldown(), 0 * ns);
}

// Backlog: "less force" than the grenade launcher -- a relation on the two
// weapons' own accessors, not either one's literal number.
TEST(ArmThrowTest, LaunchSpeedIsSlowerThanTheGrenadeLauncherItSharesAProjectileWith) {
    EXPECT_LT(ArmThrow::launchSpeedMmPerSecond(), GrenadeLauncher::launchSpeedMmPerSecond());
}

TEST(WeaponAvailableForSuitTest, ArmThrowIsAvailableOnEverySuit) {
    EXPECT_TRUE(weaponAvailableForSuit<LightSuit>(WeaponType::k_arm_throw));
    EXPECT_TRUE(weaponAvailableForSuit<MediumSuit>(WeaponType::k_arm_throw));
    EXPECT_TRUE(weaponAvailableForSuit<HeavySuit>(WeaponType::k_arm_throw));
}

TEST(ProjectileKindForTest, GrenadeArmItemBecomesAGrenadeProjectile) {
    EXPECT_EQ(projectileKindFor(ArmItem::k_grenade), ProjectileKind::k_grenade);
}

TEST(WeaponCycleTest, CycleOrderNeverContainsArmThrow) {
    for (WeaponType const w : k_weapon_cycle_order) EXPECT_NE(w, WeaponType::k_arm_throw);
}

// k_hand_weapon_count bounds the cycle array itself, so this is really
// checking nextAvailableWeapon's own lookup never escapes it: cycling either
// direction from every hand weapon, on the one suit that can carry all five,
// must never land on the arm.
TEST(NextAvailableWeaponTest, CyclingFromEveryHandWeaponNeverReturnsArmThrow) {
    for (WeaponType const start : k_weapon_cycle_order) {
        EXPECT_NE(nextAvailableWeapon(start, SuitType::k_heavy, 1), WeaponType::k_arm_throw);
        EXPECT_NE(nextAvailableWeapon(start, SuitType::k_heavy, -1), WeaponType::k_arm_throw);
    }
}

}  // namespace
}  // namespace unbound
