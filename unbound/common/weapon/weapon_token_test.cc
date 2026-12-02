/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string_view>

#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

TEST(WeaponTypeFromConfigTokenTest, RoundTripsEveryEnumeratorIncludingNone) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        EXPECT_EQ(weapon::weaponFromName(weapon::name(type)), type);
    }
}

TEST(WeaponTypeFromConfigTokenTest, RejectsAFamilyToken) {
    EXPECT_EQ(weapon::weaponFromName("disc_launcher"), std::nullopt);
}

TEST(WeaponTypeFromConfigTokenTest, RejectsUnknownToken) {
    EXPECT_EQ(weapon::weaponFromName(""), std::nullopt);
    EXPECT_EQ(weapon::weaponFromName("nope"), std::nullopt);
}

TEST(WeaponFamilyTokenTest, SizedFamiliesShareOneToken) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_disc_launcher_s).family, "disc_launcher");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_disc_launcher_m).family, "disc_launcher");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_disc_launcher_l).family, "disc_launcher");
    // The disc's own sibling family, sharing one token across s/m/l.
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shuriken_launcher_s).family,
              "shuriken_launcher");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shuriken_launcher_m).family,
              "shuriken_launcher");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shuriken_launcher_l).family,
              "shuriken_launcher");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_chaingun_s).family, "chaingun");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_chaingun_m).family, "chaingun");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_chaingun_l).family, "chaingun");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_grenade_launcher_s).family,
              "grenade_launcher");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_grenade_launcher_m).family,
              "grenade_launcher");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_grenade_launcher_l).family,
              "grenade_launcher");
    // Two distinct families sharing the size-suffix shape, each its own token.
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_s).family, "impaler");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_m).family, "impaler");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_l).family, "impaler");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_imploder_s).family, "imploder");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_imploder_m).family, "imploder");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_imploder_l).family, "imploder");
}

TEST(WeaponFamilyTokenTest, UnsizedWeaponsAreTheirOwnFamily) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_pistol).family, "pistol");
    EXPECT_EQ(weapon::describe(weapon::k_default_arm_throw).family, "arm");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_railgun).family, "railgun");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_mortar).family, "mortar");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shock_baton).family, "shock_baton");
}

TEST(ImpalerXsRowTest, TokensRoundTripAndTheRowsMatchTheirImpalers) {
    struct Row {
        weapon::WeaponType gun;
        weapon::WeaponType impaler;
        char const* token;
        char const* family;
    };
    for (Row const& r : {Row{weapon::WeaponType::k_impaler_xs, weapon::WeaponType::k_impaler_s,
                             "impaler_xs", "impaler"},
                         Row{weapon::WeaponType::k_imploder_xs, weapon::WeaponType::k_imploder_s,
                             "imploder_xs", "imploder"}}) {
        EXPECT_EQ(weapon::name(r.gun), r.token);
        EXPECT_EQ(weapon::weaponFromName(r.token), r.gun);
        weapon::WeaponDescription const& spec = weapon::describe(r.gun);
        EXPECT_EQ(spec.category, weapon::WeaponCategoryType::k_side_arm) << r.token;
        EXPECT_EQ(spec.family, r.family);
        EXPECT_FALSE(spec.firing.automatic) << r.token;
        EXPECT_EQ(weapon::projectile(r.gun), weapon::projectile(r.impaler)) << r.token;
        EXPECT_EQ(weapon::behavior(r.gun), weapon::behavior(r.impaler)) << r.token;
        EXPECT_EQ(weapon::payload(r.gun), weapon::payload(r.impaler)) << r.token;
        EXPECT_EQ(magazineRounds(r.gun), 1) << r.token;
        EXPECT_GT(magazineReload(r.gun), 0 * ns) << r.token;
        EXPECT_TRUE(weapon::countsMidair(r.gun)) << r.token;
    }
}

TEST(ImploderRenameTest, EachNewTokenNamesItsWeaponAndRoundTrips) {
    struct Row {
        weapon::WeaponType type;
        std::string_view token;
    };
    for (Row const& r : {Row{weapon::WeaponType::k_impaler_xs, "impaler_xs"},
                         Row{weapon::WeaponType::k_imploder_xs, "imploder_xs"},
                         Row{weapon::WeaponType::k_imploder_s, "imploder_s"},
                         Row{weapon::WeaponType::k_imploder_m, "imploder_m"},
                         Row{weapon::WeaponType::k_imploder_l, "imploder_l"}}) {
        EXPECT_EQ(weapon::weaponFromName(r.token), r.type) << r.token;
        EXPECT_EQ(weapon::name(r.type), r.token);
        EXPECT_EQ(weapon::weaponFromName(weapon::name(r.type)), r.type) << r.token;
    }
}

TEST(ImploderRenameTest, FormerTokensNameNothing) {
    for (std::string_view const old :
         {"wrist_crossbow", "wrist_crossbow_ex", "impaler_ex_s", "impaler_ex_m", "impaler_ex_l"}) {
        EXPECT_EQ(weapon::weaponFromName(old), std::nullopt) << old;
    }
}

TEST(ImploderRenameTest, XsSideArmsShareTheFamilyOfTheirSizedRows) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_imploder_xs).family,
              weapon::describe(weapon::WeaponType::k_imploder_s).family);
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_xs).family,
              weapon::describe(weapon::WeaponType::k_impaler_s).family);
}

TEST(ImploderRenameTest, DisplayNamesAreTheRenamedOnes) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_xs).display_name, "Impaler XS");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_imploder_xs).display_name, "Imploder XS");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_imploder_s).display_name, "Imploder S");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_imploder_m).display_name, "Imploder M");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_imploder_l).display_name, "Imploder L");
}

TEST(SpeedLanceRowTest, TokenRoundTripsAndTheRowIsMeleeCategory) {
    EXPECT_EQ(weapon::weaponFromName(weapon::name(weapon::WeaponType::k_speed_lance)),
              weapon::WeaponType::k_speed_lance);
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_speed_lance).category,
              weapon::WeaponCategoryType::k_melee);
}

TEST(SpeedLanceRowTest, IsTheOnlyRowOfItsFamily) {
    std::string_view const family = weapon::describe(weapon::WeaponType::k_speed_lance).family;
    int count = 0;
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.family == family) ++count;
    }
    EXPECT_EQ(count, 1);
}

}  // namespace
}  // namespace unbound
