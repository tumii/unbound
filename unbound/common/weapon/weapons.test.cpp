/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/weapon/weapons.hpp"  // file under test

#include <gtest/gtest.h>

#include <optional>
#include <string_view>

#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"  // file under test
#include "unbound/common/weapon/fuse.hpp"       // file under test
#include "unbound/common/weapon/grapple.hpp"    // file under test
#include "unbound/common/weapon/magazine.hpp"   // file under test
#include "unbound/common/weapon/melee.hpp"      // file under test
#include "unbound/common/weapon/protector.hpp"  // file under test

namespace unbound {
inline namespace common {
namespace weapon {
namespace test {

// compile-time use: accessors fold to constants
static_assert(projectile(WeaponType::k_pistol) == ProjectileType::k_bullet_light);
static_assert(name(WeaponType::k_pistol) == "pistol");
static_assert(displayName(WeaponType::k_pistol) == "Pistol");

// color rule
// explosive keeps the projectile's own color
static_assert(color(WeaponType::k_disc_launcher_s) == Color{51, 102, 255, 255});
// a tinting payload mixes 50/50 into a colored projectile (shuriken = white-blue disc)
static_assert(color(WeaponType::k_shuriken_launcher_s) ==
              mix(Color{51, 102, 255, 255}, Color{255, 255, 255, 255}));
// a projectile without color shows the payload's color as is
static_assert(color(WeaponType::k_grenade_launcher_s) == Color{255, 140, 26, 255});
static_assert(color(WeaponType::k_shock_baton) == Color{51, 242, 255, 255});
// no color anywhere falls back to the default
static_assert(color(WeaponType::k_none) == k_default_weapon_color);

TEST(Weapons, RuntimeLookup) {
    auto volatile raw = WeaponType::k_pistol;  // defeat constant folding
    WeaponType const w = raw;
    EXPECT_EQ(name(w), "pistol");
    EXPECT_EQ(displayName(w), "Pistol");
    EXPECT_EQ(category(w), WeaponCategoryType::k_side_arm);
    EXPECT_EQ(projectile(w), ProjectileType::k_bullet_light);
    EXPECT_EQ(payload(w), PayloadType::k_none);
    EXPECT_EQ(color(w), (Color{255, 230, 51, 255}));
}

TEST(Weapons, EveryEntryKeyedByItsIndex) {
    for (std::size_t i = 0; i < k_weapons.size(); ++i) {
        EXPECT_EQ(toUnderlying(describe(static_cast<WeaponType>(i)).type), i);
    }
}

TEST(Weapons, NamesAreUnique) {
    for (std::size_t i = 0; i < k_weapons.size(); ++i) {
        for (std::size_t j = i + 1; j < k_weapons.size(); ++j) {
            EXPECT_NE(k_weapons[i].name, k_weapons[j].name) << i << " vs " << j;
        }
    }
}

TEST(Weapons, EverythingThatSpawnsHasALifetime) {
    for (auto const& w : k_weapons) {
        bool const spawns =
            w.projectile != ProjectileType::k_none || w.behavior == ImpactBehavior::k_placed;
        EXPECT_EQ(w.lifetime != 0 * ns, spawns) << w.name;
    }
}

// extensions fold to constants too
static_assert(extension<Magazine>(WeaponType::k_pistol)->rounds > 0);
static_assert(extension<Magazine>(WeaponType::k_chaingun_s) == nullptr);
static_assert(extension<Melee>(WeaponType::k_shock_baton)->energy_cost == 250);

TEST(WeaponExtensions, RuntimeLookup) {
    auto volatile raw = WeaponType::k_grenade_launcher_m;  // defeat constant folding
    WeaponType const w = raw;
    ASSERT_NE(extension<Fuse>(w), nullptr);
    EXPECT_EQ(extension<Fuse>(w)->bounce_window, 1'000'000'000 * ns);
    ASSERT_NE(extension<Explosion>(w), nullptr);
    EXPECT_GT(extension<Explosion>(w)->peak_impulse, 0.0 * kg * mm / s);
    EXPECT_EQ(extension<Explosion>(w)->blast_yield, 0.0);
    EXPECT_FALSE(hasExtension<Melee>(w));
    EXPECT_FALSE(hasExtension<Magazine>(w));
}

TEST(WeaponExtensions, EveryRowReachable) {
    for (auto const& entry : k_explosion_extensions) {
        EXPECT_EQ(extension<Explosion>(entry.key), &entry.value) << name(entry.key);
    }
    for (auto const& entry : k_grapple_extensions) {
        EXPECT_EQ(extension<Grapple>(entry.key), &entry.value) << name(entry.key);
    }
    for (auto const& entry : k_protector_extensions) {
        EXPECT_EQ(extension<Protector>(entry.key), &entry.value) << name(entry.key);
    }
}

TEST(WeaponExtensions, OnlyTheGrappleAndTheProtectorHaveTheirExtension) {
    for (auto const& w : k_weapons) {
        EXPECT_EQ(hasExtension<Grapple>(w.type), w.type == WeaponType::k_grapple) << w.name;
        EXPECT_EQ(hasExtension<Protector>(w.type), w.type == WeaponType::k_protector) << w.name;
    }
}

// --- weaponFromName and the arm predicates ---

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
    EXPECT_EQ(weaponFromName("nope"), std::nullopt);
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

}  // namespace test
}  // namespace weapon
}  // namespace common
}  // namespace unbound
