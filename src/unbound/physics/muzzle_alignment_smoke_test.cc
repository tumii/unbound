/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld and the wire the app uses: a
// heavy agent holding the large chaingun fires at an aim point 20 m ahead and 3 m to the left.
// Every round leaves the drawn barrel the header names, consecutive rounds alternate sides, every
// round's line passes through the aim point, the look carries the point, and a remote viewer
// decoding the snapshot poses the same held box.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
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
                heldGunMuzzleAnchor(*author, aim.frame, WeaponType::k_chaingun_l,
                                    HoldClass::k_large)
                    .muzzle_anchor;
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

// A medium suit with the medium chaingun in a hand slot looks 30 degrees down at a point 10 m out
// on its view ray and fires: the round leaves the post-step muzzle, its line passes through the
// aim point, and it leaves along the drawn barrel within the hand-held aim rule (2 degrees) plus
// the parallax of a muzzle up to 0.35 m from the eye at 10 m.
TEST(MuzzleAlignmentSmokeTest, MediumChaingunLookingDownFiresAlongTheDrawnBarrel) {
    GameMap const map = flatFloor();
    PlayerState shooter;
    shooter.spawn.agent_id = k_shooter;
    shooter.spawn.suit_type = suit::SuitType::k_medium;
    shooter.live.vitals.energy = suit::describe(shooter.spawn.suit_type).energy;
    shooter.live.vitals.armor = suit::describe(shooter.spawn.suit_type).armor;
    shooter.live.body.grounded = true;
    shooter.live.arm.items_ready = armCapacity(shooter.spawn.suit_type, shooter.live.arm.item);
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_3);
    shooter.spawn.loadout.weapons[slot] = WeaponType::k_chaingun_m;
    shooter.live.slots.magazine_rounds[slot] = magazineRounds(WeaponType::k_chaingun_m);
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    // 30 degrees down in int16 turns (a quarter turn is 16384).
    std::int16_t const pitch = -static_cast<std::int16_t>(std::lround(30.0 / 360.0 * 65536.0));
    shooter.live.look.view_pitch = pitch;
    WorldState world;
    world.agents.push_back(shooter);

    Vec3<Length> const eye = eyePoint(shooter);
    Vec3<double> const view = aimDirFromViewAngles(shooter);
    ASSERT_LT(view.z, 0.0) << "the view does not look down";
    Vec3<Length> const target = eye + view * (10'000.0 * mm);
    Vec3Point<ExactLength> const aim_point{std::llround(target.x.numerical_value_in(mm)) * mm,
                                           std::llround(target.y.numerical_value_in(mm)) * mm,
                                           std::llround(target.z.numerical_value_in(mm)) * mm};

    PlayerInputState in;
    in.controls.view_pitch = pitch;
    in.controls.aim_target = aim_point;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;

    bool fired = false;
    for (int t = 0; t < 400 && !fired; ++t) {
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
            EXPECT_QUANTITY_NEAR(muzzle.x, origin.x, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(muzzle.y, origin.y, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(muzzle.z, origin.z, 1.0 * mm);

            Vec3<double> const dir = asDirection(fire->velocity, r.action.basis.shooter_velocity);
            EXPECT_QUANTITY_NEAR(0.0 * mm, distanceFromLine(origin, dir, asLength(aim_point)),
                                 1.0 * mm);

            Vec3<double> const barrel = heldWeaponPose(*author, aim).forward;
            double const cos_angle = std::clamp(dot(barrel, dir), -1.0, 1.0);
            EXPECT_LE(std::acos(cos_angle), 4.0 * std::numbers::pi / 180.0);
            fired = true;
        }
        world = next;
    }
    EXPECT_TRUE(fired) << "the medium chaingun did not fire";
}

// A light suit holds the revolver in a side-arm slot at level aim and fires: the round starts on
// the held revolver's muzzle anchor. The same state holding the pistol in that slot puts its grip
// point on the same world point, so the two anchors differ in the held gun's frame by the grip
// points' difference.
TEST(MuzzleAlignmentSmokeTest, RevolverFiresFromItsMuzzleAnchorAndSharesThePistolsGripPoint) {
    GameMap const map = flatFloor();
    PlayerState shooter;
    shooter.spawn.agent_id = k_shooter;
    shooter.spawn.suit_type = suit::SuitType::k_light;
    shooter.live.vitals.energy = suit::describe(shooter.spawn.suit_type).energy;
    shooter.live.vitals.armor = suit::describe(shooter.spawn.suit_type).armor;
    shooter.live.body.grounded = true;
    shooter.live.arm.items_ready = armCapacity(shooter.spawn.suit_type, shooter.live.arm.item);
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    shooter.spawn.loadout.weapons[slot] = WeaponType::k_revolver;
    shooter.live.slots.magazine_rounds[slot] = magazineRounds(WeaponType::k_revolver);
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    ASSERT_EQ(holdClassForSlot(shooter.spawn.suit_type, InventorySlot::k_weapon_1,
                               shooter.spawn.loadout.weapons),
              HoldClass::k_side_arm);
    WorldState world;
    world.agents.push_back(shooter);

    Vec3<Length> const eye = eyePoint(shooter);
    Vec3Point<ExactLength> const aim_point{20'000 * mm, 0 * mm,
                                           std::llround(eye.z.numerical_value_in(mm)) * mm};
    PlayerInputState in;
    in.controls.aim_target = aim_point;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;

    bool fired = false;
    for (int t = 0; t < 400 && !fired; ++t) {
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
            Vec3<Length> const anchor =
                heldGunMuzzleAnchor(*author, aim.frame, WeaponType::k_revolver,
                                    HoldClass::k_side_arm)
                    .muzzle_anchor;
            Vec3<Length> const origin = asLength(fire->position);
            EXPECT_QUANTITY_NEAR(anchor.x, origin.x, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(anchor.y, origin.y, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(anchor.z, origin.z, 1.0 * mm);
            fired = true;
        }
        world = next;
    }
    ASSERT_TRUE(fired) << "the revolver did not fire";

    PlayerState const* held = findAgent(world, k_shooter);
    ASSERT_NE(held, nullptr);
    WeaponAim const aim = weaponAimOf(*held);
    HeldGun const revolver =
        heldGunMuzzleAnchor(*held, aim.frame, WeaponType::k_revolver, HoldClass::k_side_arm);
    HeldGun const pistol =
        heldGunMuzzleAnchor(*held, aim.frame, WeaponType::k_pistol, HoldClass::k_side_arm);
    FrameOffsetMm const p =
        weaponGripPoint(WeaponType::k_pistol, weapon::WeaponCategoryType::k_side_arm);
    FrameOffsetMm const v =
        weaponGripPoint(WeaponType::k_revolver, weapon::WeaponCategoryType::k_side_arm);
    Vec3<Length> const d = revolver.muzzle_anchor - pistol.muzzle_anchor;
    EXPECT_QUANTITY_NEAR(dot(d, revolver.basis.right), MilliMeterF64{p.right - v.right}, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(dot(d, revolver.basis.forward), MilliMeterF64{p.forward - v.forward},
                         1e-6 * mm);
    EXPECT_QUANTITY_NEAR(dot(d, revolver.basis.up), MilliMeterF64{p.up - v.up}, 1e-6 * mm);
    EXPECT_GT(magnitude(d), 1.0 * mm);
}

}  // namespace
}  // namespace unbound
