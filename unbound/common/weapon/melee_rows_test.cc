/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "unbound/common/color.hpp"
#include "unbound/common/weapon/payloads.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_categories.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

// weapons.hpp's weaponFromName and color over the four melee-category rows, and the melee rows'
// display names against the melee category's.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::array k_melee_weapons = {WeaponType::k_sword, WeaponType::k_shock_baton,
                                        WeaponType::k_speed_lance, WeaponType::k_buckler};

TEST(WeaponFromNameMeleeTest, EveryMeleeCategoryTokenRoundTrips) {
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.category != weapon::WeaponCategoryType::k_melee) continue;
        EXPECT_EQ(weapon::weaponFromName(weapon::name(row.type)), row.type) << row.name;
    }
}

TEST(WeaponFromNameMeleeTest, SwordAndShockBatonTokensNameTheirWeapons) {
    EXPECT_EQ(weapon::weaponFromName("sword"), WeaponType::k_sword);
    EXPECT_EQ(weapon::weaponFromName("shock_baton"), WeaponType::k_shock_baton);
}

TEST(WeaponFromNameMeleeTest, TheCategoryNameMeleeIsNoWeaponToken) {
    EXPECT_EQ(weapon::weaponFromName("melee"), std::nullopt);
    EXPECT_EQ(weapon::weaponFromName(weapon::name(weapon::WeaponCategoryType::k_melee)),
              std::nullopt);
}

TEST(WeaponFromNameMeleeTest, TheRetiredShockBatonTokenNamesNothing) {
    // weaponFromName's doc: "the shock baton's former tokens name nothing". Built so the
    // retired token does not appear verbatim in the tree.
    std::string const retired = std::string{"shock_"} + "lance";
    EXPECT_EQ(weapon::weaponFromName(retired), std::nullopt);
}

TEST(WeaponFromNameMeleeTest, MeleeDisplayNamesNameNothing) {
    for (WeaponType const t : k_melee_weapons) {
        EXPECT_EQ(weapon::weaponFromName(weapon::describe(t).display_name), std::nullopt)
            << weapon::describe(t).display_name;
    }
}

TEST(MeleeDisplayNameTest, SwordAndShockBatonCarryTheDevelopersNames) {
    EXPECT_EQ(weapon::describe(WeaponType::k_sword).display_name, "Sword");
    EXPECT_EQ(weapon::describe(WeaponType::k_shock_baton).display_name, "Shock Baton");
}

TEST(MeleeDisplayNameTest, PairwiseDistinctAndNoneIsTheCategorysName) {
    std::string_view const category =
        weapon::describe(weapon::WeaponCategoryType::k_melee).display_name;
    for (std::size_t i = 0; i < k_melee_weapons.size(); ++i) {
        std::string_view const own = weapon::describe(k_melee_weapons[i]).display_name;
        EXPECT_NE(own, category) << own;
        for (std::size_t j = i + 1; j < k_melee_weapons.size(); ++j) {
            EXPECT_NE(own, weapon::describe(k_melee_weapons[j]).display_name);
        }
    }
}

TEST(WeaponColorRuleTest, ARowWithItsOwnColorReturnsExactlyIt) {
    int own_rows = 0;
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (!row.color) continue;
        ++own_rows;
        EXPECT_EQ(weapon::color(row.type), *row.color) << row.name;
    }
    EXPECT_GE(own_rows, 1);
    EXPECT_TRUE(weapon::describe(WeaponType::k_sword).color.has_value());
}

TEST(WeaponColorRuleTest, EveryRowWithoutAnOwnColorFollowsTheProjectileAndPayloadRule) {
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.color) continue;
        auto const& body = weapon::describe(row.projectile).color;
        auto const& load = weapon::describe(row.payload);
        Color expected = weapon::k_default_weapon_color;
        if (body) {
            expected = load.tints_projectile && load.color ? mix(*body, *load.color) : *body;
        } else if (load.color) {
            expected = *load.color;
        }
        EXPECT_EQ(weapon::color(row.type), expected) << row.name;
    }
}

TEST(WeaponColorRuleTest, TheFourMeleeWeaponsArePairwiseDistinct) {
    for (std::size_t i = 0; i < k_melee_weapons.size(); ++i) {
        for (std::size_t j = i + 1; j < k_melee_weapons.size(); ++j) {
            EXPECT_NE(weapon::color(k_melee_weapons[i]), weapon::color(k_melee_weapons[j]))
                << weapon::name(k_melee_weapons[i]) << " " << weapon::name(k_melee_weapons[j]);
        }
    }
}

TEST(WeaponColorRuleTest, TheSwordIsNeitherTheDefaultColorNorTheSpeedLances) {
    EXPECT_NE(weapon::color(WeaponType::k_sword), weapon::k_default_weapon_color);
    EXPECT_NE(weapon::color(WeaponType::k_sword), weapon::color(WeaponType::k_speed_lance));
}

TEST(IsMeleeWeaponTest, EveryMeleeRowIsMelee) {
    for (WeaponType const w : k_melee_weapons) {
        EXPECT_TRUE(weapon::isMeleeWeapon(w)) << weapon::name(w);
    }
}

TEST(IsMeleeWeaponTest, NoneIsNotMelee) { EXPECT_FALSE(weapon::isMeleeWeapon(WeaponType::k_none)); }

TEST(IsMeleeWeaponTest, OneRowOfEveryOtherCategoryIsNotMelee) {
    using weapon::WeaponCategoryType;
    for (WeaponCategoryType const c :
         {WeaponCategoryType::k_side_arm, WeaponCategoryType::k_small, WeaponCategoryType::k_medium,
          WeaponCategoryType::k_large, WeaponCategoryType::k_arm}) {
        bool found = false;
        for (weapon::WeaponDescription const& row : weapon::k_weapons) {
            if (row.category != c) continue;
            found = true;
            EXPECT_FALSE(weapon::isMeleeWeapon(row.type)) << row.name;
            break;
        }
        EXPECT_TRUE(found) << "no row of category " << static_cast<int>(c);
    }
}

TEST(IsMeleeWeaponTest, AgreesWithTheMeleeCategoryOnEveryRow) {
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        EXPECT_EQ(weapon::isMeleeWeapon(row.type),
                  weapon::category(row.type) == weapon::WeaponCategoryType::k_melee)
            << row.name;
    }
}

TEST(BucklerRowTest, TheTokenRoundTripsAndTheRowIsMelee) {
    EXPECT_EQ(weapon::weaponFromName(weapon::name(WeaponType::k_buckler)), WeaponType::k_buckler);
    EXPECT_EQ(weapon::describe(WeaponType::k_buckler).type, WeaponType::k_buckler);
    EXPECT_EQ(weapon::describe(WeaponType::k_buckler).category,
              weapon::WeaponCategoryType::k_melee);
}

TEST(BucklerRowTest, IsTheOnlyRowOfItsFamily) {
    std::string_view const family = weapon::describe(WeaponType::k_buckler).family;
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.type == WeaponType::k_buckler) continue;
        EXPECT_NE(row.family, family) << row.name;
    }
}

// color's \brief: the buckler's own pale blue is distinct from the speed lance and from the
// default colour (the lance itself is the kinetic payload's white, which the default may equal).
TEST(WeaponColorRuleTest, TheBucklerIsNeitherTheDefaultColorNorTheSpeedLances) {
    EXPECT_NE(weapon::color(WeaponType::k_buckler), weapon::k_default_weapon_color);
    EXPECT_NE(weapon::color(WeaponType::k_buckler), weapon::color(WeaponType::k_speed_lance));
}

}  // namespace
}  // namespace unbound
