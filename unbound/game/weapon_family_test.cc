/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The weapon family rule: rows firing the same projectile deal the same damage, and sizes differ
// by rate or amount. Every check walks the tables and compares rows, never literals.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponDescription;
using weapon::WeaponType;

constexpr std::string_view k_plain_family = "impaler";
constexpr std::string_view k_ex_tip_family = "imploder";

/// The rows of `family` in table order, which runs from small to large.
std::vector<WeaponDescription> rowsOf(std::string_view family) {
    std::vector<WeaponDescription> rows;
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (row.family == family) rows.push_back(row);
    }
    return rows;
}

std::int32_t directHitAtLaunch(WeaponDescription const& row) {
    return static_cast<std::int32_t>(std::llround(nominalDirectHitDemand(row.type)));
}

TEST(WeaponFamilyTest, EveryBulletRowButTheMagazineSidearmsSharesOneHitYield) {
    std::optional<double> shared;
    int rows = 0;
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (row.projectile != weapon::ProjectileType::k_bullet_light) continue;
        if (row.type == WeaponType::k_pistol || row.type == WeaponType::k_revolver) continue;
        ++rows;
        if (!shared) shared = row.firing.hit_yield;
        EXPECT_DOUBLE_EQ(row.firing.hit_yield, *shared) << row.name;
    }
    EXPECT_GT(rows, 1);
}

TEST(WeaponFamilyTest, EveryPlainBoltRowSharesOneHitYieldAndNoBlast) {
    WeaponDescription const reference = weapon::describe(WeaponType::k_impaler_xs);
    int rows = 0;
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (row.projectile != weapon::ProjectileType::k_bolt || row.family == k_ex_tip_family) {
            continue;
        }
        ++rows;
        EXPECT_EQ(row.family, k_plain_family) << row.name;
        EXPECT_DOUBLE_EQ(row.firing.hit_yield, reference.firing.hit_yield) << row.name;
        EXPECT_EQ(extension<weapon::Explosion>(row.type), nullptr) << row.name;
    }
    EXPECT_GT(rows, 1);
}

// Among the rows that explode, exactly the imploders also hit directly: they carry a
// hit_yield, every other exploding row pushes and blasts only.
TEST(WeaponFamilyTest, AmongExplodingRowsExactlyTheExTipCrossbowsCarryAHitYield) {
    int ex_tip_rows = 0;
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (extension<weapon::Explosion>(row.type) == nullptr) continue;
        bool const ex_tip = row.type == WeaponType::k_imploder_xs || row.family == k_ex_tip_family;
        if (ex_tip) {
            ++ex_tip_rows;
            EXPECT_GT(row.firing.hit_yield, 0.0) << row.name;
        } else {
            EXPECT_EQ(row.firing.hit_yield, 0.0) << row.name;
        }
    }
    EXPECT_GT(ex_tip_rows, 1);
}

TEST(WeaponFamilyTest, EveryExTipRowSharesOneHitYieldAndOneBlastCentre) {
    WeaponDescription const reference = weapon::describe(WeaponType::k_imploder_xs);
    std::vector<WeaponDescription> const rows = rowsOf(k_ex_tip_family);
    EXPECT_GT(rows.size(), 1U);
    EXPECT_GT(blastCentreHitpoints(reference.type), 0.0);
    for (WeaponDescription const& row : rows) {
        EXPECT_EQ(row.projectile, weapon::ProjectileType::k_bolt) << row.name;
        EXPECT_DOUBLE_EQ(row.firing.hit_yield, reference.firing.hit_yield) << row.name;
        EXPECT_EQ(blastCentreHitpoints(row.type), blastCentreHitpoints(reference.type)) << row.name;
    }
}

TEST(WeaponFamilyTest, ShurikensShareTheDiscRateAndOutHitItsDirectHitRisingBySize) {
    std::vector<WeaponDescription> const discs = rowsOf("disc_launcher");
    std::vector<WeaponDescription> const shurikens = rowsOf("shuriken_launcher");
    ASSERT_FALSE(discs.empty());
    ASSERT_GT(shurikens.size(), 1U);
    std::optional<std::int32_t> previous;
    for (WeaponDescription const& row : shurikens) {
        for (WeaponDescription const& disc : discs) {
            EXPECT_EQ(toNanos(row.cooldown), toNanos(disc.cooldown)) << row.name;
            EXPECT_GT(directHitAtLaunch(row), directHitAtLaunch(disc)) << row.name;
        }
        if (previous) {
            EXPECT_GT(directHitAtLaunch(row), *previous) << row.name;
        }
        previous = directHitAtLaunch(row);
    }
}

TEST(WeaponFamilyTest, ImpalerReloadsAreEvenlySpacedAndRiseBySize) {
    std::vector<std::int64_t> reloads;
    for (WeaponDescription const& row : rowsOf(k_plain_family)) {
        if (row.category == weapon::WeaponCategoryType::k_side_arm) continue;
        reloads.push_back(toNanos(magazineReload(row.type)));
    }
    ASSERT_GT(reloads.size(), 2U);
    std::int64_t const step = reloads[1] - reloads[0];
    EXPECT_GT(step, 0);
    for (std::size_t i = 1; i < reloads.size(); ++i) {
        EXPECT_EQ(reloads[i] - reloads[i - 1], step) << i;
    }
}

TEST(WeaponFamilyTest, EveryExTipRowReloadsLikeThePlainRowOfItsCategory) {
    std::size_t pairs = 0;
    std::vector<WeaponDescription> const ex_tips = rowsOf(k_ex_tip_family);
    for (WeaponDescription const& ex_tip : ex_tips) {
        for (WeaponDescription const& plain : rowsOf(k_plain_family)) {
            if (plain.category != ex_tip.category) continue;
            ++pairs;
            EXPECT_EQ(toNanos(magazineReload(ex_tip.type)), toNanos(magazineReload(plain.type)))
                << ex_tip.name;
        }
    }
    EXPECT_EQ(pairs, ex_tips.size());
}

}  // namespace
}  // namespace unbound
