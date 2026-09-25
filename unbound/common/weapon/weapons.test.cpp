#include "unbound/common/weapon/weapons.hpp"  // file under test

#include <gtest/gtest.h>

namespace unbound {
inline namespace common {
namespace weapon {
namespace test {

// compile-time use: accessors fold to constants
static_assert(projectile(WeaponType::k_pistol) == ProjectileType::k_bullet_light);
static_assert(name(WeaponType::k_pistol) == "Pistol");

TEST(Weapons, RuntimeLookup) {
    auto volatile raw = WeaponType::k_pistol;  // defeat constant folding
    WeaponType const w = raw;
    EXPECT_EQ(name(w), "Pistol");
    EXPECT_EQ(category(w), WeaponCategoryType::k_side_arm);
    EXPECT_EQ(projectile(w), ProjectileType::k_bullet_light);
}

// explosive is the reference: base color unchanged
static_assert(tinted(color(ProjectileType::k_bolt), PayloadType::k_explosive) ==
              color(ProjectileType::k_bolt));
// any other tint mixes 50/50 with the base (kinetic bolt = white-red)
static_assert(tinted(Color{255, 0, 0, 255}, PayloadType::k_kinetic) == Color{255, 127, 127, 255});
static_assert(tinted(Color{0, 80, 255, 255}, PayloadType::k_shock) == Color{0, 167, 255, 255});

TEST(Weapons, ColorFollowsProjectileAndPayload) {
    auto volatile raw = WeaponType::k_pistol;
    WeaponType const w = raw;
    EXPECT_EQ(payload(w), PayloadType::k_kinetic);
    EXPECT_EQ(color(w), mix(color(ProjectileType::k_bullet_light), Color{255, 255, 255, 255}));
}

TEST(Weapons, EveryEntryKeyedByItsIndex) {
    for (std::size_t i = 0; i < k_weapons.size(); ++i) {
        EXPECT_EQ(toUnderlying(describe(static_cast<WeaponType>(i)).type), i);
    }
}

}  // namespace test
}  // namespace weapon
}  // namespace common
}  // namespace unbound
