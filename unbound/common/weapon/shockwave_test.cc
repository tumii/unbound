/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The boom blaster's tables as weapon/shockwave.hpp and weapon_table.hpp state them: the Shockwave
// rows, the shockwave and shotgun pellet patterns, fireEnergyCost and pelletMix.

#include "unbound/common/weapon/shockwave.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

#include "gtest/gtest.h"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::size_t k_weapon_count = static_cast<std::size_t>(WeaponType::k_count);

double angleDeg(ShotgunPelletMix m) {
    return std::atan2(m.up_mix, m.right_mix) * 180.0 / std::numbers::pi;
}

double wrapDeg(double a) {
    while (a < 0.0) a += 360.0;
    while (a >= 360.0) a -= 360.0;
    return a;
}

TEST(ShockwaveTableTest, ExactlyShockwaveBodiesHaveARowWithSevenPellets) {
    for (std::size_t i = 0; i < k_weapon_count; ++i) {
        auto const w = static_cast<WeaponType>(i);
        bool const body = weapon::projectile(w) == weapon::ProjectileType::k_shockwave;
        EXPECT_EQ(hasExtension<weapon::Shockwave>(w), body) << weapon::name(w);
        if (body) EXPECT_EQ(weapon::describe(w).firing.pellets, 7U) << weapon::name(w);
    }
    EXPECT_TRUE(hasExtension<weapon::Shockwave>(WeaponType::k_boom_blaster));
}

TEST(ShockwaveTableTest, BoomBlasterLaunchesAtTheCsvSpeed) {
    // 250 km/h is the guidance CSV's launch speed (a documented contract number).
    EXPECT_QUANTITY_NEAR(250.0 * km / h, weapon::describe(WeaponType::k_boom_blaster).launch_speed,
                         1.0 * mm / s);
}

TEST(ShockwaveTableTest, RowsAreConsistentAndRangeIsLaunchSpeedTimesLifetime) {
    for (auto const& e : weapon::k_shockwave_extensions) {
        weapon::Shockwave const& w = e.value;
        EXPECT_GT(w.start_radius, 0.0 * mm);
        EXPECT_LT(w.start_radius, w.end_radius);
        EXPECT_GT(w.range, 0.0 * mm);
        EXPECT_GT(w.peak_impulse, 0.0 * kg * mm / s);
        EXPECT_GE(w.recoil_impulse, 0.0 * kg * mm / s);
        EXPECT_GE(w.energy_cost, 0);
        double const flown_mm =
            static_cast<double>(weapon::describe(e.key).launch_speed.numerical_value_in(mm / s)) *
            static_cast<double>(weapon::describe(e.key).lifetime.numerical_value_in(ns)) / 1e9;
        EXPECT_QUANTITY_NEAR(w.range, flown_mm * mm, 1.0 * mm);
    }
}

TEST(ShockwaveTableTest, EndRadiusMeetsTheGapFreeCondition) {
    EXPECT_GT(weapon::k_shockwave_gap_free_factor, 1.0 / std::sqrt(3.0));
    for (auto const& e : weapon::k_shockwave_extensions) {
        EXPECT_GE(e.value.end_radius, weapon::k_shockwave_gap_free_factor *
                                          weapon::k_shockwave_ring_tan * e.value.range);
    }
}

TEST(ShockwavePatternTest, CentreThenSixRingEntriesSixtyDegreesApartTurnedFifteen) {
    ASSERT_EQ(weapon::k_shockwave_pattern.size(), 7U);
    EXPECT_EQ(weapon::k_shockwave_pattern[0].right_mix, 0.0);
    EXPECT_EQ(weapon::k_shockwave_pattern[0].up_mix, 0.0);
    for (std::size_t k = 1; k < 7; ++k) {
        ShotgunPelletMix const m = weapon::k_shockwave_pattern[k];
        EXPECT_NEAR(std::hypot(m.right_mix, m.up_mix), weapon::k_shockwave_ring_tan, 1e-9) << k;
        double const expected = wrapDeg(15.0 + static_cast<double>(k - 1) * 60.0);
        EXPECT_NEAR(wrapDeg(angleDeg(m)), expected, 1e-6) << k;
    }
}

TEST(ShockwavePatternTest, EveryUpMixIsDistinct) {
    for (std::size_t i = 0; i < 7; ++i) {
        for (std::size_t j = i + 1; j < 7; ++j) {
            EXPECT_NE(weapon::k_shockwave_pattern[i].up_mix, weapon::k_shockwave_pattern[j].up_mix)
                << i << " " << j;
        }
    }
}

TEST(FireEnergyCostTest, IsTheRowsCostForShockwaveWeaponsAndZeroOtherwise) {
    for (std::size_t i = 0; i < k_weapon_count; ++i) {
        auto const w = static_cast<WeaponType>(i);
        weapon::Shockwave const* const row = extension<weapon::Shockwave>(w);
        EXPECT_EQ(weapon::fireEnergyCost(w), row != nullptr ? row->energy_cost : 0)
            << weapon::name(w);
    }
    EXPECT_GT(weapon::fireEnergyCost(WeaponType::k_boom_blaster), 0);
}

TEST(PelletMixTest, ShotgunAndBoomBlasterFollowTheirPatternsAndEverythingElseIsZero) {
    for (std::size_t k = 0; k < k_shotgun_pattern.size(); ++k) {
        EXPECT_EQ(pelletMix(WeaponType::k_shotgun, k).right_mix, k_shotgun_pattern[k].right_mix);
        EXPECT_EQ(pelletMix(WeaponType::k_shotgun, k).up_mix, k_shotgun_pattern[k].up_mix);
    }
    for (std::size_t k = 0; k < weapon::k_shockwave_pattern.size(); ++k) {
        ShotgunPelletMix const m = pelletMix(WeaponType::k_boom_blaster, k);
        EXPECT_EQ(m.right_mix, weapon::k_shockwave_pattern[k].right_mix);
        EXPECT_EQ(m.up_mix, weapon::k_shockwave_pattern[k].up_mix);
    }
    for (auto const& [w, past_end] :
         {std::pair{WeaponType::k_shotgun, k_shotgun_pattern.size()},
          std::pair{WeaponType::k_boom_blaster, weapon::k_shockwave_pattern.size()}}) {
        ShotgunPelletMix const past = pelletMix(w, past_end);
        EXPECT_EQ(past.right_mix, 0.0);
        EXPECT_EQ(past.up_mix, 0.0);
    }
    for (std::size_t i = 0; i < k_weapon_count; ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (w == WeaponType::k_shotgun || hasExtension<weapon::Shockwave>(w)) continue;
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_EQ(pelletMix(w, k).right_mix, 0.0) << weapon::name(w);
            EXPECT_EQ(pelletMix(w, k).up_mix, 0.0) << weapon::name(w);
        }
    }
}

TEST(ShotgunPatternTest, NoRingPelletHasAZeroUpMix) {
    for (std::size_t k = 1; k < k_shotgun_pattern.size(); ++k) {
        EXPECT_NE(k_shotgun_pattern[k].up_mix, 0.0) << k;
    }
}

TEST(ShotgunPatternTest, CentreAndAnEvenRingWhoseMeanIsTheAim) {
    EXPECT_EQ(k_shotgun_pattern[0].right_mix, 0.0);
    EXPECT_EQ(k_shotgun_pattern[0].up_mix, 0.0);
    double right = 0.0;
    double up = 0.0;
    for (std::size_t k = 0; k < k_shotgun_pattern.size(); ++k) {
        right += k_shotgun_pattern[k].right_mix;
        up += k_shotgun_pattern[k].up_mix;
        if (k == 0) continue;
        EXPECT_NEAR(std::hypot(k_shotgun_pattern[k].right_mix, k_shotgun_pattern[k].up_mix),
                    k_shotgun_ring_tan, 1e-6)
            << k;
        if (k >= 2) {
            double const step =
                wrapDeg(angleDeg(k_shotgun_pattern[k]) - angleDeg(k_shotgun_pattern[k - 1]));
            double const ring_pellets = static_cast<double>(k_shotgun_pattern.size() - 1);
            EXPECT_NEAR(step, 360.0 / ring_pellets, 1e-2) << k;
        }
    }
    double const count = static_cast<double>(k_shotgun_pattern.size());
    EXPECT_NEAR(right / count, 0.0, 1e-6);
    EXPECT_NEAR(up / count, 0.0, 1e-6);
    for (std::size_t i = 0; i < k_shotgun_pattern.size(); ++i) {
        for (std::size_t j = i + 1; j < k_shotgun_pattern.size(); ++j) {
            EXPECT_NE(k_shotgun_pattern[i].up_mix, k_shotgun_pattern[j].up_mix) << i << " " << j;
        }
    }
}

}  // namespace
}  // namespace unbound
