// Smoke scenario, through stepWorld and the wire the app uses: a
// heavy agent holding the large chaingun fires at an aim point 20 m ahead and 3 m to the left.
// Every round leaves the drawn barrel the header names, consecutive rounds alternate sides, every
// round's line passes through the aim point, the look carries the point, and a remote viewer
// decoding the snapshot poses the same held box.
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 5;
constexpr SnapshotSections k_everything = SnapshotSections::k_full | SnapshotSections::k_loadouts;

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

TEST(MuzzleAlignmentSmokeTest, LargeChaingunRoundsAlternateBarrelsAndConvergeOnTheAimPoint) {
    GameMap const map = flatFloor();
    PlayerState shooter;
    shooter.spawn.agent_id = k_shooter;
    shooter.spawn.suit_type = suit::SuitType::k_heavy;
    shooter.live.vitals.energy = suit::describe(shooter.spawn.suit_type).energy;
    shooter.live.vitals.armor = suit::describe(shooter.spawn.suit_type).armor;
    shooter.live.body.grounded = true;
    shooter.live.arm.items_ready = armCapacity(shooter.spawn.suit_type, shooter.live.arm.item);
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    shooter.spawn.loadout.weapons[slot] = WeaponType::k_chaingun_l;
    shooter.live.slots.magazine_rounds[slot] = magazineRounds(WeaponType::k_chaingun_l);
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    shooter.live.slots.previous = shooter.live.slots.current;
    WorldState world;
    world.agents.push_back(shooter);

    // Facing +x (yaw 0), world +y is the shooter's left.
    Vec3<Length> const eye = eyePoint(shooter);
    Vec3Point<ExactLength> const aim_point{20'000 * mm, 3000 * mm,
                                           std::llround(eye.z.numerical_value_in(mm)) * mm};

    PlayerInputState in;
    in.controls.aim_target = aim_point;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;

    struct Shot {
        Vec3<Length> origin;
        Vec3<Length> muzzle;
        double side;  // the origin's offset from the anchor along the box's right
    };
    std::vector<Shot> shots;
    for (int t = 0; t < 400 && shots.size() < 3; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        WorldState const next = stepWorld(world, wi, map, nullptr, &events);
        in.intents.fire_pressed = false;

        PlayerState const* author = findAgent(next, k_shooter);
        ASSERT_NE(author, nullptr);
        ASSERT_TRUE(author->live.look.aim_target.has_value());
        EXPECT_EQ(author->live.look.aim_target->x, aim_point.x);
        EXPECT_EQ(author->live.look.aim_target->y, aim_point.y);
        EXPECT_EQ(author->live.look.aim_target->z, aim_point.z);

        for (AgentActionRecord const& r : events.actions) {
            if (r.agent_id != k_shooter || r.action.kind != ActionKind::k_fire) continue;
            FireEvent const* fire = nullptr;
            for (FireEvent const& f : events.fires) {
                if (f.projectile_id == r.action.first_projectile_id) fire = &f;
            }
            ASSERT_NE(fire, nullptr);
            // The spawn origin is the muzzle of the post-step author for the shot's spawn count
            // (world_state.hpp: fireLaunchBasis of the post-step agent).
            WeaponAim const aim = weaponAimOf(*author);
            std::uint64_t const count = r.action.first_projectile_id & 0xFFFF'FFFFU;
            Vec3<Length> const muzzle = muzzlePoint(*author, aim, count);
            Vec3<Length> const origin = asLength(fire->position);
            EXPECT_QUANTITY_NEAR(muzzle.x, origin.x, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(muzzle.y, origin.y, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(muzzle.z, origin.z, 1.0 * mm);

            Vec3<double> const dir = asDirection(fire->velocity, r.action.basis.shooter_velocity);
            EXPECT_QUANTITY_NEAR(0.0 * mm, distanceFromLine(origin, dir, asLength(aim_point)),
                                 1.0 * mm);

            WeaponBoxPose const box = heldWeaponPose(*author, aim);
            Vec3<Length> const anchor =
                firingPoint(*author, aim.frame,
                            firingMountForSlot(author->spawn.suit_type, InventorySlot::k_weapon_4,
                                               author->spawn.loadout.weapons));
            shots.push_back(
                Shot{origin, muzzle, dot(origin - anchor, box.right).numerical_value_in(mm)});
        }
        world = next;
    }
    ASSERT_EQ(shots.size(), 3u) << "the chaingun did not fire three shots";
    for (std::size_t i = 1; i < shots.size(); ++i) {
        EXPECT_LT(shots[i - 1].side * shots[i].side, 0.0)
            << "shots " << i - 1 << " and " << i << " left the same side";
    }

    // A remote viewer decoding the snapshot poses the same held box through weaponAimOf.
    WorldState const remote = deserializeWorldState(serializeWorldState(world, k_everything));
    PlayerState const* here = findAgent(world, k_shooter);
    PlayerState const* there = findAgent(remote, k_shooter);
    ASSERT_NE(here, nullptr);
    ASSERT_NE(there, nullptr);
    WeaponAim const ego_aim = weaponAim(*here, asLength(aim_point), aimDirFromViewAngles(*here));
    WeaponBoxPose const ego_box = heldWeaponPose(*here, ego_aim);
    WeaponBoxPose const remote_box = heldWeaponPose(*there, weaponAimOf(*there));
    EXPECT_QUANTITY_NEAR(ego_box.center.x, remote_box.center.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(ego_box.center.y, remote_box.center.y, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(ego_box.center.z, remote_box.center.z, 1e-6 * mm);
    EXPECT_NEAR(dot(ego_box.forward, remote_box.forward), 1.0, 1e-12);
    EXPECT_NEAR(dot(ego_box.right, remote_box.right), 1.0, 1e-12);
}

}  // namespace
}  // namespace unbound
