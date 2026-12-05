/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/weapon/drawn_weapon_parts.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"

// Smoke test through stepWorld and the pure animation functions the renderers draw with: an agent
// holds fire on a chaingun from rest, and on every tick a round leaves, the drawn barrel ring
// (chaingunSpinAngle on the produced state and the folded presentation) has a barrel on the
// muzzle that round left from.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)
using weapon::WeaponType;

constexpr std::uint64_t k_id = 3;

GameMap flatFloor() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

// A grounded `suit` at rest with full energy and armour, `w` equipped in `slot` and nothing else
// numbered.
PlayerState shooter(suit::SuitType suit, InventorySlot slot, WeaponType w) {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.grounded = true;
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        p.spawn.loadout.weapons[static_cast<std::size_t>(s)] = WeaponType::k_none;
    }
    auto const i = static_cast<std::size_t>(slot);
    p.spawn.loadout.weapons[i] = w;
    p.live.slots.magazine_rounds[i] = magazineRounds(w);
    p.live.slots.current = static_cast<std::uint8_t>(slot);
    return p;
}

PlayerState const* findAgent(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == k_id) return &a;
    }
    return nullptr;
}

// True when one of the drawn barrels of `agent`'s current chaingun at `spin_rad` has its axis
// within 1 mm of `point` and `point` along its length.
bool aBarrelOn(PlayerState const& agent, WeaponAim const& aim, double spin_rad,
               Vec3<Length> const& point) {
    auto const slot = static_cast<InventorySlot>(agent.live.slots.current);
    WeaponType const w = agent.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    WeaponPartPoses const poses =
        weaponPartPoses(firingWeaponPose(agent, aim, slot), w, spin_rad, 0.0, 0.0,
                        carrierClass(agent.spawn.suit_type, agent.spawn.loadout.weapons, slot));
    std::span<WeaponPart const> const parts = weaponParts(w);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (!parts[i].spins) continue;
        WeaponBoxPose const& barrel = poses.parts[i].pose;
        Vec3<Length> const rel = point - barrel.center;
        Length const along = dot(rel, barrel.forward);
        Length const off_axis = magnitude(rel - barrel.forward * along);
        if (off_axis <= 1.0 * mm && abs(along) <= barrel.half_extents.z + 1e-6 * mm) return true;
    }
    return false;
}

// Holds fire for one second from rest; returns how many of the agent's rounds left with a drawn
// barrel on their muzzle, and fails for each that did not.
int holdFireAndCheck(PlayerState const& start, int* shots) {
    GameMap const map = flatFloor();
    WorldState world;
    world.agents = {start};
    world.rules.constraint = freeHeading();
    WorldPresentation folded;
    int on_barrel = 0;
    *shots = 0;
    for (int t = 0; t < 100; ++t) {
        PlayerInputState in;
        in.controls.fire_held = true;
        in.intents.fire_pressed = t == 0;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t + 1) * k_physics_tick_ns);
        WorldInput input;
        input.agent_inputs.push_back(in);
        WorldState const before = world;
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        folded = foldWorldPresentation(folded, before, world, events);
        PlayerState const* me = findAgent(world);
        if (me == nullptr) {
            ADD_FAILURE() << "the shooter left the world at tick " << t;
            return on_barrel;
        }
        AgentPresentation const presentation = presentationOf(folded, k_id);
        WeaponAim const aim = weaponAimOf(*me);
        auto const slot = static_cast<InventorySlot>(me->live.slots.current);
        for (FireEvent const& fire : events.fires) {
            if (fire.owner != k_id) continue;
            ++*shots;
            double const spin = chaingunSpinAngle(*me, presentation, slot, world.tick);
            Vec3<Length> const muzzle = muzzlePoint(*me, aim, fire.projectile_id & 0xFFFFFFFFU);
            if (aBarrelOn(*me, aim, spin, muzzle)) {
                ++on_barrel;
            } else {
                ADD_FAILURE() << "tick " << t << ": round " << (fire.projectile_id & 0xFFFFFFFFU)
                              << " left between barrels (spin " << spin << ")";
            }
        }
    }
    return on_barrel;
}

TEST(ChaingunBarrelSmokeTest, AMediumHoldingFireOnChaingunSHasABarrelOnTheMuzzleAtEveryShot) {
    int shots = 0;
    int const on_barrel = holdFireAndCheck(
        shooter(suit::SuitType::k_medium, InventorySlot::k_weapon_2, WeaponType::k_chaingun_s),
        &shots);
    EXPECT_GE(shots, 10);
    EXPECT_EQ(on_barrel, shots);
}

TEST(ChaingunBarrelSmokeTest, AHeavyHoldingFireOnChaingunLHasABarrelOnEachClustersMuzzle) {
    int shots = 0;
    int const on_barrel = holdFireAndCheck(
        shooter(suit::SuitType::k_heavy, InventorySlot::k_weapon_4, WeaponType::k_chaingun_l),
        &shots);
    // Both clusters fire (consecutive rounds alternate muzzles).
    EXPECT_GE(shots, 2);
    EXPECT_EQ(on_barrel, shots);
}

}  // namespace
}  // namespace unbound
