/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <optional>
#include <string_view>

#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound::weapon {
namespace {

TEST(WeaponFromNameTest, EveryRowNameRoundTripsToItsType) {
    for (WeaponDescription const& d : k_weapons) {
        std::optional<WeaponType> const found = weaponFromName(d.name);
        ASSERT_TRUE(found.has_value()) << d.name;
        EXPECT_EQ(*found, d.type) << d.name;
    }
    EXPECT_EQ(weaponFromName("none"), WeaponType::k_none);
}

TEST(WeaponFromNameTest, NonWeaponNamesGiveNothing) {
    EXPECT_EQ(weaponFromName(""), std::nullopt);
    EXPECT_EQ(weaponFromName("disc_launcher"), std::nullopt);
    EXPECT_EQ(weaponFromName("Pistol"), std::nullopt);
    EXPECT_EQ(weaponFromName("PISTOL"), std::nullopt);
}

TEST(ArmPredicateTest, ArmOnlyAndArmItemPartitionTheArmCategory) {
    for (WeaponDescription const& d : k_weapons) {
        WeaponType const t = d.type;
        EXPECT_FALSE(isArmOnly(t) && isArmItemWeapon(t)) << d.name;
        EXPECT_EQ(isArmOnly(t) || isArmItemWeapon(t), category(t) == WeaponCategoryType::k_arm)
            << d.name;
    }
}

TEST(ArmThrowableBlastTest, EveryImpulseRowPushesMoreThanItsChassisExplosiveRowAndDealsNoDamage) {
    int checked = 0;
    for (WeaponDescription const& d : k_weapons) {
        if (!isArmThrowable(d.type) || d.payload != PayloadType::k_impulse) continue;
        WeaponType const explosive = armThrowWeapon(d.behavior, PayloadType::k_explosive);
        Explosion const* impulse_row = extension<Explosion>(d.type);
        ASSERT_NE(impulse_row, nullptr) << d.name;
        EXPECT_EQ(impulse_row->blast_yield, 0.0) << d.name;
        if (explosive == WeaponType::k_none) continue;
        Explosion const* explosive_row = extension<Explosion>(explosive);
        ASSERT_NE(explosive_row, nullptr) << d.name;
        EXPECT_GT(impulse_row->peak_impulse, explosive_row->peak_impulse) << d.name;
        ++checked;
    }
    EXPECT_GT(checked, 0) << "setup: some chassis must carry both payloads";
}

TEST(ArmPredicateTest, ThrowableImpliesArmItem) {
    for (WeaponDescription const& d : k_weapons) {
        if (isArmThrowable(d.type)) {
            EXPECT_TRUE(isArmItemWeapon(d.type)) << d.name;
        }
    }
}

TEST(ArmPredicateTest, OnlyTheRailgunIsArmOnly) {
    for (WeaponDescription const& d : k_weapons) {
        EXPECT_EQ(isArmOnly(d.type), d.type == WeaponType::k_railgun) << d.name;
    }
}

TEST(ArmPredicateTest, GrappleAndProtectorAreArmItemsButNotThrowables) {
    for (WeaponType const t : {WeaponType::k_grapple, WeaponType::k_protector}) {
        EXPECT_TRUE(isArmItemWeapon(t)) << name(t);
        EXPECT_FALSE(isArmThrowable(t)) << name(t);
    }
}

TEST(ArmThrowWeaponTest, EveryThrowableRoundTripsThroughBehaviorAndPayload) {
    for (WeaponDescription const& d : k_weapons) {
        if (isArmThrowable(d.type)) {
            EXPECT_EQ(armThrowWeapon(behavior(d.type), payload(d.type)), d.type) << d.name;
        }
    }
}

TEST(ArmThrowWeaponTest, CombinationWithoutThrowableGivesNone) {
    EXPECT_EQ(armThrowWeapon(ImpactBehavior::k_impact, PayloadType::k_kinetic), WeaponType::k_none);
    EXPECT_EQ(armThrowWeapon(ImpactBehavior::k_none, PayloadType::k_explosive), WeaponType::k_none);
}

TEST(ArmThrowWeaponTest, DefaultArmThrowIsABouncyExplosiveThrowable) {
    EXPECT_TRUE(isArmThrowable(k_default_arm_throw));
    EXPECT_EQ(behavior(k_default_arm_throw), ImpactBehavior::k_bouncy);
    EXPECT_EQ(payload(k_default_arm_throw), PayloadType::k_explosive);
}

}  // namespace
}  // namespace unbound::weapon
