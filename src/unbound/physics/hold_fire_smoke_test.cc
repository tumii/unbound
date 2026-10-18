// Smoke scenario, through stepWorld as the app runs it: two agents on a flat floor, the shooter
// of each suit fires one gun of every hold class it has (side arm, small, medium, the heavy's large
// carrier, the railgun on the arm) aimed 80 degrees down, level and 80 degrees up. The round's
// first position is the muzzle of the gun as drawn (`heldWeaponPose`) at that tick.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <set>
#include <string>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 5;
constexpr std::uint64_t k_bystander = 9;

Vec3<Length> asLength(Vec3Point<ExactLength> const& p) { return Vec3<Length>{p.x, p.y, p.z}; }

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

PlayerState makeAgent(std::uint64_t id, suit::SuitType suit, Vec3Point<ExactLength> at) {
    PlayerState a;
    a.spawn.agent_id = id;
    a.spawn.suit_type = suit;
    a.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    a.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    a.live.arm.items_ready = armCapacity(suit, a.live.arm.item);
    a.live.vitals.energy = suit::describe(suit).energy;
    a.live.vitals.armor = suit::describe(suit).armor;
    a.live.body.grounded = true;
    a.live.body.position = at;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        a.live.slots.magazine_rounds[i] = magazineRounds(a.spawn.loadout.weapons[i]);
    }
    return a;
}

// Whether `slot` of `a` holds a gun its carrier grips.
bool holdsGun(PlayerState const& a, InventorySlot slot) {
    WeaponType const w = a.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    if (slot == InventorySlot::k_arm) return w == WeaponType::k_railgun;
    weapon::WeaponCategoryType const c =
        carrierClass(a.spawn.suit_type, a.spawn.loadout.weapons, slot);
    return holdClass(c).has_value() &&
           (weaponTriggerBox(w, c).has_value() || weaponRail(w, c).has_value());
}

// Fires `slot` once at `pitch_deg` from a shooter resting on the floor and checks the first round
// against the drawn muzzle.
void fireAndCheck(suit::SuitType suit, InventorySlot slot, double pitch_deg) {
    GameMap const map = flatFloor();
    PlayerState shooter =
        makeAgent(k_shooter, suit, Vec3Point<ExactLength>{-3000 * mm, 0 * mm, 0 * mm});
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    WorldState world;
    world.agents.push_back(shooter);
    world.agents.push_back(
        makeAgent(k_bystander, suit, Vec3Point<ExactLength>{0 * mm, 5000 * mm, 0 * mm}));

    double const pitch = pitch_deg * std::numbers::pi / 180.0;
    Vec3<Length> const eye = eyePoint(shooter);
    Vec3<Length> const target = eye + aimDirFromYawPitch(0.0, pitch) * (20'000.0 * mm);
    PlayerInputState in;
    in.controls.aim_target =
        Vec3Point<ExactLength>{std::llround(target.x.numerical_value_in(mm)) * mm,
                               std::llround(target.y.numerical_value_in(mm)) * mm,
                               std::llround(target.z.numerical_value_in(mm)) * mm};

    // Settle into the aim, at rest on the floor, before the trigger is pulled.
    for (int t = 0; t < 120; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        PlayerInputState idle;
        idle.controls.tick = in.controls.tick;
        wi.agent_inputs.push_back(AgentInput(idle));
        world = stepWorld(world, wi, map, nullptr, nullptr);
    }
    PlayerState const* rested = findAgent(world, k_shooter);
    ASSERT_NE(rested, nullptr);
    ASSERT_TRUE(rested->live.body.grounded);
    ASSERT_EQ(rested->live.body.velocity.z, 0 * mm / s);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;

    for (int t = 0; t < 400; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        PlayerInputState idle;
        idle.controls.tick = in.controls.tick;
        wi.agent_inputs.push_back(AgentInput(idle));
        WorldStepEvents events;
        WorldState const next = stepWorld(world, wi, map, nullptr, &events);
        in.intents.fire_pressed = false;
        PlayerState const* author = findAgent(next, k_shooter);
        ASSERT_NE(author, nullptr);
        for (AgentActionRecord const& r : events.actions) {
            if (r.agent_id != k_shooter || r.action.kind != ActionKind::k_fire) continue;
            FireEvent const* fire = nullptr;
            for (FireEvent const& f : events.fires) {
                if (f.projectile_id == r.action.first_projectile_id) fire = &f;
            }
            ASSERT_NE(fire, nullptr);
            WeaponType const w = author->spawn.loadout.weapons[static_cast<std::size_t>(slot)];
            std::uint64_t const count = r.action.first_projectile_id & 0xFFFF'FFFFU;
            WeaponBoxPose const drawn = heldWeaponPose(*author, weaponAimOf(*author));
            FrameOffsetMm const m = weaponMuzzles(w)[muzzleIndexForShot(w, count)];
            Vec3<Length> const muzzle = drawn.center + drawn.forward * drawn.half_extents.z +
                                        drawn.right * MilliMeterF64{m.right} +
                                        drawn.up * MilliMeterF64{m.up} +
                                        drawn.forward * MilliMeterF64{m.forward};
            Vec3<Length> const origin = asLength(fire->position);
            EXPECT_QUANTITY_NEAR(muzzle.x, origin.x, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(muzzle.y, origin.y, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(muzzle.z, origin.z, 1.0 * mm);
            return;
        }
        world = next;
    }
    ADD_FAILURE() << "no shot fired";
}

TEST(HoldFireSmokeTest, EverySuitFiresOneGunPerHoldClassFromTheDrawnMuzzleAtEveryPitch) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const probe = makeAgent(k_shooter, suit, {});
        std::set<HoldClass> done;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (!holdsGun(probe, slot)) continue;
            HoldClass const cls = holdClassForSlot(suit, slot, probe.spawn.loadout.weapons);
            if (!done.insert(cls).second) continue;
            for (double const pitch_deg : {-80.0, 0.0, 80.0}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " slot " + std::to_string(i) +
                             " pitch " + std::to_string(pitch_deg));
                fireAndCheck(suit, slot, pitch_deg);
            }
        }
        EXPECT_GE(done.size(), 3u) << suit::name(suit);
        EXPECT_TRUE(done.contains(HoldClass::k_arm)) << suit::name(suit);
    }
}

}  // namespace
}  // namespace unbound
