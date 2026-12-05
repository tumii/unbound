/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/rubber_patch.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// rubberPatchActive's open window (spawn, spawn + lifetime) and rubberPatchRadius against the row.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_spawn_ns = 7'000'000'000;

RubberPatch patchOf(weapon::WeaponType w) {
    RubberPatch p;
    p.source_weapon = w;
    p.spawn_tick = tickFromNanos(k_spawn_ns);
    return p;
}

RubberPatch patch() { return patchOf(weapon::WeaponType::k_grenade_impact_rubber); }

TickPoint at(std::int64_t offset_ns) { return tickFromNanos(k_spawn_ns + offset_ns); }

std::int64_t lifetimeNs() { return k_rubber_patch_lifetime_ns.numerical_value_in(ns); }

TEST(RubberPatchActiveTest, InactiveAtItsSpawnTick) {
    EXPECT_FALSE(rubberPatchActive(patch(), at(0)));
}

TEST(RubberPatchActiveTest, ActiveFromTheNextTick) {
    EXPECT_TRUE(rubberPatchActive(patch(), at(k_physics_tick_ns)));
}

TEST(RubberPatchActiveTest, ActiveOneTickBeforeItsLifetimeEnds) {
    EXPECT_TRUE(rubberPatchActive(patch(), at(lifetimeNs() - k_physics_tick_ns)));
}

TEST(RubberPatchActiveTest, InactiveAtAndAfterItsLifetime) {
    EXPECT_FALSE(rubberPatchActive(patch(), at(lifetimeNs())));
    EXPECT_FALSE(rubberPatchActive(patch(), at(lifetimeNs() + k_physics_tick_ns)));
}

TEST(RubberPatchActiveTest, InactiveBeforeItsSpawn) {
    EXPECT_FALSE(rubberPatchActive(patch(), at(-k_physics_tick_ns)));
}

TEST(RubberPatchRadiusTest, IsTheSourceRowsBlastRadiusForEveryRubberRow) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.payload != weapon::PayloadType::k_rubber) continue;
        weapon::Explosion const* const blast = extension<weapon::Explosion>(d.type);
        ASSERT_NE(blast, nullptr) << d.name;
        EXPECT_QUANTITY_EQ(rubberPatchRadius(patchOf(d.type)), blast->radius) << d.name;
    }
}

}  // namespace
}  // namespace unbound
