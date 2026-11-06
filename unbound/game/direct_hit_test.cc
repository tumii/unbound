// direct_hit.hpp against its header contract. Rows and their numbers are read from the weapon
// tables, never written as literals.
#include "unbound/game/direct_hit.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/contact.hpp"

namespace unbound {
namespace {

using weapon::WeaponDescription;
using weapon::WeaponType;

constexpr WeaponType k_with_yield = WeaponType::k_chaingun_s;
constexpr WeaponType k_without_yield = WeaponType::k_disc_launcher_s;

Speed launchSpeed(WeaponType w) { return Speed{weapon::describe(w).launch_speed}; }

KilogramF64 lightMass() { return suit::describe(suit::SuitType::k_light).mass; }

std::int32_t rounded(double hitpoints) {
    return static_cast<std::int32_t>(std::llround(hitpoints));
}

TEST(DirectHitDemandTest, TheSamplesAreOfTheirClass) {
    EXPECT_GT(weapon::describe(k_with_yield).firing.hit_yield, 0.0);
    EXPECT_EQ(weapon::describe(k_without_yield).firing.hit_yield, 0.0);
    EXPECT_GT(weapon::roundMass(k_without_yield), KilogramF64{});
}

TEST(DirectHitDemandTest, EveryRowAtLaunchSpeedOnALightIsItsContactPlusItsYield) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        Speed const v = launchSpeed(row.type);
        double const expected =
            contactHitpoints(reducedMass(weapon::roundMass(row.type), lightMass()), 0.0, v) +
            row.firing.hit_yield;
        EXPECT_DOUBLE_EQ(directHitDemand(row.type, lightMass(), v), expected) << row.name;
        EXPECT_EQ(directImpactHitpoints(row.type, lightMass(), v), rounded(expected)) << row.name;
    }
}

TEST(DirectHitDemandTest, AnImmovableTargetUsesTheRoundMass) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        Speed const v = launchSpeed(row.type);
        EXPECT_DOUBLE_EQ(
            directHitDemand(row.type, std::nullopt, v),
            contactHitpoints(weapon::roundMass(row.type), 0.0, v) + row.firing.hit_yield)
            << row.name;
    }
}

TEST(DirectHitDemandTest, EveryRowDealsItsYieldAloneAtSpeedZero) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        EXPECT_DOUBLE_EQ(directHitDemand(row.type, lightMass(), Speed{}), row.firing.hit_yield)
            << row.name;
    }
}

TEST(DirectHitDemandTest, IsNonDecreasingInSpeedForEachClass) {
    for (WeaponType const w : {k_with_yield, k_without_yield}) {
        double last = 0.0;
        for (int i = 0; i <= 400; ++i) {
            double const hp = directHitDemand(w, lightMass(), launchSpeed(w) * (i / 200.0));
            EXPECT_GE(hp, last) << static_cast<int>(w) << " step " << i;
            last = hp;
        }
    }
}

TEST(DirectHitDemandTest, HeavierDiscRoundsHitAtLeastAsHardAtOneSpeed) {
    Speed const v = launchSpeed(WeaponType::k_disc_launcher_s);
    double const s_hp = directHitDemand(WeaponType::k_disc_launcher_s, lightMass(), v);
    double const m_hp = directHitDemand(WeaponType::k_disc_launcher_m, lightMass(), v);
    double const l_hp = directHitDemand(WeaponType::k_disc_launcher_l, lightMass(), v);
    EXPECT_GE(m_hp, s_hp);
    EXPECT_GE(l_hp, m_hp);
    EXPECT_GT(l_hp, s_hp);
}

}  // namespace
}  // namespace unbound
