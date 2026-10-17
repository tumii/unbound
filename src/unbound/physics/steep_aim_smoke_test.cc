// Smoke scenario, through stepWorld as the app runs it: for each suit, an
// agent on a flat floor holding a pistol fires at a target straight below and then straight above
// its eye (the aim frame's elevation cap applies). The round leaves the tick's `muzzlePoint`, in
// front of the capsule axis by more than the chest's depth, and flies through the aim target.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 7;
constexpr InventorySlot k_slot = InventorySlot::k_weapon_1;

Vec3<Length> asLength(Vec3Point<ExactLength> const& p) { return Vec3<Length>{p.x, p.y, p.z}; }

Vec3<double> asDirection(Vec3<ExactSpeed> const& v, Vec3<ExactSpeed> const& minus) {
    return normalized(
        Vec3<double>{static_cast<double>((v.x - minus.x).numerical_value_in(mm / s)),
                     static_cast<double>((v.y - minus.y).numerical_value_in(mm / s)),
                     static_cast<double>((v.z - minus.z).numerical_value_in(mm / s))});
}

Length distanceFromLine(Vec3<Length> const& origin, Vec3<double> const& dir,
                        Vec3<Length> const& point) {
    Vec3<Length> const d = point - origin;
    return magnitude(d - dir * dot(d, dir));
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

PlayerState pistolShooter(suit::SuitType suit) {
    PlayerState shooter;
    shooter.spawn.agent_id = k_shooter;
    shooter.spawn.suit_type = suit;
    shooter.live.vitals.energy = suit::describe(suit).energy;
    shooter.live.vitals.armor = suit::describe(suit).armor;
    shooter.live.body.grounded = true;
    shooter.live.arm.items_ready = armCapacity(suit, shooter.live.arm.item);
    auto const slot = static_cast<std::size_t>(k_slot);
    shooter.spawn.loadout.weapons[slot] = WeaponType::k_pistol;
    shooter.live.slots.magazine_rounds[slot] = magazineRounds(WeaponType::k_pistol);
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    shooter.live.slots.previous = shooter.live.slots.current;
    return shooter;
}

// Fires one round at a target `vertical_mm` straight above (positive) or below (negative) the
// eye and checks the round against the contract.
void fireStraight(suit::SuitType suit, double vertical_mm) {
    GameMap const map = flatFloor();
    PlayerState const shooter = pistolShooter(suit);
    ASSERT_EQ(firingMountForSlot(suit, k_slot, shooter.spawn.loadout.weapons),
              FiringMount::k_sidearm)
        << suit::name(suit);
    WorldState world;
    world.agents.push_back(shooter);

    Vec3<Length> const eye = eyePoint(shooter);
    Vec3Point<ExactLength> const target{
        std::llround(eye.x.numerical_value_in(mm)) * mm,
        std::llround(eye.y.numerical_value_in(mm)) * mm,
        std::llround(eye.z.numerical_value_in(mm) + vertical_mm) * mm};

    PlayerInputState in;
    in.controls.aim_target = target;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;

    bool fired = false;
    for (int t = 0; t < 200 && !fired; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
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
            WeaponAim const aim = weaponAimOf(*author);
            std::uint64_t const count = r.action.first_projectile_id & 0xFFFF'FFFFU;
            Vec3<Length> const muzzle = muzzlePoint(*author, aim, count);
            Vec3<Length> const origin = asLength(fire->position);
            EXPECT_QUANTITY_NEAR(muzzle.x, origin.x, 1.0 * mm) << suit::name(suit);
            EXPECT_QUANTITY_NEAR(muzzle.y, origin.y, 1.0 * mm) << suit::name(suit);
            EXPECT_QUANTITY_NEAR(muzzle.z, origin.z, 1.0 * mm) << suit::name(suit);

            Vec3<double> const heading = detail::headingBasis(aim.frame).horizontal;
            Vec3<Length> const from_feet = origin - asLength(author->live.body.position);
            MilliMeterF64 const chest{
                bodyLandmarks(suitGeometry(suit).body_proportions).chest_front};
            EXPECT_GT(dot(from_feet, heading), chest)
                << suit::name(suit) << " vertical " << vertical_mm;

            Vec3<double> const dir = asDirection(fire->velocity, r.action.basis.shooter_velocity);
            EXPECT_QUANTITY_NEAR(0.0 * mm, distanceFromLine(origin, dir, asLength(target)),
                                 1.0 * mm)
                << suit::name(suit) << " vertical " << vertical_mm;
            fired = true;
        }
        world = next;
    }
    EXPECT_TRUE(fired) << suit::name(suit) << " did not fire";
}

TEST(SteepAimSmokeTest, APistolFiredStraightDownLeavesInFrontOfTheBodyTowardTheTarget) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        fireStraight(suit, -20'000.0);
    }
}

TEST(SteepAimSmokeTest, APistolFiredStraightUpLeavesInFrontOfTheBodyTowardTheTarget) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        fireStraight(suit, 20'000.0);
    }
}

}  // namespace
}  // namespace unbound
