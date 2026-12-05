/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// weapon::roundMass against its header contract: the RoundMass row where there is one, the body's
// mass otherwise, 0 without a massive body. Masses are read from the tables, never written as
// literals.
#include "unbound/common/weapon/round_mass.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>

#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

using weapon::ProjectileType;
using weapon::roundMass;
using weapon::WeaponType;

KilogramF64 bodyMass(ProjectileType p) { return weapon::describe(p).mass; }

static_assert(roundMass(WeaponType::k_disc_launcher_l) > roundMass(WeaponType::k_disc_launcher_s),
              "roundMass is usable in a constant expression");

TEST(RoundMassTest, EveryWeaponIsItsRowOrItsBodyMass) {
    int rows = 0;
    int bodies = 0;
    for (std::size_t i = 0; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (weapon::RoundMass const* row = extension<weapon::RoundMass>(w)) {
            EXPECT_EQ(roundMass(w), row->mass) << "weapon " << i;
            ++rows;
        } else {
            EXPECT_EQ(roundMass(w), bodyMass(weapon::projectile(w))) << "weapon " << i;
            ++bodies;
        }
    }
    EXPECT_GT(rows, 0);
    EXPECT_GT(bodies, 0);
}

TEST(RoundMassTest, TheMAndLDiscAndShurikenLaunchersHaveARow) {
    for (WeaponType w : {WeaponType::k_disc_launcher_m, WeaponType::k_disc_launcher_l,
                         WeaponType::k_shuriken_launcher_m, WeaponType::k_shuriken_launcher_l}) {
        weapon::RoundMass const* row = extension<weapon::RoundMass>(w);
        ASSERT_NE(row, nullptr) << static_cast<int>(w);
        EXPECT_EQ(roundMass(w), row->mass) << static_cast<int>(w);
    }
}

TEST(RoundMassTest, FlyingRowsWithoutARowReadTheirBody) {
    for (WeaponType w :
         {WeaponType::k_disc_launcher_s, WeaponType::k_shuriken_launcher_s,
          WeaponType::k_chaingun_s, WeaponType::k_railgun, WeaponType::k_grenade_launcher_m,
          WeaponType::k_mortar, WeaponType::k_ball_launcher}) {
        EXPECT_EQ(extension<weapon::RoundMass>(w), nullptr) << static_cast<int>(w);
        EXPECT_EQ(roundMass(w), bodyMass(weapon::projectile(w))) << static_cast<int>(w);
        EXPECT_GT(roundMass(w), 0.0 * kg) << static_cast<int>(w);
    }
}

TEST(RoundMassTest, WeaponsWithoutAMassiveBodyWeighNothing) {
    for (WeaponType w : {WeaponType::k_sword, WeaponType::k_protector, WeaponType::k_grapple,
                         WeaponType::k_none}) {
        EXPECT_EQ(roundMass(w), 0.0 * kg) << static_cast<int>(w);
    }
}

TEST(RoundMassTest, DiscAndShurikenLaunchersOfOneSizeFireEqualMasses) {
    constexpr std::array<std::array<WeaponType, 2>, 3> k_sizes = {{
        {WeaponType::k_disc_launcher_s, WeaponType::k_shuriken_launcher_s},
        {WeaponType::k_disc_launcher_m, WeaponType::k_shuriken_launcher_m},
        {WeaponType::k_disc_launcher_l, WeaponType::k_shuriken_launcher_l},
    }};
    for (auto const& pair : k_sizes) {
        EXPECT_EQ(roundMass(pair[0]), roundMass(pair[1])) << static_cast<int>(pair[0]);
    }
}

TEST(RoundMassTest, RoundsGetHeavierFromSToMToL) {
    EXPECT_LT(roundMass(WeaponType::k_disc_launcher_s), roundMass(WeaponType::k_disc_launcher_m));
    EXPECT_LT(roundMass(WeaponType::k_disc_launcher_m), roundMass(WeaponType::k_disc_launcher_l));
    EXPECT_LT(roundMass(WeaponType::k_shuriken_launcher_s),
              roundMass(WeaponType::k_shuriken_launcher_m));
    EXPECT_LT(roundMass(WeaponType::k_shuriken_launcher_m),
              roundMass(WeaponType::k_shuriken_launcher_l));
}

TEST(RoundMassTest, TheSDiscRoundIsTheDiscBody) {
    EXPECT_EQ(roundMass(WeaponType::k_disc_launcher_s), bodyMass(ProjectileType::k_disc));
}

TEST(RoundMassTest, EveryLightBulletRowWeighsTheLightBulletBody) {
    int checked = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.projectile != ProjectileType::k_bullet_light) continue;
        EXPECT_EQ(roundMass(d.type), bodyMass(ProjectileType::k_bullet_light)) << d.name;
        ++checked;
    }
    EXPECT_GT(checked, 1);
}

TEST(RoundMassTest, TheRailgunRoundIsTheRailSlugBody) {
    EXPECT_EQ(roundMass(WeaponType::k_railgun), bodyMass(ProjectileType::k_rail_slug));
}

}  // namespace
}  // namespace unbound
