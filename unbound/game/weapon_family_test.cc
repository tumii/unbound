// The weapon family rule: rows firing the same projectile deal the same damage, and sizes differ
// by rate or amount. Every check walks the tables and compares rows, never literals.

#include <array>
#include <cstdint>
#include <optional>

#include "gtest/gtest.h"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"

namespace unbound {
namespace {

using weapon::WeaponDescription;
using weapon::WeaponType;

TEST(WeaponFamilyTest, EveryBulletRowButThePistolSharesOneHitImpulse) {
    double const shared = weapon::describe(WeaponType::k_chaingun_s)
                              .firing.hit_impulse.numerical_value_in(kg * m / s);
    int rows = 0;
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (row.projectile != weapon::ProjectileType::k_bullet_light) continue;
        if (row.type == WeaponType::k_pistol) continue;
        ++rows;
        EXPECT_EQ(row.firing.hit_impulse.numerical_value_in(kg * m / s), shared) << row.name;
    }
    EXPECT_GT(rows, 1);
}

TEST(WeaponFamilyTest, EveryBoltRowOfATipSharesOneDamage) {
    WeaponDescription const& plain = weapon::describe(WeaponType::k_wrist_crossbow);
    WeaponDescription const& ex_tip = weapon::describe(WeaponType::k_wrist_crossbow_ex);
    int plain_rows = 0;
    int ex_rows = 0;
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (row.projectile != weapon::ProjectileType::k_bolt) continue;
        bool const is_ex = row.family == ex_tip.family;
        ++(is_ex ? ex_rows : plain_rows);
        WeaponDescription const& reference = is_ex ? ex_tip : plain;
        EXPECT_EQ(row.firing.hit_impulse.numerical_value_in(kg * m / s),
                  reference.firing.hit_impulse.numerical_value_in(kg * m / s))
            << row.name;
        if (is_ex) {
            EXPECT_EQ(blastCentreHitpoints(row.type), blastCentreHitpoints(ex_tip.type))
                << row.name;
        }
    }
    EXPECT_GT(plain_rows, 1);
    EXPECT_GT(ex_rows, 1);
}

TEST(WeaponFamilyTest, ShurikensShareTheDiscRateAndOutHitItsDirectHitRisingBySize) {
    std::array<WeaponType, 3> const shurikens = {WeaponType::k_shuriken_launcher_s,
                                                 WeaponType::k_shuriken_launcher_m,
                                                 WeaponType::k_shuriken_launcher_l};
    std::array<WeaponType, 3> const discs = {WeaponType::k_disc_launcher_s,
                                             WeaponType::k_disc_launcher_m,
                                             WeaponType::k_disc_launcher_l};
    std::optional<std::int32_t> previous;
    for (WeaponType const shuriken : shurikens) {
        WeaponDescription const& row = weapon::describe(shuriken);
        std::int32_t const damage = directImpactHitpoints(shuriken, row.launch_speed);
        for (WeaponType const disc : discs) {
            WeaponDescription const& disc_row = weapon::describe(disc);
            EXPECT_EQ(toNanos(row.cooldown), toNanos(disc_row.cooldown)) << row.name;
            EXPECT_GT(damage, directImpactHitpoints(disc, disc_row.launch_speed)) << row.name;
        }
        if (previous.has_value()) {
            EXPECT_GT(damage, *previous) << row.name;
        }
        previous = damage;
    }
}

TEST(WeaponFamilyTest, ImpalerReloadsAreEvenlySpacedRiseBySizeAndMatchTheirExTip) {
    NanosecondI64 const s = magazineReload(WeaponType::k_impaler_s);
    NanosecondI64 const medium = magazineReload(WeaponType::k_impaler_m);
    NanosecondI64 const l = magazineReload(WeaponType::k_impaler_l);
    EXPECT_LT(toNanos(s), toNanos(medium));
    EXPECT_LT(toNanos(medium), toNanos(l));
    EXPECT_EQ(toNanos(medium) - toNanos(s), toNanos(l) - toNanos(medium));
    EXPECT_EQ(toNanos(magazineReload(WeaponType::k_impaler_ex_s)), toNanos(s));
    EXPECT_EQ(toNanos(magazineReload(WeaponType::k_impaler_ex_m)), toNanos(medium));
    EXPECT_EQ(toNanos(magazineReload(WeaponType::k_impaler_ex_l)), toNanos(l));
}

}  // namespace
}  // namespace unbound
