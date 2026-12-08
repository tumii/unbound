/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// ProjectileSpawn::origin (unbound/state/projectile.hpp): set where a round is created -- for a
// fired, thrown, late, launch-cleared or protector round the `position` of its FireEvent, for a
// thrown flag its first position -- and carried unchanged by stepProjectile, a map exit and a
// slice-clamped step.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/launch_clearance.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 9;

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

void expectPoint(Vec3Point<ExactLength> const& got, Vec3Point<ExactLength> const& want,
                 std::string const& what) {
    EXPECT_QUANTITY_EQ(got.x, want.x) << what;
    EXPECT_QUANTITY_EQ(got.y, want.y) << what;
    EXPECT_QUANTITY_EQ(got.z, want.z) << what;
}

std::string nameOf(suit::SuitType s) { return std::string(suit::describe(s).name); }

std::vector<suit::SuitType> allSuits() {
    std::vector<suit::SuitType> out;
    for (auto i = 0U; i < toUnderlying(suit::SuitType::k_count); ++i) {
        out.push_back(static_cast<suit::SuitType>(i));
    }
    return out;
}

ProjectileState const* findRound(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

FireEvent const* findFire(WorldStepEvents const& e, std::uint64_t id) {
    for (FireEvent const& f : e.fires) {
        if (f.projectile_id == id) return &f;
    }
    return nullptr;
}

// --- shooters ------------------------------------------------------------------------------------

void putInSlot(PlayerState& p, InventorySlot slot, WeaponType w) {
    auto const i = static_cast<std::size_t>(slot);
    p.spawn.loadout.weapons[i] = w;
    p.live.slots.magazine_rounds[i] = magazineRounds(w);
}

void giveArm(PlayerState& p, WeaponType w) {
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
    p.spawn.arm_weapon = w;
    p.live.arm.item = armItemForWeapon(w);
    p.live.arm.items_ready = armCapacity(p.spawn.suit_type, p.live.arm.item);
}

// A `suit` standing at `feet` with full pools, no numbered weapon, a level view along +x.
PlayerState shooterAt(suit::SuitType suit, Vec3Point<ExactLength> feet) {
    PlayerState p;
    p.spawn.agent_id = k_shooter;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = true;
    p.live.look.view_yaw = 0;
    p.live.look.view_pitch = 0;
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        p.spawn.loadout.weapons[static_cast<std::size_t>(s)] = WeaponType::k_none;
    }
    p.live.arm.items_ready = armCapacity(suit, p.live.arm.item);
    return p;
}

WorldState soloWorld(PlayerState const& p) {
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents.push_back(p);
    return w;
}

// Level view along +x, aiming 50 m ahead at chest height.
PlayerInputState aimedInput(PlayerState const& p) {
    PlayerInputState in;
    in.controls.view_yaw = 0;
    in.controls.view_pitch = 0;
    in.controls.aim_target =
        Vec3Point<ExactLength>{p.live.body.position.x + 50'000 * mm, p.live.body.position.y,
                               p.live.body.position.z + 1200 * mm};
    return in;
}

WorldState stepOnce(WorldState const& w, PlayerInputState in, GameMap const& map,
                    WorldStepEvents* events) {
    in.controls.tick = w.tick + k_physics_tick_ns * ns;
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    return stepWorld(w, wi, map, nullptr, events);
}

// Every round named by a FireEvent of `events` that is in `world` has that event's position as
// its origin; returns how many were checked.
std::size_t expectOriginsAreFirePositions(WorldState const& world, WorldStepEvents const& events,
                                          std::string const& what) {
    std::size_t checked = 0;
    for (FireEvent const& f : events.fires) {
        ProjectileState const* r = findRound(world, f.projectile_id);
        if (r == nullptr) continue;
        expectPoint(r->spawn.origin, f.position,
                    what + " round " + std::to_string(f.projectile_id));
        ++checked;
    }
    return checked;
}

bool isFireable(WeaponType w) {
    return weapon::describe(w).firing.pellets > 0 &&
           weapon::projectile(w) != weapon::ProjectileType::k_none;
}

struct Pick {
    InventorySlot slot;
    WeaponType weapon;
};

constexpr std::array<InventorySlot, 5> k_carrier_slots{
    InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
    InventorySlot::k_weapon_4, InventorySlot::k_arm};

// Every projectile weapon `suit` may carry, each in the first carrier slot it fits.
std::vector<Pick> carriable(suit::SuitType suit) {
    std::vector<Pick> out;
    PlayerState const base = shooterAt(suit, pointAt(0, 0, 0));
    for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (!isFireable(w)) continue;
        for (InventorySlot const slot : k_carrier_slots) {
            Loadout const loadout{suit, base.spawn.loadout.weapons};
            if (!weaponFitsLoadout(loadout, slot, w)) continue;
            if (slot == InventorySlot::k_arm && armItemForWeapon(w) != ArmItem::k_weapon) continue;
            out.push_back(Pick{slot, w});
            break;
        }
    }
    return out;
}

void equip(PlayerState& p, Pick const& pick) {
    if (pick.slot == InventorySlot::k_arm) giveArm(p, pick.weapon);
    putInSlot(p, pick.slot, pick.weapon);
    p.live.slots.current = static_cast<std::uint8_t>(pick.slot);
    p.live.slots.spin_ns = weaponSpinup(pick.weapon);
}

PlayerInputState firing(PlayerState const& p) {
    PlayerInputState in = aimedInput(p);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    return in;
}

// --- spawn sites through stepWorld ---------------------------------------------------------------

// Every carriable projectile weapon of every suit, multi-pellet shots included: each round's
// origin is its own FireEvent's position.
TEST(ProjectileOriginTest, AFiredRoundsOriginIsItsFireEventsPositionForEveryWeapon) {
    GameMap const map = wideFlatFloor();
    bool saw_multi_pellet = false;
    for (suit::SuitType const suit : allSuits()) {
        std::vector<Pick> const picks = carriable(suit);
        ASSERT_FALSE(picks.empty()) << nameOf(suit);
        for (Pick const& pick : picks) {
            std::string const what = nameOf(suit) + "/" + std::string(weapon::name(pick.weapon));
            PlayerState shooter = shooterAt(suit, pointAt(0, 0, 0));
            equip(shooter, pick);
            WorldStepEvents events;
            WorldState const next = stepOnce(soloWorld(shooter), firing(shooter), map, &events);
            ASSERT_FALSE(events.fires.empty()) << what << ": setup: did not fire";
            std::size_t const checked = expectOriginsAreFirePositions(next, events, what);
            EXPECT_GT(checked, 0u) << what << ": no fired round is in the world";
            if (events.fires.size() > 1) saw_multi_pellet = true;
        }
    }
    EXPECT_TRUE(saw_multi_pellet) << "setup: no weapon fired more than one pellet";
}

WeaponType armGrenadeFor(suit::SuitType suit) {
    for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (!weapon::isArmThrowable(w) || weapon::projectile(w) == weapon::ProjectileType::k_none)
            continue;
        if (armItemForWeapon(w) != ArmItem::k_grenade) continue;
        PlayerState const base = shooterAt(suit, pointAt(0, 0, 0));
        if (weaponFitsLoadout(Loadout{suit, base.spawn.loadout.weapons}, InventorySlot::k_arm, w))
            return w;
    }
    return WeaponType::k_none;
}

// Hold the throw for a while, then release.
PlayerInputState throwing(int t, PlayerState const& p) {
    PlayerInputState in = aimedInput(p);
    in.intents.throw_held = t < 20;
    return in;
}

TEST(ProjectileOriginTest, AThrownGrenadesOriginIsItsFireEventsPosition) {
    GameMap const map = wideFlatFloor();
    for (suit::SuitType const suit : allSuits()) {
        WeaponType const grenade = armGrenadeFor(suit);
        ASSERT_NE(grenade, WeaponType::k_none) << nameOf(suit);
        PlayerState shooter = shooterAt(suit, pointAt(0, 0, 0));
        giveArm(shooter, grenade);
        WorldState world = soloWorld(shooter);
        bool thrown = false;
        for (int t = 0; t < 200 && !thrown; ++t) {
            WorldStepEvents events;
            world = stepOnce(world, throwing(t, world.agents[0]), map, &events);
            if (events.fires.empty()) continue;
            thrown = true;
            EXPECT_GT(expectOriginsAreFirePositions(world, events, nameOf(suit)), 0u)
                << nameOf(suit) << ": the thrown round is not in the world";
        }
        EXPECT_TRUE(thrown) << nameOf(suit) << ": setup: never threw";
    }
}

// A fire decided at one tick and applied two ticks later spawns a late round that catch-up
// steps; its origin is still its FireEvent's position.
TEST(ProjectileOriginTest, ALateRoundKeepsItsFireEventsPositionThroughCatchUp) {
    GameMap const map = wideFlatFloor();
    constexpr suit::SuitType k_suit = suit::SuitType::k_medium;
    std::optional<Pick> chosen;
    for (Pick const& p : carriable(k_suit)) {
        if (weapon::describe(p.weapon).firing.pellets == 1 && p.slot != InventorySlot::k_arm) {
            chosen = p;
            break;
        }
    }
    ASSERT_TRUE(chosen.has_value()) << "setup: no single-pellet hand weapon";
    PlayerState shooter = shooterAt(k_suit, pointAt(0, 0, 0));
    equip(shooter, *chosen);
    WorldState const w0 = soloWorld(shooter);

    WorldStepEvents decided_events;
    (void)stepOnce(w0, firing(shooter), map, &decided_events);
    std::optional<AgentAction> shot;
    for (AgentActionRecord const& r : decided_events.actions) {
        if (r.agent_id == k_shooter && r.action.kind == ActionKind::k_fire) shot = r.action;
    }
    ASSERT_TRUE(shot.has_value()) << "setup: did not fire";
    shot->seq = 1;

    WorldState before = w0;
    for (int i = 0; i < 3; ++i) before = stepOnce(before, aimedInput(shooter), map, nullptr);
    PlayerControls controls;
    controls.tick = before.tick + k_physics_tick_ns * ns;
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(controls, std::vector<AgentAction>{*shot}));
    WorldStepEvents events;
    WorldState const late = stepWorld(before, wi, map, nullptr, &events);
    ASSERT_TRUE(events.rejected_actions.empty()) << "setup: the late fire was refused";
    FireEvent const* fire = findFire(events, shot->first_projectile_id);
    ASSERT_NE(fire, nullptr);
    ProjectileState const* round = findRound(late, shot->first_projectile_id);
    ASSERT_NE(round, nullptr);
    expectPoint(round->spawn.origin, fire->position, "late round");
    EXPECT_FALSE(samePoint(round->live.position, fire->position))
        << "setup: the late round was stepped off its fire position";
}

// A turret round fired by stepWorld: its origin is its FireEvent's position.
TEST(ProjectileOriginTest, AProtectorRoundsOriginIsItsFireEventsPosition) {
    GameMap const map = wideFlatFloor();
    DeployableState turret;
    turret.spawn.id = 1;
    turret.spawn.owner = 4;
    turret.spawn.team_id = 1;
    turret.spawn.kind = DeployableKind::k_protector_turret;
    turret.live.center = pointAt(0, 0, 1000);
    turret.live.hitpoints = extension<weapon::Protector>(WeaponType::k_protector)->hitpoints;
    turret.spawn.hitpoints_max = turret.live.hitpoints;

    ProjectileState disc;
    disc.spawn.id = 77;
    disc.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    disc.spawn.owner = 99;
    disc.spawn.owner_team = 2;
    disc.live.motion = ProjectileMotion::k_free;
    disc.live.position = pointAt(5000, 0, 1000);
    disc.live.prev_position = disc.live.position;
    disc.live.velocity = Vec3<ExactSpeed>{-1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};

    WorldState world;
    world.rules.constraint = freeHeading();
    world.deployables.push_back(turret);
    world.projectiles.push_back(disc);

    WorldStepEvents events;
    WorldState const next = stepWorld(world, WorldInput{}, map, nullptr, &events);
    std::size_t turret_fires = 0;
    for (FireEvent const& f : events.fires) {
        if (f.projectile_id == disc.spawn.id) continue;
        ++turret_fires;
        ProjectileState const* r = findRound(next, f.projectile_id);
        ASSERT_NE(r, nullptr);
        expectPoint(r->spawn.origin, f.position, "protector round");
    }
    EXPECT_GT(turret_fires, 0u) << "setup: the turret did not fire";
}

// A team-1 author carrying team 2's flag.
WorldState carrying(PlayerState author) {
    author.spawn.team_id = 1;
    author.live.arm.item = ArmItem::k_flag;
    author.live.arm.items_ready = 1;
    WorldState w = soloWorld(author);
    FlagState carried;
    carried.spawn.team_id = 2;
    carried.spawn.stand = pointAt(60'000, 0, 0);
    carried.live.position = author.live.body.position;
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = k_shooter;
    w.flags = {carried};
    return w;
}

// The flag round's first position is where it entered the world: its prev_position in the tick
// it first appears (it takes its first step in that tick).
TEST(ProjectileOriginTest, AThrownFlagsOriginIsItsFirstPosition) {
    GameMap const map = wideFlatFloor();
    for (suit::SuitType const suit : allSuits()) {
        WorldState world = carrying(shooterAt(suit, pointAt(0, 0, 0)));
        std::optional<Vec3Point<ExactLength>> origin;
        for (int t = 0; t < 200; ++t) {
            WorldState const next = stepOnce(world, throwing(t, world.agents[0]), map, nullptr);
            for (ProjectileState const& p : next.projectiles) {
                if ((p.spawn.id & k_flag_projectile_id_flag) == 0) continue;
                if (!origin) {
                    expectPoint(p.spawn.origin, p.live.prev_position,
                                nameOf(suit) + " at the throw");
                    origin = p.spawn.origin;
                } else {
                    expectPoint(p.spawn.origin, *origin, nameOf(suit) + " later");
                }
            }
            world = next;
            if (origin && t > 40) break;
        }
        EXPECT_TRUE(origin.has_value()) << nameOf(suit) << ": setup: the flag was never thrown";
    }
}

// A disc fired level into the skatepark entrance wall from a light capsule touching it: launch
// clearance moves the round onto the capsule axis, and its origin is that moved point.
TEST(ProjectileOriginTest, ALaunchClearedRoundsOriginIsTheSafePointItsFireEventReports) {
    static GameMap const k_map = loadMap("maps/ubd_skatepark.ubdmap");
    constexpr suit::SuitType k_suit = suit::SuitType::k_light;
    std::int64_t const face_x = 137'000;
    std::int64_t const muzzle_z = 63'800;
    auto const height_mm = std::llround(suitCapsule(k_suit).heightMm().numerical_value_in(mm));
    auto const radius_mm = std::llround(suitCapsule(k_suit).radiusMm().numerical_value_in(mm));

    PlayerState p =
        shooterAt(k_suit, pointAt(face_x - radius_mm - 1, 200'000, muzzle_z - height_mm * 3 / 4));
    p.live.body.grounded = false;
    putInSlot(p, InventorySlot::k_weapon_1, WeaponType::k_disc_launcher_s);
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState in;
    in.controls.aim_target = pointAt(face_x + 50'000, 200'000, muzzle_z);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    WorldStepEvents events;
    WorldState const next = stepOnce(soloWorld(p), in, k_map, &events);
    ASSERT_EQ(events.fires.size(), 1u) << "setup: the shot is fired";
    FireEvent const& fire = events.fires[0];
    ASSERT_TRUE(samePoint(fire.position, launchSafePoint(next.agents[0], fire.position)))
        << "setup: the round was moved onto the shooter's capsule axis";
    ProjectileState const* round = findRound(next, fire.projectile_id);
    ASSERT_NE(round, nullptr) << "setup: the round survives its spawn tick";
    expectPoint(round->spawn.origin, fire.position, "launch-cleared round");
}

// --- carry ---------------------------------------------------------------------------------------

ProjectileState flyingRound(Vec3Point<ExactLength> at, Vec3<ExactSpeed> v) {
    ProjectileState r;
    r.spawn.id = 4242;
    r.spawn.owner = k_shooter;
    r.spawn.owner_team = 1;
    r.spawn.weapon = WeaponType::k_disc_launcher_s;
    r.spawn.spawn_timestamp = tickFromNanos(7 * k_physics_tick_ns);
    r.spawn.origin = pointAt(-321, 654, 987);
    r.live.position = at;
    r.live.prev_position = at;
    r.live.velocity = v;
    return r;
}

void expectSameSpawn(ProjectileSpawn const& got, ProjectileSpawn const& want,
                     std::string const& what) {
    EXPECT_EQ(got.id, want.id) << what;
    EXPECT_EQ(got.owner, want.owner) << what;
    EXPECT_EQ(got.owner_team, want.owner_team) << what;
    EXPECT_EQ(got.spawn_timestamp, want.spawn_timestamp) << what;
    EXPECT_EQ(got.weapon, want.weapon) << what;
    expectPoint(got.origin, want.origin, what);
}

TEST(ProjectileOriginTest, StepProjectileLeavesTheWholeSpawnUnchangedOverOneAndTenTicks) {
    GameMap const map = flatFloor();
    for (int const n : {1, 10}) {
        ProjectileState const start = flyingRound(
            pointAt(0, 0, 3000), Vec3<ExactSpeed>{2000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
        ProjectileState r = start;
        for (int i = 0; i < n; ++i) {
            r = stepProjectile(r, map, tickFromNanos((8 + i) * k_physics_tick_ns), freeHeading());
        }
        ASSERT_FALSE(samePoint(r.live.position, start.live.position)) << "setup: it moved";
        expectSameSpawn(r.spawn, start.spawn, std::to_string(n) + " ticks");
    }
}

TEST(ProjectileOriginTest, ARoundLeavingTheMapKeepsItsOrigin) {
    GameMap const map = flatFloor();
    Length const half = map.width_m * 1000.0 / 2.0 * mm;
    auto const edge_mm = static_cast<std::int64_t>(half.numerical_value_in(mm));
    ProjectileState r =
        flyingRound(pointAt(edge_mm - 100, 0, 3000),
                    Vec3<ExactSpeed>{40'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    ProjectileSpawn const spawn = r.spawn;
    bool left = false;
    for (int i = 0; i < 5; ++i) {
        r = stepProjectile(r, map, tickFromNanos((8 + i) * k_physics_tick_ns), freeHeading());
        left = left || r.live.left_map_at.has_value();
        expectSameSpawn(r.spawn, spawn, "tick " + std::to_string(i));
    }
    EXPECT_TRUE(left) << "setup: the round left the map";
}

TEST(ProjectileOriginTest, ASliceClampedStepKeepsTheOriginWhileItMovesThePosition) {
    GameMap const map = flatFloor();
    ProjectileState r = flyingRound(
        pointAt(0, 1500, 3000), Vec3<ExactSpeed>{2000 * (mm / s), 3000 * (mm / s), 0 * (mm / s)});
    ProjectileSpawn const spawn = r.spawn;
    ProjectileState const free_end =
        stepProjectile(r, map, tickFromNanos(8 * k_physics_tick_ns), freeHeading());
    r = stepProjectile(r, map, tickFromNanos(8 * k_physics_tick_ns), clampedTo(Slice{}));
    EXPECT_FALSE(samePoint(r.live.position, free_end.live.position))
        << "setup: the slice clamp moved the position";
    expectSameSpawn(r.spawn, spawn, "clamped");
}

}  // namespace
}  // namespace unbound
