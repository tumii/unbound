#include <gtest/gtest.h>

#include <cstddef>
#include <optional>

#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/weapon_table.hpp"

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
    // PLAN-shuriken-launcher: the disc's own sibling family, sharing one token across s/m/l.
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
    // PLAN-impaler: two distinct families sharing the size-suffix shape, each its own token.
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_s).family, "impaler");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_m).family, "impaler");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_l).family, "impaler");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_ex_s).family, "impaler_ex");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_ex_m).family, "impaler_ex");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_impaler_ex_l).family, "impaler_ex");
}

TEST(WeaponFamilyTokenTest, UnsizedWeaponsAreTheirOwnFamily) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_pistol).family, "pistol");
    EXPECT_EQ(weapon::describe(weapon::k_default_arm_throw).family, "arm");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_railgun).family, "railgun");
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_mortar).family, "mortar");
    // PLAN-night8-shock-lance
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_shock_lance).family, "shock_lance");
}

}  // namespace
}  // namespace unbound
