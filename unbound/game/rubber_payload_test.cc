/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <span>
#include <string>

#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/loadout_stats.hpp"
#include "unbound/game/rubber_patch.hpp"

// The rubber payload's table relations: a row on every chassis that flies and fuses like the
// chassis' explosive row, a blast with no push and no damage, and the readout line.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::PayloadType;
using weapon::WeaponType;

TEST(RubberPayloadTest, ArmThrowPayloadsAreExplosiveImpulseShockRubberInThatOrder) {
    std::span<PayloadType const> const payloads = armThrowPayloads();
    ASSERT_EQ(payloads.size(), 4U);
    EXPECT_EQ(payloads[0], PayloadType::k_explosive);
    EXPECT_EQ(payloads[1], PayloadType::k_impulse);
    EXPECT_EQ(payloads[2], PayloadType::k_shock);
    EXPECT_EQ(payloads[3], PayloadType::k_rubber);
}

TEST(RubberPayloadTest, EveryChassisHasARubberRowThatFliesLikeItsExplosiveRow) {
    for (weapon::ImpactBehavior const b : armThrowBehaviors()) {
        WeaponType const rubber = weapon::armThrowWeapon(b, PayloadType::k_rubber);
        WeaponType const explosive = weapon::armThrowWeapon(b, PayloadType::k_explosive);
        ASSERT_NE(rubber, WeaponType::k_none) << weapon::name(b);
        weapon::WeaponDescription const& r = weapon::describe(rubber);
        weapon::WeaponDescription const& e = weapon::describe(explosive);
        EXPECT_EQ(r.payload, PayloadType::k_rubber);
        EXPECT_EQ(r.behavior, e.behavior) << r.name;
        EXPECT_EQ(r.projectile, e.projectile) << r.name;
        EXPECT_EQ(r.category, e.category) << r.name;
        EXPECT_EQ(r.cooldown, e.cooldown) << r.name;
        EXPECT_EQ(r.launch_speed, e.launch_speed) << r.name;
        EXPECT_EQ(r.lifetime, e.lifetime) << r.name;
        EXPECT_TRUE(weapon::isArmThrowable(rubber)) << r.name;
    }
}

TEST(RubberPayloadTest, EveryRubberRowFusesLikeItsExplosiveRow) {
    for (weapon::ImpactBehavior const b : armThrowBehaviors()) {
        WeaponType const rubber = weapon::armThrowWeapon(b, PayloadType::k_rubber);
        WeaponType const explosive = weapon::armThrowWeapon(b, PayloadType::k_explosive);
        weapon::Fuse const* const rf = extension<weapon::Fuse>(rubber);
        weapon::Fuse const* const ef = extension<weapon::Fuse>(explosive);
        ASSERT_EQ(rf == nullptr, ef == nullptr) << weapon::name(rubber);
        if (rf == nullptr) continue;
        EXPECT_EQ(rf->bounce_window, ef->bounce_window) << weapon::name(rubber);
        EXPECT_EQ(rf->arm_delay, ef->arm_delay) << weapon::name(rubber);
        EXPECT_EQ(rf->fuse_after_impact, ef->fuse_after_impact) << weapon::name(rubber);
        EXPECT_EQ(rf->hard_fuse, ef->hard_fuse) << weapon::name(rubber);
        EXPECT_EQ(rf->proximity_radius, ef->proximity_radius) << weapon::name(rubber);
    }
}

TEST(RubberPayloadTest, EveryRubberThrowableBurstsWithNoPushAndNoDamage) {
    int rows = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (!weapon::isArmThrowable(d.type) || d.payload != PayloadType::k_rubber) continue;
        ++rows;
        weapon::Explosion const* const blast = extension<weapon::Explosion>(d.type);
        ASSERT_NE(blast, nullptr) << d.name;
        EXPECT_GT(blast->radius, 0.0 * mm) << d.name;
        EXPECT_EQ(blast->peak_impulse, 0.0 * kg * mm / s) << d.name;
        EXPECT_EQ(blast->blast_yield, 0.0) << d.name;
    }
    EXPECT_EQ(rows, static_cast<int>(armThrowBehaviors().size()));
}

TEST(RubberPayloadTest, ArmThrowFromNamesGivesTheChassisRubberRow) {
    for (weapon::ImpactBehavior const b : armThrowBehaviors()) {
        EXPECT_EQ(armThrowFromNames(weapon::name(b), "rubber"),
                  weapon::armThrowWeapon(b, PayloadType::k_rubber))
            << weapon::name(b);
    }
}

TEST(RubberPayloadTest, DescriptionIsTheDocumentedLineWithTheLifetimeConstant) {
    double const seconds =
        static_cast<double>(k_rubber_patch_lifetime_ns.numerical_value_in(ns)) / 1e9;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", seconds);
    std::string t = buf;
    if (t.size() > 2 && t.substr(t.size() - 2) == ".0") t.resize(t.size() - 2);
    EXPECT_EQ(grenadePayloadDescription(PayloadType::k_rubber),
              "Rubber: no damage or push; for " + t +
                  " s every surface within its splash that faces the burst returns a bounce at "
                  "full speed and deals no landing damage.");
}

}  // namespace
}  // namespace unbound
