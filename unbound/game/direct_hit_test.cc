// directImpactHitpoints against its header contract. Rows and their numbers are read from the
// weapon tables, never written as literals.
#include "unbound/game/direct_hit.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"

namespace unbound {
namespace {

using weapon::WeaponDescription;
using weapon::WeaponType;

constexpr WeaponType k_penetrating = WeaponType::k_chaingun_s;
constexpr WeaponType k_blunt = WeaponType::k_disc_launcher_s;

Speed launchSpeed(WeaponType w) { return Speed{weapon::describe(w).launch_speed}; }

bool isPenetrating(WeaponDescription const& row) {
    return row.firing.hit_impulse > MomentumF64{} && launchSpeed(row.type) > Speed{};
}

KilogramF64 bodyMass(WeaponType w) { return weapon::roundMass(w); }

std::int32_t rounded(double hitpoints) {
    return static_cast<std::int32_t>(std::llround(hitpoints));
}

TEST(DirectImpactHitpointsTest, ThePenetratingAndBluntSamplesAreOfTheirClass) {
    EXPECT_TRUE(isPenetrating(weapon::describe(k_penetrating)));
    EXPECT_FALSE(isPenetrating(weapon::describe(k_blunt)));
    EXPECT_GT(bodyMass(k_blunt), KilogramF64{});
}

TEST(DirectImpactHitpointsTest, EveryPenetratingRowAtLaunchSpeedIsItsRoundedPenetratingHit) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (!isPenetrating(row)) continue;
        EXPECT_EQ(directImpactHitpoints(row.type, launchSpeed(row.type)),
                  rounded(penetratingHitpoints(row.firing.hit_impulse)))
            << row.name;
    }
}

TEST(DirectImpactHitpointsTest, EveryBluntRowAtLaunchSpeedIsItsRoundedBluntHit) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (isPenetrating(row)) continue;
        Speed const speed = launchSpeed(row.type);
        EXPECT_EQ(directImpactHitpoints(row.type, speed),
                  rounded(bluntHitpoints(MomentumF64{bodyMass(row.type) * speed})))
            << row.name;
    }
}

TEST(DirectImpactHitpointsTest, HalfTheSpeedDealsHalfWithinRounding) {
    for (WeaponType const w : {k_penetrating, k_blunt}) {
        std::int32_t const full = directImpactHitpoints(w, launchSpeed(w));
        std::int32_t const half = directImpactHitpoints(w, launchSpeed(w) * 0.5);
        EXPECT_NEAR(2 * half, full, 1) << static_cast<int>(w);
    }
}

TEST(DirectImpactHitpointsTest, AboveLaunchSpeedExceedsTheLaunchValue) {
    for (WeaponType const w : {k_penetrating, k_blunt}) {
        EXPECT_GT(directImpactHitpoints(w, launchSpeed(w) * 2.0),
                  directImpactHitpoints(w, launchSpeed(w)))
            << static_cast<int>(w);
    }
}

TEST(DirectImpactHitpointsTest, EveryRowDealsNothingAtSpeedZero) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        EXPECT_EQ(directImpactHitpoints(row.type, Speed{}), 0) << row.name;
    }
}

TEST(DirectImpactHitpointsTest, ThereIsNoMinimumAtASpeedThatRoundsToNothing) {
    for (WeaponType const w : {k_penetrating, k_blunt}) {
        // A positive speed whose hit is a quarter of a hitpoint, by the linearity of both rules.
        std::int32_t const full = directImpactHitpoints(w, launchSpeed(w));
        ASSERT_GT(full, 0) << static_cast<int>(w);
        EXPECT_EQ(directImpactHitpoints(w, launchSpeed(w) * (0.25 / full)), 0)
            << static_cast<int>(w);
    }
}

TEST(DirectImpactHitpointsTest, ARowWhoseBodyHasNoMassDealsNothingAtAnySpeed) {
    int massless = 0;
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (isPenetrating(row) || bodyMass(row.type) > KilogramF64{}) continue;
        ++massless;
        for (Speed const speed : {launchSpeed(k_blunt), launchSpeed(k_blunt) * 100.0}) {
            EXPECT_EQ(directImpactHitpoints(row.type, speed), 0) << row.name;
        }
    }
    EXPECT_GT(massless, 0) << "the table must hold a massless row for this class to be covered";
}

TEST(DirectImpactHitpointsTest, IsNonDecreasingInSpeedForEachClass) {
    for (WeaponType const w : {k_penetrating, k_blunt}) {
        std::int32_t last = 0;
        for (int i = 0; i <= 400; ++i) {
            std::int32_t const hp = directImpactHitpoints(w, launchSpeed(w) * (i / 200.0));
            EXPECT_GE(hp, last) << static_cast<int>(w) << " step " << i;
            last = hp;
        }
    }
}

TEST(DirectImpactHitpointsTest, DiscLauncherBluntHitReadsTheWeaponsRoundMass) {
    for (WeaponType const w : {WeaponType::k_disc_launcher_s, WeaponType::k_disc_launcher_m,
                               WeaponType::k_disc_launcher_l}) {
        ASSERT_FALSE(isPenetrating(weapon::describe(w))) << static_cast<int>(w);
        for (double const scale : {0.25, 1.0, 1.5}) {
            Speed const v = launchSpeed(w) * scale;
            EXPECT_EQ(directImpactHitpoints(w, v),
                      rounded(bluntHitpoints(MomentumF64{weapon::roundMass(w) * v})))
                << static_cast<int>(w) << " at " << scale;
        }
    }
}

TEST(DirectImpactHitpointsTest, HeavierDiscRoundsHitAtLeastAsHardAtOneSpeed) {
    Speed const v = launchSpeed(WeaponType::k_disc_launcher_s);
    std::int32_t const s_hp = directImpactHitpoints(WeaponType::k_disc_launcher_s, v);
    std::int32_t const m_hp = directImpactHitpoints(WeaponType::k_disc_launcher_m, v);
    std::int32_t const l_hp = directImpactHitpoints(WeaponType::k_disc_launcher_l, v);
    EXPECT_GE(m_hp, s_hp);
    EXPECT_GE(l_hp, m_hp);
    EXPECT_GT(l_hp, s_hp);
    Speed const slow = v * 0.1;
    EXPECT_GE(directImpactHitpoints(WeaponType::k_disc_launcher_m, slow),
              directImpactHitpoints(WeaponType::k_disc_launcher_s, slow));
    EXPECT_GE(directImpactHitpoints(WeaponType::k_disc_launcher_l, slow),
              directImpactHitpoints(WeaponType::k_disc_launcher_m, slow));
}

TEST(DirectImpactHitpointsTest, PenetratingRowsIgnoreTheRoundMass) {
    int checked = 0;
    for (WeaponType const w : {WeaponType::k_shuriken_launcher_s, WeaponType::k_shuriken_launcher_m,
                               WeaponType::k_shuriken_launcher_l, WeaponType::k_chaingun_s,
                               WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        WeaponDescription const& row = weapon::describe(w);
        if (!isPenetrating(row)) continue;
        for (double const scale : {0.5, 1.0}) {
            Speed const v = launchSpeed(w) * scale;
            EXPECT_EQ(directImpactHitpoints(w, v),
                      rounded(penetratingHitpoints(row.firing.hit_impulse * scale)))
                << row.name << " at " << scale;
        }
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound
