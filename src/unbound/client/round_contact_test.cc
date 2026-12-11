/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/round_contact.hpp"

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/buckler_dome.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 1;
constexpr std::uint64_t k_target = 2;
constexpr std::uint64_t k_other = 3;
constexpr suit::SuitType k_suit = suit::SuitType::k_light;

TickPoint ticksAfter(TickPoint t, int n) {
    return tickFromNanos(toNanos(t) + n * k_physics_tick_ns);
}

TickPoint const k_fire_tick = tickFromNanos(100 * k_physics_tick_ns);

double mmOf(Length l) { return l.numerical_value_in(mm); }
double mmOf(ExactLength l) { return static_cast<double>(toMillimeters(l)); }

// The capsule centre height of a k_suit agent standing at z = 0.
std::int64_t centreHeightMm() {
    return std::llround(suitCapsule(k_suit).heightMm().numerical_value_in(mm) / 2.0);
}

double capsuleRadiusMm() { return suitCapsule(k_suit).radiusMm().numerical_value_in(mm); }

double roundRadiusMm(ProjectileState const& p) {
    return weapon::describe(projectileBody(p)).radius.numerical_value_in(mm);
}

PlayerState agentAt(std::uint64_t id, double x_mm, double y_mm = 0.0, std::uint8_t team = 0) {
    PlayerState a = makeAgent(x_mm, 0.0, id, k_suit);
    a.live.body.position.y = exactLengthFromMm(std::llround(y_mm));
    a.live.body.prev_position = a.live.body.position;
    a.spawn.team_id = team;
    return a;
}

// A round of `w` at the capsule centre height at x = 0, flying along +x at `speed_mm_s`.
ProjectileState launch(WeaponType w, std::int64_t speed_mm_s = 50'000,
                       std::uint64_t owner = k_shooter, std::uint8_t owner_team = 0) {
    ProjectileState p;
    p.spawn.id = 77;
    p.spawn.owner = owner;
    p.spawn.owner_team = owner_team;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = k_fire_tick;
    p.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, centreHeightMm() * mm};
    p.live.prev_position = p.live.position;
    p.spawn.origin = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

std::vector<ContactTarget> targetsAt(std::vector<PlayerState> const& agents, TickPoint tick) {
    std::vector<ContactTarget> out;
    out.reserve(agents.size());
    for (PlayerState const& a : agents) out.push_back(contactTargetOf(a, tick));
    return out;
}

struct Flight {
    std::optional<RoundContact> contact;
    TickPoint tick;
    ProjectileState round;  // its state right after stepProjectile at `tick`
};

// Steps `round` with stepProjectile on the flat map from its spawn tick, asking firstAgentContact
// at every tick, until the first contact, its end, or `max_ticks` ticks.
Flight fly(ProjectileState round, std::vector<PlayerState> const& agents, int max_ticks = 60,
           TickPoint from = k_fire_tick) {
    GameMap const map = makeFlatMap();
    TickPoint t = from;
    for (int i = 0; i < max_ticks; ++i, t = ticksAfter(t, 1)) {
        round = stepProjectile(round, map, t);
        std::vector<ContactTarget> const targets = targetsAt(agents, t);
        std::optional<RoundContact> const c = firstAgentContact(round, t, targets);
        if (c) return {c, t, round};
        if (round.live.should_despawn) break;
    }
    return {std::nullopt, t, round};
}

double horizontalDistanceMm(Vec3Point<ExactLength> const& p, PlayerState const& a) {
    return std::hypot(mmOf(p.x) - mmOf(a.live.body.position.x),
                      mmOf(p.y) - mmOf(a.live.body.position.y));
}

// ---- contactTargetOf ------------------------------------------------------------------------

TEST(ContactTargetOf, CarriesTheSuitCapsuleAlongTheAgentsSweep) {
    PlayerState a = agentAt(k_target, 10'000.0);
    a.live.body.prev_position.x = exactLengthFromMm(9'000);
    ContactTarget const t = contactTargetOf(a, k_fire_tick);
    EXPECT_EQ(t.agent_id, k_target);
    EXPECT_DOUBLE_EQ(mmOf(t.radius), capsuleRadiusMm());
    EXPECT_DOUBLE_EQ(mmOf(t.bottom_prev.x), 9'000.0);
    EXPECT_DOUBLE_EQ(mmOf(t.top_prev.x), 9'000.0);
    EXPECT_DOUBLE_EQ(mmOf(t.bottom_now.x), 10'000.0);
    EXPECT_DOUBLE_EQ(mmOf(t.top_now.x), 10'000.0);
    EXPECT_GT(mmOf(t.top_now.z), mmOf(t.bottom_now.z));
    EXPECT_GT(mmOf(t.bottom_now.z), 0.0) << "the axis is lifted off the feet";
    EXPECT_FALSE(t.dome_up) << "no buckler";
}

PlayerState bucklerAgent(std::uint64_t id, double x_mm, double yaw_rad) {
    PlayerState a = agentAt(id, x_mm);
    a.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        WeaponType::k_buckler;
    a.live.melee.deployed = true;
    a.live.melee.deployed_at = tickFromNanos(0);
    a.live.look.view_yaw = yawToQuantum(yaw_rad);
    return a;
}

TEST(ContactTargetOf, ABlockingBucklerRaisesTheDomeFacingTheAim) {
    PlayerState const a = bucklerAgent(k_target, 10'000.0, std::numbers::pi);
    ASSERT_TRUE(bucklerBlocking(a, k_fire_tick));
    ContactTarget const t = contactTargetOf(a, k_fire_tick);
    EXPECT_TRUE(t.dome_up);
    EXPECT_DOUBLE_EQ(mmOf(t.dome_radius), bucklerDomeRadius(k_suit).numerical_value_in(mm));
    Vec3<double> const aim = aimDirFromViewAngles(a);
    EXPECT_DOUBLE_EQ(t.dome_pole.x, aim.x);
    EXPECT_DOUBLE_EQ(t.dome_pole.y, aim.y);
    EXPECT_DOUBLE_EQ(t.dome_pole.z, aim.z);
}

TEST(ContactTargetOf, ABucklerStillInItsSetupHasNoDome) {
    PlayerState a = bucklerAgent(k_target, 10'000.0, std::numbers::pi);
    a.live.melee.deployed_at = k_fire_tick;
    ASSERT_FALSE(bucklerBlocking(a, k_fire_tick));
    EXPECT_FALSE(contactTargetOf(a, k_fire_tick).dome_up);
}

// ---- firstAgentContact ----------------------------------------------------------------------

TEST(FirstAgentContact, ADiscCrossingACapsuleHitsOnItsPathInsideTheCapsule) {
    PlayerState const target = agentAt(k_target, 10'000.0);
    Flight const f = fly(launch(WeaponType::k_disc_launcher_m), {target});
    ASSERT_TRUE(f.contact.has_value());
    EXPECT_EQ(f.contact->agent_id, k_target);
    EXPECT_EQ(f.contact->kind, RoundContactKind::k_hit);
    EXPECT_FALSE(f.contact->attaches) << "a disc does not stick";
    // On this tick's path, prev -> position (whole-mm rounding allowed).
    EXPECT_GE(mmOf(f.contact->point.x), mmOf(f.round.live.prev_position.x) - 1.0);
    EXPECT_LE(mmOf(f.contact->point.x), mmOf(f.round.live.position.x) + 1.0);
    EXPECT_LE(horizontalDistanceMm(f.contact->point, target),
              capsuleRadiusMm() + roundRadiusMm(f.round) + 1.0);
}

TEST(FirstAgentContact, ADiscMissingByOneMetreHasNoContact) {
    ProjectileState const disc = launch(WeaponType::k_disc_launcher_m);
    double const miss_mm = capsuleRadiusMm() + roundRadiusMm(disc) + 1'000.0;
    Flight const f = fly(disc, {agentAt(k_target, 10'000.0, miss_mm)}, 60);
    EXPECT_FALSE(f.contact.has_value());
    EXPECT_GT(mmOf(f.round.live.position.x), 10'000.0) << "test setup: the disc flew past";
}

TEST(FirstAgentContact, EmptyTargetsHaveNoContact) {
    Flight const f = fly(launch(WeaponType::k_disc_launcher_m), {}, 30);
    EXPECT_FALSE(f.contact.has_value());
}

int graceTicks() { return static_cast<int>(toNanos(k_owner_collision_grace) / k_physics_tick_ns); }

TEST(FirstAgentContact, TheOwnerIsSkippedInsideTheGrace) {
    // The disc crosses the owner 1.5 m ahead within a few ticks, all inside the grace.
    Flight const f =
        fly(launch(WeaponType::k_disc_launcher_m), {agentAt(k_shooter, 1'500.0)}, graceTicks());
    EXPECT_FALSE(f.contact.has_value());
    // Another agent on the same spot is hit inside the same ticks.
    Flight const other =
        fly(launch(WeaponType::k_disc_launcher_m), {agentAt(k_other, 1'500.0)}, graceTicks());
    ASSERT_TRUE(other.contact.has_value());
    EXPECT_LT(toNanos(other.tick) - toNanos(k_fire_tick), toNanos(k_owner_collision_grace));
}

TEST(FirstAgentContact, TheOwnerIsHitAfterTheGrace) {
    Flight const f = fly(launch(WeaponType::k_disc_launcher_m), {agentAt(k_shooter, 10'000.0)});
    ASSERT_TRUE(f.contact.has_value());
    EXPECT_EQ(f.contact->agent_id, k_shooter);
    EXPECT_GE(toNanos(f.tick) - toNanos(k_fire_tick), toNanos(k_owner_collision_grace));
}

TEST(FirstAgentContact, ATeammateOfTheOwnerIsAContact) {
    constexpr std::uint8_t k_team = 1;
    Flight const f =
        fly(launch(WeaponType::k_disc_launcher_m, 50'000, k_shooter, k_team),
            {agentAt(k_shooter, -5'000.0, 0.0, k_team), agentAt(k_target, 10'000.0, 0.0, k_team)});
    ASSERT_TRUE(f.contact.has_value());
    EXPECT_EQ(f.contact->agent_id, k_target);
    EXPECT_EQ(f.contact->kind, RoundContactKind::k_hit);
}

TEST(FirstAgentContact, AStickyGrenadeHitAttaches) {
    Flight const f =
        fly(launch(WeaponType::k_grenade_sticky_explosive), {agentAt(k_target, 10'000.0)});
    ASSERT_TRUE(f.contact.has_value());
    EXPECT_EQ(f.contact->agent_id, k_target);
    EXPECT_EQ(f.contact->kind, RoundContactKind::k_hit);
    EXPECT_TRUE(f.contact->attaches);
}

TEST(FirstAgentContact, ABallRoundAlwaysBouncesSoHasNoContact) {
    ASSERT_TRUE(alwaysBouncesOffAgents(WeaponType::k_ball_launcher));
    Flight const f = fly(launch(WeaponType::k_ball_launcher), {agentAt(k_target, 10'000.0)}, 40);
    EXPECT_FALSE(f.contact.has_value());
}

TEST(FirstAgentContact, AnUnarmedMortarShellHasNoContact) {
    // 2 m ahead: met within a few ticks, long before the arm delay.
    Flight const f = fly(launch(WeaponType::k_mortar), {agentAt(k_target, 2'000.0)}, 8);
    EXPECT_FALSE(f.contact.has_value());
    EXPECT_FALSE(contactRule(f.round, f.tick).armed) << "test setup: still unarmed";
    EXPECT_GT(mmOf(f.round.live.position.x), 2'000.0) << "test setup: it passed the agent";
}

TEST(FirstAgentContact, AGrenadeShellPastItsBounceWindowTriggersByProximityOnItsOwner) {
    // Spawned long enough ago that its bounce window is over (proximity live), still before its
    // hard fuse; it passes its own owner within the proximity radius but clear of a direct touch.
    ProjectileState shell = launch(WeaponType::k_grenade_launcher_m);
    TickPoint const start = ticksAfter(k_fire_tick, 110);
    ASSERT_GT(contactRule(shell, start).proximity_radius.numerical_value_in(mm),
              roundRadiusMm(shell) + 50.0);
    double const offset_mm =
        capsuleRadiusMm() +
        (roundRadiusMm(shell) + contactRule(shell, start).proximity_radius.numerical_value_in(mm)) /
            2.0;
    PlayerState const owner = agentAt(k_shooter, 4'000.0, offset_mm);
    Flight const f = fly(shell, {owner}, 30, start);
    ASSERT_TRUE(f.contact.has_value());
    EXPECT_EQ(f.contact->agent_id, k_shooter);
    EXPECT_EQ(f.contact->kind, RoundContactKind::k_proximity);
    EXPECT_FALSE(f.contact->attaches);
    EXPECT_EQ(toMillimeters(f.contact->point.x), toMillimeters(f.round.live.position.x));
    EXPECT_EQ(toMillimeters(f.contact->point.y), toMillimeters(f.round.live.position.y));
    EXPECT_EQ(toMillimeters(f.contact->point.z), toMillimeters(f.round.live.position.z));
}

TEST(FirstAgentContact, AShockwavePartHasNoContact) {
    ASSERT_EQ(weapon::projectile(WeaponType::k_boom_blaster), weapon::ProjectileType::k_shockwave);
    Flight const f = fly(launch(WeaponType::k_boom_blaster), {agentAt(k_target, 5'000.0)}, 30);
    EXPECT_FALSE(f.contact.has_value());
}

TEST(FirstAgentContact, ARoundStuckOnAnEarlierTickHasNoContact) {
    GameMap const map = makeFlatMap();
    ProjectileState g = launch(WeaponType::k_grenade_sticky_explosive, 0);
    g.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -20'000 * mm / s};
    TickPoint t = k_fire_tick;
    for (int i = 0; i < 60 && g.live.motion != ProjectileMotion::k_stuck; ++i) {
        g = stepProjectile(g, map, t);
        t = ticksAfter(t, 1);
    }
    ASSERT_EQ(g.live.motion, ProjectileMotion::k_stuck) << "test setup: stuck on the floor";
    g = stepProjectile(g, map, t);
    ASSERT_EQ(g.live.motion, ProjectileMotion::k_stuck);
    ASSERT_FALSE(g.scratch.stuck_this_tick);
    std::vector<ContactTarget> const targets = targetsAt({agentAt(k_target, 0.0)}, t);
    EXPECT_FALSE(firstAgentContact(g, t, targets).has_value());
}

TEST(FirstAgentContact, ARoundThatLeftTheMapOnAnEarlierTickHasNoContact) {
    PlayerState const target = agentAt(k_target, 10'000.0);
    Flight const f = fly(launch(WeaponType::k_disc_launcher_m), {target});
    ASSERT_TRUE(f.contact.has_value()) << "test setup: the same path meets the agent";
    ProjectileState left = f.round;
    left.live.left_map_at = ticksAfter(f.tick, -1);
    std::vector<ContactTarget> const targets = targetsAt({target}, f.tick);
    EXPECT_FALSE(firstAgentContact(left, f.tick, targets).has_value());
}

TEST(FirstAgentContact, OfTwoAgentsOnThePathTheNearerWins) {
    // The farther agent first in order: order must not decide, the earlier touch does.
    Flight const f = fly(launch(WeaponType::k_disc_launcher_m, 150'000),
                         {agentAt(k_other, 9'000.0), agentAt(k_target, 8'000.0)});
    ASSERT_TRUE(f.contact.has_value());
    EXPECT_EQ(f.contact->agent_id, k_target);
}

TEST(FirstAgentContact, ABlockingBucklerFacingTheRoundTakesItOnTheDome) {
    PlayerState const target = bucklerAgent(k_target, 10'000.0, std::numbers::pi);
    ASSERT_LT(aimDirFromViewAngles(target).x, -0.99) << "test setup: facing the shooter";
    ContactTarget const t = contactTargetOf(target, k_fire_tick);
    ASSERT_TRUE(t.dome_up);
    ASSERT_GT(mmOf(t.dome_radius), mmOf(t.radius)) << "test setup: the dome reaches past the body";
    Flight const f = fly(launch(WeaponType::k_disc_launcher_m), {target});
    ASSERT_TRUE(f.contact.has_value());
    EXPECT_EQ(f.contact->agent_id, k_target);
    EXPECT_EQ(f.contact->kind, RoundContactKind::k_hit);
    EXPECT_GT(horizontalDistanceMm(f.contact->point, target),
              capsuleRadiusMm() + roundRadiusMm(f.round))
        << "stopped on the dome, outside the capsule";
    EXPECT_LT(mmOf(f.contact->point.x), 10'000.0);
}

}  // namespace
}  // namespace unbound
