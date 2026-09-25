#include <gtest/gtest.h>

#include <cstddef>
#include <optional>

#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {
namespace {

TEST(WeaponTypeFromConfigTokenTest, RoundTripsEveryEnumeratorIncludingNone) {
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const type = static_cast<WeaponType>(i);
        EXPECT_EQ(weaponTypeFromConfigToken(weaponConfigToken(type)), type);
    }
}

TEST(WeaponTypeFromConfigTokenTest, RejectsAFamilyToken) {
    EXPECT_EQ(weaponTypeFromConfigToken("disc_launcher"), std::nullopt);
}

TEST(WeaponTypeFromConfigTokenTest, RejectsUnknownToken) {
    EXPECT_EQ(weaponTypeFromConfigToken(""), std::nullopt);
    EXPECT_EQ(weaponTypeFromConfigToken("nope"), std::nullopt);
}

TEST(WeaponFamilyTokenTest, SizedFamiliesShareOneToken) {
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_disc_launcher_s), "disc_launcher");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_disc_launcher_m), "disc_launcher");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_disc_launcher_l), "disc_launcher");
    // PLAN-shuriken-launcher: the disc's own sibling family, sharing one token across s/m/l.
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_shuriken_launcher_s), "shuriken_launcher");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_shuriken_launcher_m), "shuriken_launcher");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_shuriken_launcher_l), "shuriken_launcher");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_chaingun_s), "chaingun");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_chaingun_m), "chaingun");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_chaingun_l), "chaingun");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_grenade_launcher_s), "grenade_launcher");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_grenade_launcher_m), "grenade_launcher");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_grenade_launcher_l), "grenade_launcher");
    // PLAN-impaler: two distinct families sharing the size-suffix shape, each its own token.
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_impaler_s), "impaler");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_impaler_m), "impaler");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_impaler_l), "impaler");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_impaler_ex_s), "impaler_ex");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_impaler_ex_m), "impaler_ex");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_impaler_ex_l), "impaler_ex");
}

TEST(WeaponFamilyTokenTest, UnsizedWeaponsAreTheirOwnFamily) {
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_pistol), "pistol");
    EXPECT_EQ(weaponFamilyToken(weapon::k_default_arm_throw), "arm");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_railgun), "railgun");
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_mortar), "mortar");
    // PLAN-night8-shock-lance
    EXPECT_EQ(weaponFamilyToken(WeaponType::k_shock_lance), "shock_lance");
}

}  // namespace
}  // namespace unbound
