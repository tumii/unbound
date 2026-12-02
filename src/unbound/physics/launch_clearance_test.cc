/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// launch_clearance.hpp: the safe point on the shooter's capsule axis and clearLaunchStart's
// clear/blocked decision for each class of obstacle and weapon flight, plus the stepWorld smoke of
// a disc fired into the skatepark entrance wall.
#include "src/unbound/physics/launch_clearance.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 9;

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

double mmOf(ExactLength v) { return static_cast<double>(toMillimeters(v)); }

std::int64_t capsuleHeightMm(suit::SuitType s) {
    return std::llround(suitCapsule(s).heightMm().numerical_value_in(mm));
}
std::int64_t capsuleRadiusMm(suit::SuitType s) {
    return std::llround(suitCapsule(s).radiusMm().numerical_value_in(mm));
}

PlayerState authorAt(suit::SuitType s, Vec3Point<ExactLength> feet) {
    PlayerState p;
    p.spawn.agent_id = k_shooter;
    p.spawn.suit_type = s;
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    return p;
}

/// A fresh round of `w` at `at` (position == prev_position, k_free, no left_map_at).
ProjectileState freshRound(WeaponType w, Vec3Point<ExactLength> at) {
    ProjectileState r;
    r.spawn.id = 4242;
    r.spawn.owner = k_shooter;
    r.spawn.owner_team = 1;
    r.spawn.weapon = w;
    r.spawn.spawn_timestamp = tickFromNanos(7 * k_physics_tick_ns);
    r.live.position = at;
    r.live.prev_position = at;
    r.live.velocity = Vec3<ExactSpeed>{30'000 * (mm / s), 0 * (mm / s), 2'000 * (mm / s)};
    return r;
}

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

/// Every field but live.position and live.prev_position is equal.
void expectSameButPosition(ProjectileState const& a, ProjectileState const& b) {
    EXPECT_EQ(a.spawn.id, b.spawn.id);
    EXPECT_EQ(a.spawn.owner, b.spawn.owner);
    EXPECT_EQ(a.spawn.owner_team, b.spawn.owner_team);
    EXPECT_EQ(a.spawn.spawn_timestamp, b.spawn.spawn_timestamp);
    EXPECT_EQ(a.spawn.weapon, b.spawn.weapon);
    EXPECT_QUANTITY_EQ(a.live.velocity.x, b.live.velocity.x);
    EXPECT_QUANTITY_EQ(a.live.velocity.y, b.live.velocity.y);
    EXPECT_QUANTITY_EQ(a.live.velocity.z, b.live.velocity.z);
    EXPECT_EQ(a.live.should_despawn, b.live.should_despawn);
    EXPECT_EQ(a.live.motion, b.live.motion);
    EXPECT_EQ(a.live.armed_remaining_ns, b.live.armed_remaining_ns);
    EXPECT_EQ(a.live.attached_agent, b.live.attached_agent);
    EXPECT_EQ(a.live.left_map_at, b.live.left_map_at);
    EXPECT_TRUE(a.live.shockwave_hits == b.live.shockwave_hits);
    EXPECT_EQ(a.scratch.impact_solid, b.scratch.impact_solid);
    EXPECT_EQ(a.scratch.stuck_this_tick, b.scratch.stuck_this_tick);
    EXPECT_EQ(a.scratch.bounced_this_tick, b.scratch.bounced_this_tick);
    EXPECT_EQ(a.scratch.struck_agent, b.scratch.struck_agent);
}

void expectUnchanged(ProjectileState const& out, ProjectileState const& in) {
    expectSameButPosition(out, in);
    EXPECT_TRUE(samePoint(out.live.position, in.live.position));
    EXPECT_TRUE(samePoint(out.live.prev_position, in.live.prev_position));
}

void expectMovedToSafePoint(ProjectileState const& out, ProjectileState const& in,
                            PlayerState const& author) {
    Vec3Point<ExactLength> const safe = launchSafePoint(author, in.live.position);
    EXPECT_TRUE(samePoint(out.live.position, safe));
    EXPECT_TRUE(samePoint(out.live.prev_position, safe));
    expectSameButPosition(out, in);
}

// A light author on flatFloor at the origin; its axis mid-height is the launch height.
constexpr suit::SuitType k_suit = suit::SuitType::k_light;
std::int64_t midZ() { return capsuleHeightMm(k_suit) / 2; }

StructurePrimitive boxSpanningX(double near_face_x_mm, double far_face_x_mm) {
    StructurePrimitive b;
    b.kind = StructureKind::k_box;
    b.center_x_mm = (near_face_x_mm + far_face_x_mm) / 2.0;
    b.center_y_mm = 0.0;
    b.center_z_mm = 1500.0;
    b.half_x_mm = (far_face_x_mm - near_face_x_mm) / 2.0;
    b.half_y_mm = 2000.0;
    b.half_z_mm = 1500.0;
    return b;
}

GameMap floorWithBox(StructurePrimitive const& box) {
    GameMap map = flatFloor();
    map.structures.push_back(box);
    return map;
}

ProjectileState clear(ProjectileState const& round, PlayerState const& author, GameMap const& map,
                      std::vector<DeployableState> const& deployables = {}) {
    std::vector<StructurePrimitive> const solids = worldSolids(map, deployables);
    return clearLaunchStart(round, author, map, solids);
}

// --- launchSafePoint -----------------------------------------------------------------------------

TEST(LaunchSafePointTest, AnOriginInsideTheAxisSpanKeepsItsHeightWithTheFeetXY) {
    PlayerState const a = authorAt(k_suit, pointAt(1200, -3400, 500));
    Vec3Point<ExactLength> const origin = pointAt(1700, -3000, 500 + midZ());
    Vec3Point<ExactLength> const p = launchSafePoint(a, origin);
    EXPECT_TRUE(samePoint(p, pointAt(1200, -3400, 500 + midZ())));
}

TEST(LaunchSafePointTest, AnOriginJustOutsideTheAxisIsClampedToItsEnd) {
    std::int64_t const fz = 500;
    std::int64_t const top = fz + capsuleHeightMm(k_suit) - capsuleRadiusMm(k_suit);
    std::int64_t const bottom = fz + capsuleRadiusMm(k_suit);
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, fz));
    EXPECT_QUANTITY_EQ(launchSafePoint(a, pointAt(300, 0, top + 1)).z, top * mm);
    EXPECT_QUANTITY_EQ(launchSafePoint(a, pointAt(300, 0, bottom - 1)).z, bottom * mm);
    EXPECT_QUANTITY_EQ(launchSafePoint(a, pointAt(300, 0, top)).z, top * mm);
    EXPECT_QUANTITY_EQ(launchSafePoint(a, pointAt(300, 0, bottom)).z, bottom * mm);
}

TEST(LaunchSafePointTest, AMovingAuthorIsCheckedFromItsTickStartFeet) {
    PlayerState a = authorAt(k_suit, pointAt(100, 200, 300));
    a.live.body.position = pointAt(900, -700, 2300);
    Vec3Point<ExactLength> const p = launchSafePoint(a, pointAt(5000, 5000, 300 + midZ()));
    EXPECT_TRUE(samePoint(p, pointAt(100, 200, 300 + midZ())));
}

TEST(LaunchSafePointTest, EachSuitsClampBoundsFollowItsCapsule) {
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const a = authorAt(s, pointAt(0, 0, 0));
        std::int64_t const top = capsuleHeightMm(s) - capsuleRadiusMm(s);
        ExactLength const got_top = launchSafePoint(a, pointAt(0, 0, 100'000)).z;
        EXPECT_QUANTITY_EQ(got_top, top * mm);
        EXPECT_QUANTITY_EQ(launchSafePoint(a, pointAt(0, 0, -100'000)).z, capsuleRadiusMm(s) * mm);
    }
}

// --- clearLaunchStart: open air ------------------------------------------------------------------

TEST(ClearLaunchStartTest, AnOpenAirLaunchIsReturnedFieldForField) {
    GameMap const map = flatFloor();
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, 0));
    ProjectileState const in = freshRound(WeaponType::k_disc_launcher_s, pointAt(600, 150, midZ()));
    expectUnchanged(clear(in, a, map), in);
}

TEST(ClearLaunchStartTest, AnOriginOnTheAxisIsUnchanged) {
    GameMap const map = floorWithBox(boxSpanningX(150.0, 1500.0));
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, 0));
    ProjectileState const in = freshRound(WeaponType::k_chaingun_s, pointAt(0, 0, midZ()));
    expectUnchanged(clear(in, a, map), in);
}

TEST(ClearLaunchStartTest, AnOffSliceOriginInOpenAirIsUnchangedWithoutAConstraint) {
    // A clamped session's muzzle can sit off its slice line (here the slice is y = 0); the check
    // is in full 3D and takes no constraint.
    GameMap const map = flatFloor();
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, 0));
    ProjectileState const in =
        freshRound(WeaponType::k_disc_launcher_s, pointAt(250, -400, midZ()));
    expectUnchanged(clear(in, a, map), in);
}

TEST(ClearLaunchStartTest, HeavyDragAndGravityRoundsAMetreOutInOpenAirAreUnchanged) {
    GameMap const map = flatFloor();
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, 0));
    for (WeaponType const w :
         {WeaponType::k_mortar, WeaponType::k_mine_explosive, WeaponType::k_mine_impulse,
          WeaponType::k_mine_shock, WeaponType::k_mine_rubber}) {
        SCOPED_TRACE(weapon::name(w));
        ProjectileState const in = freshRound(w, pointAt(1000, 0, midZ()));
        expectUnchanged(clear(in, a, map), in);
    }
}

// --- clearLaunchStart: blocked -------------------------------------------------------------------

TEST(ClearLaunchStartTest, AMapStructureBetweenAxisAndOriginMovesTheRoundToTheSafePoint) {
    GameMap const map = floorWithBox(boxSpanningX(400.0, 2000.0));
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, 0));
    ProjectileState const in = freshRound(WeaponType::k_disc_launcher_s, pointAt(900, 0, midZ()));
    expectMovedToSafePoint(clear(in, a, map), in, a);
}

TEST(ClearLaunchStartTest, AMapStructureBlocksEveryHeavyDragRoundBeyondTheFace) {
    // The face lies ~0.65 m out and the origin ~0.8 m out, inside the box.
    GameMap const map = floorWithBox(boxSpanningX(650.0, 3000.0));
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, 0));
    for (WeaponType const w :
         {WeaponType::k_mortar, WeaponType::k_mine_explosive, WeaponType::k_mine_impulse,
          WeaponType::k_mine_shock, WeaponType::k_mine_rubber}) {
        SCOPED_TRACE(weapon::name(w));
        ProjectileState const in = freshRound(w, pointAt(800, 0, midZ()));
        expectMovedToSafePoint(clear(in, a, map), in, a);
    }
}

TEST(ClearLaunchStartTest, ABlockedBouncyRoundStillStartsOnTheSafePoint) {
    GameMap const map = floorWithBox(boxSpanningX(400.0, 2000.0));
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, 0));
    ProjectileState const in =
        freshRound(WeaponType::k_grenade_bouncy_explosive, pointAt(900, 0, midZ()));
    expectMovedToSafePoint(clear(in, a, map), in, a);
}

TEST(ClearLaunchStartTest, ADeployableInSolidsBlocksAndTheSameBoxAbsentDoesNot) {
    GameMap const map = flatFloor();
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, 0));
    DeployableState box;
    box.spawn.id = 3;
    box.live.center = pointAt(800, 0, midZ());
    box.spawn.half_extents = Vec3<ExactLength>{250 * mm, 250 * mm, 250 * mm};
    box.spawn.hitpoints_max = 1000;
    box.live.hitpoints = 1000;
    ProjectileState const in = freshRound(WeaponType::k_disc_launcher_s, pointAt(800, 0, midZ()));
    expectMovedToSafePoint(clear(in, a, map, {box}), in, a);
    expectUnchanged(clear(in, a, map, {}), in);
}

TEST(ClearLaunchStartTest, ARegionWallBlocksAnOriginInsideTheRock) {
    GameMap const map = loadMap("maps/ubd_skatepark.ubdmap");
    // The entrance centre is (120, 200) m, its wall face 17 m out on +x; the origin is 300 mm into
    // the rock, the light author's capsule touching the face.
    std::int64_t const face_x = 137'000;
    std::int64_t const z = 63'800;
    ASSERT_TRUE(
        pointInSolidColumn(map, 137'300.0 * mm, 200'000.0 * mm, static_cast<double>(z) * mm))
        << "setup: the origin is in rock";
    PlayerState const a =
        authorAt(k_suit, pointAt(face_x - capsuleRadiusMm(k_suit) - 1, 200'000, z - midZ()));
    ProjectileState const in =
        freshRound(WeaponType::k_disc_launcher_s, pointAt(137'300, 200'000, z));
    expectMovedToSafePoint(clear(in, a, map), in, a);
}

// --- clearLaunchStart: the face boundary ---------------------------------------------------------

TEST(ClearLaunchStartTest, AnOriginWhoseSphereOverlapsAFaceIsBlockedAndOneClearOfItIsNot) {
    constexpr double k_face = 1000.0;
    GameMap const map = floorWithBox(boxSpanningX(k_face, 3000.0));
    PlayerState const a = authorAt(k_suit, pointAt(0, 0, 0));
    ProjectileState const probe = freshRound(WeaponType::k_disc_launcher_s, pointAt(0, 0, 0));
    double const r = projectileRadius(probe, probe.spawn.spawn_timestamp).numerical_value_in(mm);
    auto at = [&](double x) {
        return freshRound(WeaponType::k_disc_launcher_s, pointAt(std::llround(x), 0, midZ()));
    };
    ProjectileState const overlapping = at(k_face - r + 10.0);
    ProjectileState const clear_of = at(k_face - r - 10.0);
    expectMovedToSafePoint(clear(overlapping, a, map), overlapping, a);
    expectUnchanged(clear(clear_of, a, map), clear_of);
}

// --- smoke: stepWorld on the skatepark entrance wall ---------------------------------------------

// One suit's disc fired level into the entrance wall from a capsule touching it.
// `on_axis_and_push`: the FireEvent and push-back assertions, which the plan makes only for the
// light case (the heavy launch may or may not count as blocked).
void discIntoTheWall(suit::SuitType const k_suit, WeaponType const w, bool on_axis_and_push) {
    static GameMap const k_map = loadMap("maps/ubd_skatepark.ubdmap");
    constexpr double k_cx = 120'000.0;
    constexpr double k_cy = 200'000.0;
    std::int64_t const face_x = 137'000;
    std::int64_t const muzzle_z = 63'800;

    PlayerState p;
    p.spawn.agent_id = k_shooter;
    p.spawn.suit_type = k_suit;
    p.live.vitals.energy = suit::describe(k_suit).energy;
    p.live.vitals.armor = suit::describe(k_suit).armor;
    Vec3Point<ExactLength> const feet = pointAt(face_x - capsuleRadiusMm(k_suit) - 1, 200'000,
                                                muzzle_z - capsuleHeightMm(k_suit) * 3 / 4);
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.look.view_yaw = 0;
    p.live.look.view_pitch = 0;
    for (auto& slot_weapon : p.spawn.loadout.weapons) slot_weapon = WeaponType::k_none;
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    p.spawn.loadout.weapons[slot] = w;
    p.live.slots.magazine_rounds[slot] = magazineRounds(w);
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(p);

    PlayerInputState in;
    in.controls.view_yaw = 0;
    in.controls.view_pitch = 0;
    in.controls.aim_target = pointAt(face_x + 50'000, 200'000, muzzle_z);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    in.controls.tick = world.tick + k_physics_tick_ns * ns;
    WorldInput first;
    first.agent_inputs.push_back(AgentInput(in));
    WorldStepEvents events;
    WorldState next = stepWorld(world, first, k_map, nullptr, &events);
    ASSERT_EQ(events.fires.size(), 1u) << "setup: the shot is fired";
    FireEvent const fire = events.fires[0];
    PlayerState const* shooter = &next.agents[0];
    if (on_axis_and_push) {
        EXPECT_TRUE(samePoint(fire.position, launchSafePoint(*shooter, fire.position)))
            << "the round starts on the shooter's tick-start capsule axis";
        EXPECT_QUANTITY_EQ(fire.position.x, shooter->live.body.prev_position.x);
        EXPECT_QUANTITY_EQ(fire.position.y, shooter->live.body.prev_position.y);
    }
    ASSERT_TRUE(
        pointInSolidColumn(k_map, (face_x + 300.0) * mm, k_cy * mm, mmOf(fire.position.z) * mm))
        << "setup: the wall is solid at the launch height";

    std::optional<ExplosionEvent> blast;
    for (int t = 0; t < 5 && !blast; ++t) {
        for (ExplosionEvent const& e : events.explosions) {
            if (e.projectile_id == fire.projectile_id) blast = e;
        }
        if (blast) break;
        WorldInput idle;
        PlayerInputState still;
        still.controls.view_yaw = 0;
        still.controls.tick = next.tick + k_physics_tick_ns * ns;
        idle.agent_inputs.push_back(AgentInput(still));
        events = WorldStepEvents{};
        next = stepWorld(next, idle, k_map, nullptr, &events);
    }
    if (!blast) {
        for (ExplosionEvent const& e : events.explosions) {
            if (e.projectile_id == fire.projectile_id) blast = e;
        }
    }
    ASSERT_TRUE(blast.has_value()) << "the disc explodes within 5 ticks";
    double const bx = mmOf(blast->position.x);
    double const by = mmOf(blast->position.y);
    double const bz = mmOf(blast->position.z);
    double const d = std::hypot(bx - k_cx, by - k_cy);
    EXPECT_GE(d, 16'500.0);
    EXPECT_LE(d, 17'000.0) << "on the void side of the face";
    EXPECT_FALSE(pointInSolidColumn(k_map, bx * mm, by * mm, bz * mm)) << "not in rock";
    EXPECT_LE(std::abs(bz - mmOf(fire.position.z)), 500.0) << "at muzzle height";

    ASSERT_FALSE(next.agents.empty());
    if (!on_axis_and_push) return;
    EXPECT_LT(next.agents[0].live.body.velocity.x, 0 * (mm / s))
        << "the blast pushes the shooter off the wall, toward the entrance centre";
}

TEST(LaunchClearanceSmokeTest, ALightDiscFiredIntoTheEntranceWallExplodesOnItsFaceAndPushesBack) {
    discIntoTheWall(suit::SuitType::k_light, WeaponType::k_disc_launcher_s, true);
}

TEST(LaunchClearanceSmokeTest, AMediumDiscFiredIntoTheEntranceWallExplodesOnItsFace) {
    discIntoTheWall(suit::SuitType::k_medium, WeaponType::k_disc_launcher_m, false);
}

TEST(LaunchClearanceSmokeTest, AHeavyDiscFiredIntoTheEntranceWallExplodesOnItsFace) {
    discIntoTheWall(suit::SuitType::k_heavy, WeaponType::k_disc_launcher_l, false);
}

}  // namespace
}  // namespace unbound
