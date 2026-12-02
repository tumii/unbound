/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// action_gate.hpp's bucklerDeployGate, meleeGate and fireGate, from the header: every energy cost,
// cooldown and reload is read from the weapon tables, never written as a literal.
#include "src/unbound/physics/action_gate.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

TickPoint const k_now = tickFromNanos(1000 * k_physics_tick_ns);
constexpr auto k_melee = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr auto k_side = static_cast<std::size_t>(InventorySlot::k_weapon_1);
constexpr auto k_other = static_cast<std::size_t>(InventorySlot::k_weapon_2);

// A medium with `melee` in the melee slot, `side` in slot 1 (current), a disc launcher in slot 2,
// a full pool and no timers.
PlayerState agent(WeaponType melee, WeaponType side = WeaponType::k_pistol) {
    PlayerState p;
    p.spawn.suit_type = suit::SuitType::k_medium;
    p.spawn.loadout.weapons[k_melee] = melee;
    p.spawn.loadout.weapons[k_side] = side;
    p.spawn.loadout.weapons[k_other] = WeaponType::k_disc_launcher_m;
    p.live.slots.current = static_cast<std::uint8_t>(k_side);
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    return p;
}

// The smallest pool the buckler's meleeGate can pass with: positive and covering its cost.
std::int32_t bucklerMinEnergy() { return std::max(1, meleeOf(WeaponType::k_buckler).energy_cost); }

// --- bucklerDeployGate ---

TEST(BucklerDeployGateTest, ANonBucklerMeleeWeaponPassesAtAnEmptyPool) {
    for (WeaponType const w :
         {WeaponType::k_sword, WeaponType::k_shock_baton, WeaponType::k_speed_lance}) {
        EXPECT_TRUE(bucklerDeployGate(agent(w), 0, k_now)) << static_cast<int>(w);
    }
}

TEST(BucklerDeployGateTest, TheBucklerNeedsAPositivePool) {
    PlayerState const p = agent(WeaponType::k_buckler);
    EXPECT_FALSE(bucklerDeployGate(p, 0, k_now));
    EXPECT_FALSE(bucklerDeployGate(p, -1, k_now));
    EXPECT_TRUE(bucklerDeployGate(p, 1, k_now));
}

TEST(BucklerDeployGateTest, ACurrentPistolMagazineChangeRefusesIt) {
    PlayerState p = agent(WeaponType::k_buckler, WeaponType::k_pistol);
    ASSERT_GT(magazineReload(WeaponType::k_pistol), 0 * ns);
    p.live.slots.magazine_reload_remaining[k_side] = magazineReload(WeaponType::k_pistol);
    EXPECT_FALSE(bucklerDeployGate(p, p.live.vitals.energy, k_now));
}

TEST(BucklerDeployGateTest, ACurrentShotgunBreakRefusesIt) {
    PlayerState p = agent(WeaponType::k_buckler, WeaponType::k_shotgun);
    ASSERT_GT(weapon::describe(WeaponType::k_shotgun).cooldown, 0 * ns);
    p.live.slots.cooldown_remaining[k_side] = weapon::describe(WeaponType::k_shotgun).cooldown;
    EXPECT_FALSE(bucklerDeployGate(p, p.live.vitals.energy, k_now));
}

TEST(BucklerDeployGateTest, APistolReloadOnANonCurrentSlotDoesNotRefuseIt) {
    PlayerState p = agent(WeaponType::k_buckler, WeaponType::k_pistol);
    p.live.slots.magazine_reload_remaining[k_side] = magazineReload(WeaponType::k_pistol);
    p.live.slots.current = static_cast<std::uint8_t>(k_other);
    EXPECT_TRUE(bucklerDeployGate(p, p.live.vitals.energy, k_now));
}

TEST(BucklerDeployGateTest, ASlotSwitchInProgressDoesNotRefuseIt) {
    PlayerState p = agent(WeaponType::k_buckler, WeaponType::k_pistol);
    p.live.slots.magazine_reload_remaining[k_side] = magazineReload(WeaponType::k_pistol);
    p.live.slots.switched_at = k_now;
    EXPECT_TRUE(bucklerDeployGate(p, p.live.vitals.energy, k_now));
}

// --- meleeGate ---

TEST(MeleeGateTest, TheSwordPassesOffCooldownAtAnyPool) {
    PlayerState p = agent(WeaponType::k_sword);
    p.live.vitals.energy = 0;
    EXPECT_TRUE(meleeGate(p, 0 * ns, k_now));
    EXPECT_TRUE(meleeGate(p, -1 * ns, k_now));
    EXPECT_FALSE(meleeGate(p, 1 * ns, k_now));
}

TEST(MeleeGateTest, TheShockBatonNeedsItsCost) {
    std::int32_t const cost = meleeOf(WeaponType::k_shock_baton).energy_cost;
    ASSERT_GT(cost, 0);
    PlayerState p = agent(WeaponType::k_shock_baton);
    p.live.vitals.energy = cost - 1;
    EXPECT_FALSE(meleeGate(p, 0 * ns, k_now));
    p.live.vitals.energy = cost;
    EXPECT_TRUE(meleeGate(p, 0 * ns, k_now));
    EXPECT_FALSE(meleeGate(p, 1 * ns, k_now));
}

TEST(MeleeGateTest, TheBucklerOffCooldownIsRefusedAtAnEmptyPool) {
    PlayerState p = agent(WeaponType::k_buckler);
    p.live.vitals.energy = 0;
    EXPECT_FALSE(meleeGate(p, 0 * ns, k_now));
    p.live.vitals.energy = bucklerMinEnergy();
    EXPECT_TRUE(meleeGate(p, 0 * ns, k_now));
}

TEST(MeleeGateTest, TheBucklerIsRefusedDuringACurrentSideArmReload) {
    PlayerState p = agent(WeaponType::k_buckler, WeaponType::k_pistol);
    p.live.slots.magazine_reload_remaining[k_side] = magazineReload(WeaponType::k_pistol);
    EXPECT_FALSE(meleeGate(p, 0 * ns, k_now));
}

// --- fireGate ---

TEST(FireGateTest, AllInputsOpenPasses) { EXPECT_TRUE(fireGate(FireGateInputs{})); }

TEST(FireGateTest, AWeaponFiringNoRoundsIsRefused) {
    FireGateInputs in;
    in.fires_rounds = false;
    EXPECT_FALSE(fireGate(in));
}

}  // namespace
}  // namespace unbound
