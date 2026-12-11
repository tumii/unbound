/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Fires, projectile throws and flag throws launch from the pose drawn at the start of the spawn
// tick (`tickStartLaunchBasis`, action_gate.hpp): the function itself, the decide path of
// stepWorld for every suit and hold class, the server judge, `ballisticLaunch`, and the convergence
// of a still shooter's rounds on its aim point for every carriable projectile weapon.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/ballistic_aim.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 9;
constexpr SnapshotSections k_everything = SnapshotSections::k_full | SnapshotSections::k_loadouts;
// A view yaw off both axes (about 27 degrees).
constexpr std::uint16_t k_off_axis_yaw = 5000;
constexpr std::int64_t k_strafe_mm_s = 40'000;

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

Vec3<Length> asLength(Vec3Point<ExactLength> const& p) { return Vec3<Length>{p.x, p.y, p.z}; }

Vec3Point<ExactLength> roundedPoint(Vec3<Length> const& p) {
    return pointAt(std::llround(p.x.numerical_value_in(mm)),
                   std::llround(p.y.numerical_value_in(mm)),
                   std::llround(p.z.numerical_value_in(mm)));
}

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

bool sameVelocity(Vec3<ExactSpeed> const& a, Vec3<ExactSpeed> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

bool sameBasis(LaunchBasis const& a, LaunchBasis const& b) {
    return samePoint(a.origin, b.origin) && samePoint(a.aim_target, b.aim_target) &&
           sameVelocity(a.shooter_velocity, b.shooter_velocity) && a.yaw == b.yaw &&
           a.pitch == b.pitch;
}

bool sameFire(FireEvent const& a, FireEvent const& b) {
    return a.tick == b.tick && a.owner == b.owner && a.projectile_id == b.projectile_id &&
           a.weapon == b.weapon && samePoint(a.position, b.position) &&
           sameVelocity(a.velocity, b.velocity);
}

Length displacement(PlayerState const& a) {
    return magnitude(asLength(a.live.body.position) - asLength(a.live.body.prev_position));
}

std::vector<suit::SuitType> allSuits() {
    std::vector<suit::SuitType> out;
    for (auto i = 0U; i < toUnderlying(suit::SuitType::k_count); ++i) {
        out.push_back(static_cast<suit::SuitType>(i));
    }
    return out;
}

std::string nameOf(suit::SuitType s) { return std::string(suit::describe(s).name); }

// A flat floor 200 m across, centred on the origin (flatFloor is 16 m).
GameMap wideFloor() {
    constexpr std::uint32_t k_n = 101;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

// --- tickStartLaunchBasis ---

LaunchBasis someBasis() {
    LaunchBasis b;
    b.origin = pointAt(1234, -567, 1890);
    b.aim_target = pointAt(40'000, 3000, -200);
    b.shooter_velocity = Vec3<ExactSpeed>{1500 * (mm / s), -700 * (mm / s), 320 * (mm / s)};
    b.yaw = 12'345;
    b.pitch = -2100;
    return b;
}

PlayerState authorMoved(Vec3Point<ExactLength> prev, Vec3Point<ExactLength> now) {
    PlayerState p;
    p.spawn.agent_id = k_shooter;
    p.live.body.prev_position = prev;
    p.live.body.position = now;
    return p;
}

TEST(TickStartLaunchBasisTest, AStillAuthorGetsTheBasisBackFieldForField) {
    LaunchBasis const basis = someBasis();
    for (Vec3Point<ExactLength> const at :
         {pointAt(0, 0, 0), pointAt(5000, -3000, 1200), pointAt(-70'000, 2, -9)}) {
        EXPECT_TRUE(sameBasis(tickStartLaunchBasis(authorMoved(at, at), basis), basis));
    }
}

TEST(TickStartLaunchBasisTest, AMovingAuthorsOriginMovesBackByTheDisplacementAndNothingElse) {
    struct Case {
        std::string name;
        std::int64_t dx, dy, dz;
    };
    std::vector<Case> const cases{
        {"+1 mm x", 1, 0, 0},          {"-1 mm x", -1, 0, 0},       {"+1 mm y", 0, 1, 0},
        {"-1 mm y", 0, -1, 0},         {"+1 mm z", 0, 0, 1},        {"-1 mm z", 0, 0, -1},
        {"mixed signs", 310, -205, 0}, {"all axes", -150, 72, -41}, {"2 m along x", 2000, 0, 0},
        {"2 m down", 0, 0, -2000},
    };
    LaunchBasis const basis = someBasis();
    Vec3Point<ExactLength> const prev = pointAt(4000, -2500, 800);
    for (Case const& c : cases) {
        Vec3Point<ExactLength> const now = pointAt(4000 + c.dx, -2500 + c.dy, 800 + c.dz);
        LaunchBasis const moved = tickStartLaunchBasis(authorMoved(prev, now), basis);
        EXPECT_EQ(moved.origin.x, basis.origin.x - c.dx * mm) << c.name;
        EXPECT_EQ(moved.origin.y, basis.origin.y - c.dy * mm) << c.name;
        EXPECT_EQ(moved.origin.z, basis.origin.z - c.dz * mm) << c.name;
        LaunchBasis rest = moved;
        rest.origin = basis.origin;
        EXPECT_TRUE(sameBasis(rest, basis)) << c.name << ": a field other than origin changed";
    }
}

TEST(TickStartLaunchBasisTest, ReadsOnlyThePositionAndThePrevPosition) {
    PlayerState a = authorMoved(pointAt(100, 200, 300), pointAt(-250, 640, 90));
    PlayerState b = a;
    b.spawn.suit_type = suit::SuitType::k_heavy;
    a.spawn.suit_type = suit::SuitType::k_light;
    b.live.look.view_yaw = 30'000;
    b.live.look.view_pitch = -4000;
    b.live.look.aim_target = pointAt(9000, 9000, 9000);
    b.live.body.velocity = Vec3<ExactSpeed>{30'000 * (mm / s), 0 * (mm / s), -9000 * (mm / s)};
    b.live.body.grounded = !a.live.body.grounded;
    b.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        WeaponType::k_disc_launcher_s;
    b.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    LaunchBasis const basis = someBasis();
    EXPECT_TRUE(sameBasis(tickStartLaunchBasis(a, basis), tickStartLaunchBasis(b, basis)));
}

TEST(TickStartLaunchBasisTest, AHandBuiltStateWithADefaultPrevPositionStillGetsTheFormula) {
    PlayerState p;
    p.live.body.position = pointAt(700, -300, 2500);
    LaunchBasis const basis = someBasis();
    LaunchBasis const moved = tickStartLaunchBasis(p, basis);
    EXPECT_EQ(moved.origin.x, basis.origin.x - 700 * mm);
    EXPECT_EQ(moved.origin.y, basis.origin.y + 300 * mm);
    EXPECT_EQ(moved.origin.z, basis.origin.z - 2500 * mm);
}

// --- shooters ---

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

// A `suit` at `feet` with full pools, no numbered weapon, the view level at `k_off_axis_yaw` and
// the wrist laser cold.
PlayerState shooterAt(suit::SuitType suit, Vec3Point<ExactLength> feet) {
    PlayerState p;
    p.spawn.agent_id = k_shooter;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = feet.z == 0 * mm;
    p.live.look.view_yaw = k_off_axis_yaw;
    p.live.look.view_pitch = 0;
    p.live.look.laser_warmup_ns = 0 * ns;
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        p.spawn.loadout.weapons[static_cast<std::size_t>(s)] = WeaponType::k_none;
    }
    p.live.arm.items_ready = armCapacity(suit, p.live.arm.item);
    return p;
}

// The view's horizontal forward and right (level view).
Vec3<double> viewForward() {
    double const yaw = yawFromQuantum(k_off_axis_yaw);
    return Vec3<double>{std::cos(yaw), std::sin(yaw), 0.0};
}
Vec3<double> viewRight() {
    double const yaw = yawFromQuantum(k_off_axis_yaw);
    return Vec3<double>{std::sin(yaw), -std::cos(yaw), 0.0};
}

// Mid-air, 20 m up, strafing perpendicular to its level view at 40 m/s.
PlayerState strafingShooter(suit::SuitType suit) {
    PlayerState p = shooterAt(suit, pointAt(0, 0, 20'000));
    Vec3<double> const r = viewRight();
    p.live.body.velocity = Vec3<ExactSpeed>{
        std::llround(static_cast<double>(k_strafe_mm_s) * r.x) * (mm / s),
        std::llround(static_cast<double>(k_strafe_mm_s) * r.y) * (mm / s), 0 * (mm / s)};
    return p;
}

// Controls holding the view and an aim point on the view ray 50 m out of `p`'s eye.
PlayerInputState aimedInput(PlayerState const& p) {
    PlayerInputState in;
    in.controls.view_yaw = p.live.look.view_yaw;
    in.controls.view_pitch = p.live.look.view_pitch;
    in.controls.aim_target = roundedPoint(eyePoint(p) + aimDirFromViewAngles(p) * (50'000.0 * mm));
    return in;
}

// A free-heading world holding `p` alone.
WorldState soloWorld(PlayerState const& p) {
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents.push_back(p);
    return w;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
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

bool isFireable(WeaponType w) {
    return weapon::describe(w).firing.pellets > 0 &&
           weapon::projectile(w) != weapon::ProjectileType::k_none;
}

struct Pick {
    InventorySlot slot;
    WeaponType weapon;
    HoldClass hold;
};

constexpr std::array<InventorySlot, 5> k_carrier_slots{
    InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
    InventorySlot::k_weapon_4, InventorySlot::k_arm};

// Every projectile weapon `suit` may carry alone in each carrier slot (`weaponFitsLoadout`), the
// arm slot only for a weapon the arm fires.
std::vector<Pick> carriable(suit::SuitType suit) {
    std::vector<Pick> out;
    PlayerState const base = shooterAt(suit, pointAt(0, 0, 0));
    for (InventorySlot const slot : k_carrier_slots) {
        for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
            auto const w = static_cast<WeaponType>(i);
            if (!isFireable(w)) continue;
            Loadout loadout{suit, base.spawn.loadout.weapons};
            if (!weaponFitsLoadout(loadout, slot, w)) continue;
            if (slot == InventorySlot::k_arm && armItemForWeapon(w) != ArmItem::k_weapon) continue;
            loadout.weapons[static_cast<std::size_t>(slot)] = w;
            out.push_back(Pick{slot, w, holdClassForSlot(suit, slot, loadout.weapons)});
        }
    }
    return out;
}

// One weapon per hold class `suit` has.
std::vector<Pick> onePerHoldClass(suit::SuitType suit) {
    std::map<HoldClass, Pick> by_class;
    for (Pick const& p : carriable(suit)) by_class.try_emplace(p.hold, p);
    std::vector<Pick> out;
    for (auto const& [hold, pick] : by_class) out.push_back(pick);
    return out;
}

void equip(PlayerState& p, Pick const& pick) {
    if (pick.slot == InventorySlot::k_arm) giveArm(p, pick.weapon);
    putInSlot(p, pick.slot, pick.weapon);
    p.live.slots.current = static_cast<std::uint8_t>(pick.slot);
    p.live.slots.spin_ns = weaponSpinup(pick.weapon);
}

std::string label(suit::SuitType suit, Pick const& pick) {
    return nameOf(suit) + "/" + std::string(weapon::name(pick.weapon)) + " hold " +
           std::to_string(static_cast<int>(pick.hold));
}

// One tick of the decide path and, from the same world, the apply path with the decided actions
// as authored; both results.
struct Tick {
    WorldState prev;
    PlayerInputState in;
    WorldState decided;
    WorldStepEvents events;
    std::vector<AgentAction> actions;
    WorldState applied;
    WorldStepEvents applied_events;
};

Tick stepBoth(WorldState const& prev, PlayerInputState in, GameMap const& map) {
    Tick t;
    t.prev = prev;
    in.controls.tick = prev.tick + k_physics_tick_ns * ns;
    t.in = in;
    WorldInput decide_in;
    decide_in.agent_inputs.push_back(AgentInput(in));
    t.decided = stepWorld(prev, decide_in, map, nullptr, &t.events);
    std::uint64_t seq = 1;
    for (AgentActionRecord const& r : t.events.actions) {
        if (r.agent_id != k_shooter) continue;
        t.actions.push_back(r.action);
        t.actions.back().seq = seq++;
    }
    WorldInput apply_in;
    apply_in.agent_inputs.push_back(AgentInput(in.controls, t.actions));
    t.applied = stepWorld(prev, apply_in, map, nullptr, &t.applied_events);
    return t;
}

std::optional<AgentAction> actionOf(Tick const& t, ActionKind kind) {
    for (AgentAction const& a : t.actions) {
        if (a.kind == kind) return a;
    }
    return std::nullopt;
}

// The authored actions of `t` were accepted and gave the decided world and FireEvents bit for bit.
void expectApplyMatchesDecide(Tick const& t, std::string const& what) {
    EXPECT_TRUE(t.applied_events.rejected_actions.empty()) << what;
    EXPECT_EQ(serializeWorldState(t.decided, k_everything),
              serializeWorldState(t.applied, k_everything))
        << what << ": the applied world differs from the decided one";
    ASSERT_EQ(t.events.fires.size(), t.applied_events.fires.size()) << what;
    for (std::size_t i = 0; i < t.events.fires.size(); ++i) {
        EXPECT_TRUE(sameFire(t.events.fires[i], t.applied_events.fires[i]))
            << what << " fire " << i;
    }
}

// Steps `world` with `script(tick index)` until the shooter performs `kind`; that tick, or
// nullopt after `max_ticks`.
template <typename Script>
std::optional<Tick> untilAction(WorldState world, GameMap const& map, ActionKind kind,
                                int max_ticks, Script script) {
    for (int t = 0; t < max_ticks; ++t) {
        PlayerState const* me = findAgent(world, k_shooter);
        if (me == nullptr) return std::nullopt;
        Tick tick = stepBoth(world, script(t, *me), map);
        if (actionOf(tick, kind).has_value()) return tick;
        world = tick.decided;
    }
    return std::nullopt;
}

PlayerInputState firing(PlayerState const& p) {
    PlayerInputState in = aimedInput(p);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    return in;
}

// --- the decide path ---

TEST(DecidePathLaunchTest, AStrafingShootersShotLeavesTheTickStartMuzzleForEverySuitAndHoldClass) {
    GameMap const map = wideFloor();
    for (suit::SuitType const suit : allSuits()) {
        std::vector<Pick> const picks = onePerHoldClass(suit);
        ASSERT_FALSE(picks.empty()) << nameOf(suit);
        for (Pick const& pick : picks) {
            std::string const what = label(suit, pick);
            PlayerState shooter = strafingShooter(suit);
            equip(shooter, pick);
            WorldState world = soloWorld(shooter);
            PlayerInputState const in = firing(shooter);
            Tick const t = stepBoth(world, in, map);
            std::optional<AgentAction> const shot = actionOf(t, ActionKind::k_fire);
            ASSERT_TRUE(shot.has_value()) << what << ": did not fire";
            PlayerState const* a = findAgent(t.decided, k_shooter);
            ASSERT_NE(a, nullptr);
            EXPECT_GE(displacement(*a), 150.0 * mm) << what << ": the setup does not move enough";

            std::uint64_t const id = shot->first_projectile_id;
            Vec3Point<ExactLength> const expected =
                tickStartLaunchBasis(
                    *a, fireLaunchBasis(*a, effectiveAimTarget(*a, in.controls.aim_target), id))
                    .origin;
            FireEvent const* fire = findFire(t.events, id);
            ASSERT_NE(fire, nullptr) << what;
            EXPECT_TRUE(samePoint(fire->position, expected)) << what;
            ProjectileState const* round = findRound(t.decided, id);
            ASSERT_NE(round, nullptr) << what;
            EXPECT_TRUE(samePoint(round->live.prev_position, expected)) << what;

            expectApplyMatchesDecide(t, what);
        }
    }
}

// A grenade throw: hold the throw for a while, then release.
PlayerInputState throwing(int t, PlayerState const& p) {
    PlayerInputState in = aimedInput(p);
    in.intents.throw_held = t < 20;
    return in;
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

TEST(DecidePathLaunchTest, AStrafingThrowersGrenadeLeavesTheTickStartThrowOrigin) {
    GameMap const map = wideFloor();
    for (suit::SuitType const suit : allSuits()) {
        WeaponType const grenade = armGrenadeFor(suit);
        ASSERT_NE(grenade, WeaponType::k_none) << nameOf(suit);
        PlayerState shooter = strafingShooter(suit);
        giveArm(shooter, grenade);
        WorldState world = soloWorld(shooter);
        std::optional<Tick> const t =
            untilAction(world, map, ActionKind::k_arm_throw, 200, throwing);
        ASSERT_TRUE(t.has_value()) << nameOf(suit) << ": never threw";
        AgentAction const thrown = *actionOf(*t, ActionKind::k_arm_throw);
        PlayerState const* a = findAgent(t->decided, k_shooter);
        ASSERT_NE(a, nullptr);
        EXPECT_GE(displacement(*a), 150.0 * mm) << nameOf(suit);
        Vec3Point<ExactLength> const expected =
            tickStartLaunchBasis(
                *a, throwLaunchBasis(*a, effectiveAimTarget(*a, t->in.controls.aim_target)))
                .origin;
        FireEvent const* fire = findFire(t->events, thrown.first_projectile_id);
        ASSERT_NE(fire, nullptr) << nameOf(suit);
        EXPECT_TRUE(samePoint(fire->position, expected)) << nameOf(suit);
        expectApplyMatchesDecide(*t, nameOf(suit) + " grenade throw");
    }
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

// The flying flag round's `prev_position` minus the tick-start flag throw origin, at the throw.
std::optional<Vec3<Length>> flagOffsetAtThrow(WorldState const& w, GameMap const& map,
                                              std::string const& what, Length* moved) {
    std::optional<Tick> const t = untilAction(w, map, ActionKind::k_arm_throw, 200, throwing);
    EXPECT_TRUE(t.has_value()) << what << ": the flag was never thrown";
    if (!t.has_value()) return std::nullopt;
    AgentAction const thrown = *actionOf(*t, ActionKind::k_arm_throw);
    PlayerState const* a = findAgent(t->decided, k_shooter);
    if (a == nullptr) return std::nullopt;
    *moved = displacement(*a);
    Vec3Point<ExactLength> const origin =
        tickStartLaunchBasis(*a, flagThrowLaunchBasis(*a, thrown.basis.aim_target)).origin;
    expectApplyMatchesDecide(*t, what + " flag throw");
    for (ProjectileState const& p : t->decided.projectiles) {
        if ((p.spawn.id & k_flag_projectile_id_flag) == 0) continue;
        return asLength(p.live.prev_position) - asLength(origin);
    }
    ADD_FAILURE() << what << ": no flag round after the throw";
    return std::nullopt;
}

TEST(DecidePathLaunchTest, AStrafingCarriersFlagLeavesTheTickStartThrowOriginAsAStillOnesDoes) {
    GameMap const map = wideFloor();
    for (suit::SuitType const suit : allSuits()) {
        Length moving_disp = 0.0 * mm;
        Length still_disp = 0.0 * mm;
        std::optional<Vec3<Length>> const moving = flagOffsetAtThrow(
            carrying(strafingShooter(suit)), map, nameOf(suit) + " strafing", &moving_disp);
        std::optional<Vec3<Length>> const still = flagOffsetAtThrow(
            carrying(shooterAt(suit, pointAt(0, 0, 0))), map, nameOf(suit) + " still", &still_disp);
        ASSERT_TRUE(moving.has_value() && still.has_value()) << nameOf(suit);
        EXPECT_GE(moving_disp, 150.0 * mm) << nameOf(suit);
        EXPECT_QUANTITY_EQ(still_disp, 0.0 * mm) << nameOf(suit) << ": the still carrier moved";
        EXPECT_QUANTITY_NEAR(moving->x, still->x, 1e-9 * mm) << nameOf(suit);
        EXPECT_QUANTITY_NEAR(moving->y, still->y, 1e-9 * mm) << nameOf(suit);
        EXPECT_QUANTITY_NEAR(moving->z, still->z, 1e-9 * mm) << nameOf(suit);
    }
}

TEST(DecidePathLaunchTest, AStillShootersShotLeavesThePostStepMuzzle) {
    GameMap const map = wideFloor();
    for (suit::SuitType const suit : allSuits()) {
        for (Pick const& pick : onePerHoldClass(suit)) {
            std::string const what = label(suit, pick);
            PlayerState shooter = shooterAt(suit, pointAt(0, 0, 0));
            equip(shooter, pick);
            WorldState world = soloWorld(shooter);
            PlayerInputState const in = firing(shooter);
            Tick const t = stepBoth(world, in, map);
            std::optional<AgentAction> const shot = actionOf(t, ActionKind::k_fire);
            ASSERT_TRUE(shot.has_value()) << what;
            PlayerState const* a = findAgent(t.decided, k_shooter);
            ASSERT_NE(a, nullptr);
            ASSERT_TRUE(samePoint(a->live.body.position, a->live.body.prev_position))
                << what << ": the setup is not still";
            Vec3Point<ExactLength> const expected =
                fireLaunchBasis(*a, effectiveAimTarget(*a, in.controls.aim_target),
                                shot->first_projectile_id)
                    .origin;
            FireEvent const* fire = findFire(t.events, shot->first_projectile_id);
            ASSERT_NE(fire, nullptr) << what;
            EXPECT_TRUE(samePoint(fire->position, expected)) << what;
        }
    }
}

TEST(DecidePathLaunchTest, AStrafingGrappleCastLeavesTheUnmovedGrappleMuzzle) {
    GameMap const map = wideFloor();
    for (suit::SuitType const suit : allSuits()) {
        PlayerState shooter = strafingShooter(suit);
        giveArm(shooter, WeaponType::k_grapple);
        WorldState world = soloWorld(shooter);
        std::optional<Tick> const t =
            untilAction(world, map, ActionKind::k_grapple_cast, 200, throwing);
        ASSERT_TRUE(t.has_value()) << nameOf(suit) << ": never cast";
        AgentAction const cast = *actionOf(*t, ActionKind::k_grapple_cast);
        PlayerState const* a = findAgent(t->decided, k_shooter);
        ASSERT_NE(a, nullptr);
        ASSERT_GE(displacement(*a), 150.0 * mm) << nameOf(suit);
        LaunchBasis const grapple = grappleLaunchBasis(*a, cast.basis.aim_target);
        EXPECT_TRUE(samePoint(cast.basis.origin, grapple.origin)) << nameOf(suit);
        EXPECT_FALSE(samePoint(cast.basis.origin, tickStartLaunchBasis(*a, grapple).origin))
            << nameOf(suit);
    }
}

// world_state.hpp: the step's constraint is the world's; under the default clamp an off-axis aim
// point takes effect only under free heading.
TEST(DecidePathLaunchTest, AnOffAxisAimPointSteersTheRoundOnlyUnderFreeHeading) {
    GameMap const map = wideFloor();
    Pick const pick = onePerHoldClass(suit::SuitType::k_medium).front();
    PlayerState shooter = shooterAt(suit::SuitType::k_medium, pointAt(0, 0, 0));
    equip(shooter, pick);
    PlayerInputState const in = firing(shooter);
    ASSERT_NE(in.controls.aim_target->y, 0 * mm) << "fixture: the aim point must be off the slice";
    auto lateral_after = [&](WorldState world) {
        Tick const t = stepBoth(world, in, map);
        std::optional<AgentAction> const shot = actionOf(t, ActionKind::k_fire);
        EXPECT_TRUE(shot.has_value());
        WorldState w = t.decided;
        PlayerInputState idle = aimedInput(shooter);
        for (int i = 0; i < 20; ++i) {
            idle.controls.tick = w.tick + k_physics_tick_ns * ns;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(idle));
            w = stepWorld(w, wi, map);
        }
        ProjectileState const* r = shot ? findRound(w, shot->first_projectile_id) : nullptr;
        EXPECT_NE(r, nullptr);
        return r ? toMillimeters(r->live.position.y) : 0;
    };
    WorldState clamped;
    clamped.agents.push_back(shooter);
    ASSERT_TRUE(clamped.rules.constraint.clamped()) << "fixture: the default is clamped";
    EXPECT_EQ(lateral_after(clamped), 0) << "a clamped round left the slice";
    EXPECT_NE(lateral_after(soloWorld(shooter)), 0) << "a free-heading round ignored the aim point";
}

// --- the judge ---

TEST(JudgeLaunchTest, AMovingShotsOriginIsMeasuredFromTheTickStartMuzzle) {
    GameMap const map = wideFloor();
    for (suit::SuitType const suit : allSuits()) {
        Pick const pick = onePerHoldClass(suit).front();
        PlayerState shooter = strafingShooter(suit);
        equip(shooter, pick);
        WorldState world = soloWorld(shooter);
        Tick const t = stepBoth(world, firing(shooter), map);
        std::optional<AgentAction> const shot = actionOf(t, ActionKind::k_fire);
        ASSERT_TRUE(shot.has_value()) << nameOf(suit);
        PlayerState const* a = findAgent(t.decided, k_shooter);
        ASSERT_NE(a, nullptr);
        Vec3Point<ExactLength> const moved =
            tickStartLaunchBasis(
                *a, fireLaunchBasis(*a, shot->basis.aim_target, shot->first_projectile_id))
                .origin;

        // Offset along the axis the body moved most on, against the motion: an origin measured
        // from the post-step muzzle would lie beyond the tolerance already at the boundary.
        std::int64_t const dx =
            toMillimeters(a->live.body.position.x - a->live.body.prev_position.x);
        std::int64_t const dy =
            toMillimeters(a->live.body.position.y - a->live.body.prev_position.y);
        bool const along_x = std::llabs(dx) >= std::llabs(dy);
        std::int64_t const d = along_x ? dx : dy;
        ASSERT_GE(std::llabs(d), 100) << nameOf(suit);
        std::int64_t const sign = d > 0 ? -1 : 1;
        auto offset = [&](ExactLength by) {
            AgentAction moved_shot = *shot;
            moved_shot.basis.origin = moved;
            if (along_x) {
                moved_shot.basis.origin.x = moved.x + sign * by;
            } else {
                moved_shot.basis.origin.y = moved.y + sign * by;
            }
            return moved_shot;
        };
        auto verdict = [&](AgentAction const& action) {
            std::vector<AuthoredJudgement> const r =
                checkAuthoredActions(t.prev.agents[0], t.in.controls,
                                     std::vector<AgentAction>{action}, map, freeHeading(), {}, {});
            EXPECT_EQ(r.size(), 1U);
            return r.empty() ? AuthoredJudgement{} : r[0];
        };
        AuthoredJudgement const kept = verdict(offset(k_action_origin_tolerance_mm));
        EXPECT_EQ(kept.reason, std::nullopt) << nameOf(suit);
        EXPECT_FALSE(kept.rebased) << nameOf(suit);
        AuthoredJudgement const rebased = verdict(offset(k_action_origin_tolerance_mm + 1 * mm));
        EXPECT_EQ(rebased.reason, std::nullopt) << nameOf(suit);
        EXPECT_TRUE(rebased.rebased) << nameOf(suit);
        EXPECT_EQ(rebased.basis.origin.x, moved.x) << nameOf(suit);
        EXPECT_EQ(rebased.basis.origin.y, moved.y) << nameOf(suit);
        EXPECT_EQ(rebased.basis.origin.z, moved.z) << nameOf(suit);
    }
}

// --- ballisticLaunch ---

std::int16_t pitchOnFloorAhead(PlayerState const& p, double ahead_mm) {
    double const eye_z = eyePoint(p).z.numerical_value_in(mm);
    return pitchToQuantum(-std::atan2(eye_z, ahead_mm));
}

// O2 as ballisticLaunch's \detail builds it, with `basis_of` the launch basis of an aim point.
template <typename BasisOf>
Vec3Point<ExactLength> secondPassMuzzle(PlayerState const& p, Vec3Point<ExactLength> q,
                                        WeaponType w, BasisOf basis_of) {
    Vec3<Speed> const v{Speed{p.live.body.velocity.x}, Speed{p.live.body.velocity.y},
                        Speed{p.live.body.velocity.z}};
    Vec3Point<ExactLength> const o1 = basis_of(q);
    Vec3<double> const d1 = ballisticLaunchDirection(asLength(o1), asLength(q), v,
                                                     Speed{weapon::describe(w).launch_speed},
                                                     weapon::projectile(w), ballisticFlightTicks(w))
                                .direction;
    Vec3<Length> const to_q = asLength(q) - asLength(o1);
    Vec3Point<ExactLength> const t1 = roundedPoint(asLength(o1) + d1 * magnitude(to_q));
    return basis_of(t1);
}

TEST(BallisticLaunchMuzzleTest, AMovingHeavysMuzzleIsTheTickStartSecondPassMuzzle) {
    GameMap const map = wideFloor();
    WeaponType const w = WeaponType::k_mortar;
    PlayerState p = shooterAt(suit::SuitType::k_heavy, pointAt(0, 0, 0));
    putInSlot(p, InventorySlot::k_weapon_4, w);
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    p.live.look.laser_warmup_ns = k_laser_warmup_ns;
    p.live.look.guided = true;
    p.live.look.view_yaw = 0;
    p.live.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
    p.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 24'000 * (mm / s), 0 * (mm / s)};
    p.live.body.prev_position = pointAt(0, -400, 0);
    std::uint64_t const id = (k_shooter << 32U) | p.live.projectiles_spawned;
    auto const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    std::vector<PlayerState> const agents{p};
    std::optional<BallisticLaunch> const launch =
        ballisticLaunch(agents, map, freeHeading(), p, slot, id);
    ASSERT_TRUE(launch.has_value());
    Vec3Point<ExactLength> const expected =
        secondPassMuzzle(p, launch->mark, w, [&](Vec3Point<ExactLength> aim) {
            return tickStartLaunchBasis(p, fireLaunchBasis(p, aim, id)).origin;
        });
    EXPECT_TRUE(samePoint(launch->muzzle, expected));

    // Still: the same construction without the move.
    PlayerState still = p;
    still.live.body.prev_position = still.live.body.position;
    std::vector<PlayerState> const still_agents{still};
    std::optional<BallisticLaunch> const still_launch =
        ballisticLaunch(still_agents, map, freeHeading(), still, slot, id);
    ASSERT_TRUE(still_launch.has_value());
    Vec3Point<ExactLength> const still_expected = secondPassMuzzle(
        still, still_launch->mark, w,
        [&](Vec3Point<ExactLength> aim) { return fireLaunchBasis(still, aim, id).origin; });
    EXPECT_TRUE(samePoint(still_launch->muzzle, still_expected));
}

// --- convergence ---

struct Crossing {
    Length lateral;
    Length vertical;
    int ticks;
};

// Flies the round `id` of `world` with the shooter idle until it crosses the plane through `aim`
// whose normal is the level view; nullopt when it ends, sticks or settles before.
std::optional<Crossing> crossAimPlane(WorldState world, GameMap const& map, std::uint64_t id,
                                      Vec3Point<ExactLength> aim, PlayerInputState idle) {
    Vec3<double> const n = viewForward();
    Vec3<double> const r = viewRight();
    Vec3<Length> const a = asLength(aim);
    for (int ticks = 1; ticks < 2000; ++ticks) {
        ProjectileState const* round = findRound(world, id);
        if (round == nullptr || round->live.should_despawn ||
            round->live.motion != ProjectileMotion::k_free) {
            return std::nullopt;
        }
        Vec3<Length> const p0 = asLength(round->live.prev_position);
        Vec3<Length> const p1 = asLength(round->live.position);
        double const s0 = dot(p0 - a, n).numerical_value_in(mm);
        double const s1 = dot(p1 - a, n).numerical_value_in(mm);
        if (s0 < 0.0 && s1 >= 0.0) {
            Vec3<Length> const c = p0 + (p1 - p0) * (-s0 / (s1 - s0));
            return Crossing{-dot(c - a, r), c.z - a.z, ticks};
        }
        idle.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(idle));
        world = stepWorld(world, wi, map);
    }
    return std::nullopt;
}

TEST(ConvergenceTest, AStillShootersRoundCrossesTheAimPointForEveryCarriableProjectileWeapon) {
    GameMap const map = wideFloor();
    for (suit::SuitType const suit : allSuits()) {
        std::set<HoldClass> held;
        std::set<HoldClass> reached;
        for (Pick const& pick : carriable(suit)) {
            std::string const what =
                label(suit, pick) + " slot " + std::to_string(static_cast<int>(pick.slot));
            held.insert(pick.hold);
            PlayerState shooter = shooterAt(suit, pointAt(0, 0, 0));
            equip(shooter, pick);
            WorldState world = soloWorld(shooter);
            PlayerInputState const in = firing(shooter);
            Tick const t = stepBoth(world, in, map);
            std::optional<AgentAction> const shot = actionOf(t, ActionKind::k_fire);
            ASSERT_TRUE(shot.has_value()) << what << ": did not fire";
            std::size_t centre = 0;
            while (centre < weapon::describe(pick.weapon).firing.pellets &&
                   (pelletMix(pick.weapon, centre).right_mix != 0.0 ||
                    pelletMix(pick.weapon, centre).up_mix != 0.0)) {
                ++centre;
            }
            ASSERT_LT(centre, weapon::describe(pick.weapon).firing.pellets) << what;
            PlayerInputState idle = aimedInput(shooter);
            std::optional<Crossing> const x = crossAimPlane(
                t.decided, map, shot->first_projectile_id + centre, *in.controls.aim_target, idle);
            if (!x.has_value()) continue;
            reached.insert(pick.hold);
            double const speed_mm_s = static_cast<double>(
                weapon::describe(pick.weapon).launch_speed.numerical_value_in(mm / s));
            Length const bound =
                (1.0 + 0.5 * x->ticks + 50'000.0 * (std::sqrt(3.0) / 2.0) / speed_mm_s) * mm;
            EXPECT_LE(abs(x->lateral), bound) << what << " lateral, " << x->ticks << " ticks";
            if (!weapon::describe(weapon::projectile(pick.weapon)).affected_by_gravity) {
                EXPECT_LE(abs(x->vertical), bound) << what << " vertical";
            }
        }
        for (HoldClass const h : held) {
            EXPECT_TRUE(reached.contains(h)) << nameOf(suit) << ": no weapon of hold class "
                                             << static_cast<int>(h) << " reached the aim plane";
        }
    }
}

}  // namespace
}  // namespace unbound
