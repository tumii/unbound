/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld as the app runs it: a world clamped to a slice off both axes,
// a shooter in the plane looking along the slice and aiming steeply up behind itself. Its aim's
// heading stays on the slice line, every launch (fire, grenade throw, flag throw, grapple cast)
// leaves the basis the action gate derives with the world's plane, and the decided actions
// replayed as authored ones are accepted and give the same world.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 11;
constexpr SnapshotSections k_everything = SnapshotSections::k_full | SnapshotSections::k_loadouts;
double const k_pi = std::numbers::pi;
double const k_deg = k_pi / 180.0;
double const k_slice_yaw = 30.0 * k_deg;
// Far enough that rounding the aim point to whole mm moves its heading little.
constexpr double k_aim_range_mm = 100'000.0;

Slice slice() {
    Slice s;
    s.direction = Vec3d{std::cos(k_slice_yaw), std::sin(k_slice_yaw), 0.0};
    return s;
}

WorldState worldWith(PlayerState const& p, bool clamped) {
    WorldState w;
    w.rules.slice = slice();
    w.rules.constraint = clamped ? clampedTo(w.rules.slice) : freeHeading();
    w.agents.push_back(p);
    return w;
}

double yawGap(double a, double b) {
    double g = std::remainder(a - b, 2.0 * k_pi);
    return std::abs(g);
}

// Distance of a yaw from the slice line (either end).
double offLine(double yaw) {
    return std::min(yawGap(yaw, k_slice_yaw), yawGap(yaw, k_slice_yaw + k_pi));
}

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

FireEvent const* findFire(WorldStepEvents const& e, std::uint64_t id) {
    for (FireEvent const& f : e.fires) {
        if (f.projectile_id == id) return &f;
    }
    return nullptr;
}

// A medium suit at the slice origin with full pools, the view level along the slice and a pistol
// in k_weapon_1.
PlayerState shooter() {
    PlayerState p;
    p.spawn.agent_id = k_shooter;
    p.spawn.suit_type = suit::SuitType::k_medium;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.grounded = true;
    p.live.look.view_yaw = yawToQuantum(k_slice_yaw);
    p.live.look.view_pitch = 0;
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    p.spawn.loadout.weapons[slot] = WeaponType::k_pistol;
    p.live.slots.magazine_rounds[slot] = magazineRounds(WeaponType::k_pistol);
    p.live.slots.current = static_cast<std::uint8_t>(slot);
    p.live.arm.items_ready = armCapacity(p.spawn.suit_type, p.live.arm.item);
    return p;
}

void giveArm(PlayerState& p, WeaponType w) {
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
    p.spawn.arm_weapon = w;
    p.live.arm.item = armItemForWeapon(w);
    p.live.arm.items_ready = armCapacity(p.spawn.suit_type, p.live.arm.item);
}

WeaponType armGrenade(suit::SuitType suit) {
    for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (!weapon::isArmThrowable(w) || weapon::projectile(w) == weapon::ProjectileType::k_none)
            continue;
        if (armItemForWeapon(w) != ArmItem::k_grenade) continue;
        if (weaponFitsLoadout(Loadout{suit, shooter().spawn.loadout.weapons}, InventorySlot::k_arm,
                              w))
            return w;
    }
    return WeaponType::k_none;
}

// The aim point in the plane behind `p`'s eye at `elevation`, rounded to whole mm.
Vec3Point<ExactLength> behindAt(PlayerState const& p, double elevation) {
    Vec3<Length> const eye = eyePoint(p);
    double const h = -k_aim_range_mm * std::cos(elevation);
    Vec3<Length> const t =
        eye + Vec3<Length>{h * std::cos(k_slice_yaw) * mm, h * std::sin(k_slice_yaw) * mm,
                           k_aim_range_mm * std::sin(elevation) * mm};
    return Vec3Point<ExactLength>{std::llround(t.x.numerical_value_in(mm)) * mm,
                                  std::llround(t.y.numerical_value_in(mm)) * mm,
                                  std::llround(t.z.numerical_value_in(mm)) * mm};
}

// How far off the slice line rounding the aim point to whole mm can turn its heading.
double roundingSlack(double elevation) { return 1.0 / (k_aim_range_mm * std::cos(elevation)); }

PlayerInputState aimedAt(PlayerState const& p, Vec3Point<ExactLength> target) {
    PlayerInputState in;
    in.controls.view_yaw = p.live.look.view_yaw;
    in.controls.view_pitch = p.live.look.view_pitch;
    in.controls.aim_target = target;
    return in;
}

// One tick of the decide path and, from the same world, the apply path with the decided actions
// as authored.
struct Tick {
    PlayerInputState in;
    WorldState decided;
    WorldStepEvents events;
    std::vector<AgentAction> actions;
    WorldState applied;
    WorldStepEvents applied_events;
};

Tick stepBoth(WorldState const& prev, PlayerInputState in, GameMap const& map) {
    Tick t;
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

void expectJudgedAlike(Tick const& t, std::string const& what) {
    EXPECT_TRUE(t.applied_events.rejected_actions.empty()) << what;
    EXPECT_EQ(serializeWorldState(t.decided, k_everything),
              serializeWorldState(t.applied, k_everything))
        << what << ": the applied world differs from the decided one";
    ASSERT_EQ(t.events.fires.size(), t.applied_events.fires.size()) << what;
    for (std::size_t i = 0; i < t.events.fires.size(); ++i) {
        EXPECT_TRUE(samePoint(t.events.fires[i].position, t.applied_events.fires[i].position))
            << what << " fire " << i;
        EXPECT_EQ(t.events.fires[i].velocity.x, t.applied_events.fires[i].velocity.x) << what;
        EXPECT_EQ(t.events.fires[i].velocity.y, t.applied_events.fires[i].velocity.y) << what;
        EXPECT_EQ(t.events.fires[i].velocity.z, t.applied_events.fires[i].velocity.z) << what;
    }
}

// Holds the throw key for a while, then releases, until the shooter performs `kind`.
std::optional<Tick> throwUntil(WorldState world, GameMap const& map, ActionKind kind,
                               Vec3Point<ExactLength> target) {
    for (int t = 0; t < 200; ++t) {
        PlayerState const* me = findAgent(world, k_shooter);
        if (me == nullptr) return std::nullopt;
        PlayerInputState in = aimedAt(*me, target);
        in.intents.throw_held = t < 20;
        Tick tick = stepBoth(world, in, map);
        if (actionOf(tick, kind).has_value()) return tick;
        world = tick.decided;
    }
    return std::nullopt;
}

std::vector<double> steepBehind() {
    return {76.0 * k_deg, 80.0 * k_deg, 84.0 * k_deg, 89.0 * k_deg};
}

TEST(SideViewAimSmokeTest, ASteepShotBehindKeepsTheHeadingOnTheSliceAndLeavesTheGatesMuzzle) {
    GameMap const map = flatFloor();
    for (double const e : steepBehind()) {
        std::string const what = "elevation " + std::to_string(e / k_deg);
        PlayerState const p = shooter();
        WorldState const world = worldWith(p, true);
        PlayerInputState in = aimedAt(p, behindAt(p, e));
        in.controls.fire_held = true;
        in.intents.fire_pressed = true;
        Tick const t = stepBoth(world, in, map);
        std::optional<AgentAction> const shot = actionOf(t, ActionKind::k_fire);
        ASSERT_TRUE(shot.has_value()) << what << ": did not fire";
        PlayerState const* a = findAgent(t.decided, k_shooter);
        ASSERT_NE(a, nullptr);
        std::optional<Slice> const plane = effectiveConstraint(t.decided).plane;
        ASSERT_TRUE(plane.has_value());

        WeaponAim const aim = weaponAimOf(*a, plane);
        EXPECT_LE(offLine(std::atan2(aim.frame.y, aim.frame.x)), roundingSlack(e)) << what;

        Vec3Point<ExactLength> const expected =
            tickStartLaunchBasis(*a,
                                 fireLaunchBasis(*a, effectiveAimTarget(*a, in.controls.aim_target),
                                                 shot->first_projectile_id, plane))
                .origin;
        FireEvent const* fire = findFire(t.events, shot->first_projectile_id);
        ASSERT_NE(fire, nullptr) << what;
        EXPECT_TRUE(samePoint(fire->position, expected)) << what;

        expectJudgedAlike(t, what + " fire");
    }
}

TEST(SideViewAimSmokeTest, TheSameShotInAFreeHeadingWorldTurnsFarOffTheSlice) {
    GameMap const map = flatFloor();
    PlayerState const p = shooter();
    WorldState const world = worldWith(p, false);
    PlayerInputState in = aimedAt(p, behindAt(p, 80.0 * k_deg));
    Tick const t = stepBoth(world, in, map);
    PlayerState const* a = findAgent(t.decided, k_shooter);
    ASSERT_NE(a, nullptr);
    ASSERT_FALSE(effectiveConstraint(t.decided).plane.has_value());
    WeaponAim const aim = weaponAimOf(*a, effectiveConstraint(t.decided).plane);
    EXPECT_GT(offLine(std::atan2(aim.frame.y, aim.frame.x)), 45.0 * k_deg);
}

TEST(SideViewAimSmokeTest, AGrenadeThrownSteeplyBehindLeavesTheGatesThrowOrigin) {
    GameMap const map = flatFloor();
    for (double const e : {80.0 * k_deg, 89.0 * k_deg}) {
        PlayerState p = shooter();
        WeaponType const grenade = armGrenade(p.spawn.suit_type);
        ASSERT_NE(grenade, WeaponType::k_none);
        giveArm(p, grenade);
        Vec3Point<ExactLength> const target = behindAt(p, e);
        std::optional<Tick> const t =
            throwUntil(worldWith(p, true), map, ActionKind::k_arm_throw, target);
        ASSERT_TRUE(t.has_value()) << "never threw";
        PlayerState const* a = findAgent(t->decided, k_shooter);
        ASSERT_NE(a, nullptr);
        std::optional<Slice> const plane = effectiveConstraint(t->decided).plane;
        AgentAction const thrown = *actionOf(*t, ActionKind::k_arm_throw);
        Vec3Point<ExactLength> const expected =
            tickStartLaunchBasis(*a, throwLaunchBasis(*a, effectiveAimTarget(*a, target), plane))
                .origin;
        EXPECT_TRUE(samePoint(thrown.basis.origin, expected)) << e;
        FireEvent const* fire = findFire(t->events, thrown.first_projectile_id);
        ASSERT_NE(fire, nullptr);
        EXPECT_TRUE(samePoint(fire->position, expected)) << e;
        expectJudgedAlike(*t, "grenade throw");
    }
}

TEST(SideViewAimSmokeTest, AFlagThrownSteeplyBehindLeavesTheGatesThrowOrigin) {
    GameMap const map = flatFloor();
    for (double const e : {80.0 * k_deg, 89.0 * k_deg}) {
        PlayerState p = shooter();
        p.spawn.team_id = 1;
        p.live.arm.item = ArmItem::k_flag;
        p.live.arm.items_ready = 1;
        WorldState w = worldWith(p, true);
        FlagState carried;
        carried.spawn.team_id = 2;
        carried.spawn.stand = Vec3Point<ExactLength>{6'000 * mm, 0 * mm, 0 * mm};
        carried.live.position = p.live.body.position;
        carried.live.phase = FlagPhase::k_carried;
        carried.live.holder = k_shooter;
        w.flags = {carried};
        Vec3Point<ExactLength> const target = behindAt(p, e);
        std::optional<Tick> const t = throwUntil(w, map, ActionKind::k_arm_throw, target);
        ASSERT_TRUE(t.has_value()) << "the flag was never thrown";
        PlayerState const* a = findAgent(t->decided, k_shooter);
        ASSERT_NE(a, nullptr);
        std::optional<Slice> const plane = effectiveConstraint(t->decided).plane;
        AgentAction const thrown = *actionOf(*t, ActionKind::k_arm_throw);
        Vec3Point<ExactLength> const expected =
            tickStartLaunchBasis(*a,
                                 flagThrowLaunchBasis(*a, effectiveAimTarget(*a, target), plane))
                .origin;
        EXPECT_TRUE(samePoint(thrown.basis.origin, expected)) << e;
        expectJudgedAlike(*t, "flag throw");
    }
}

TEST(SideViewAimSmokeTest, AGrappleCastSteeplyBehindLeavesTheGatesGrappleMuzzle) {
    GameMap const map = flatFloor();
    for (double const e : {80.0 * k_deg, 89.0 * k_deg}) {
        PlayerState p = shooter();
        giveArm(p, WeaponType::k_grapple);
        Vec3Point<ExactLength> const target = behindAt(p, e);
        std::optional<Tick> const t =
            throwUntil(worldWith(p, true), map, ActionKind::k_grapple_cast, target);
        ASSERT_TRUE(t.has_value()) << "the grapple never cast";
        PlayerState const* a = findAgent(t->decided, k_shooter);
        ASSERT_NE(a, nullptr);
        std::optional<Slice> const plane = effectiveConstraint(t->decided).plane;
        AgentAction const cast = *actionOf(*t, ActionKind::k_grapple_cast);
        Vec3Point<ExactLength> const expected =
            grappleLaunchBasis(*a, effectiveAimTarget(*a, target), plane).origin;
        EXPECT_TRUE(samePoint(cast.basis.origin, expected)) << e;
        // The in-time cast's hook starts at the cast's basis origin and takes its first flight
        // step in the same tick: one tick of its launch velocity from there.
        EXPECT_EQ(a->live.grapple.phase, GrapplePhase::k_flying) << e;
        Vec3<Length> const flown =
            Vec3<Length>{a->live.grapple.anchor.x, a->live.grapple.anchor.y,
                         a->live.grapple.anchor.z} -
            Vec3<Length>{cast.basis.origin.x, cast.basis.origin.y, cast.basis.origin.z};
        Vec3<ExactSpeed> const v = a->live.grapple.hook_velocity;
        double const dt_s = static_cast<double>(k_physics_tick_ns) * 1e-9;
        Vec3<Length> const step{static_cast<double>(v.x.numerical_value_in(mm / s)) * dt_s * mm,
                                static_cast<double>(v.y.numerical_value_in(mm / s)) * dt_s * mm,
                                static_cast<double>(v.z.numerical_value_in(mm / s)) * dt_s * mm};
        EXPECT_QUANTITY_NEAR(magnitude(flown - step), 0.0 * mm, 1.0 * mm) << e;
        expectJudgedAlike(*t, "grapple cast");
    }
}

}  // namespace
}  // namespace unbound
