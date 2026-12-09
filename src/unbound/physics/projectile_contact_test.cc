/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// contactRule, the per-motion rules of stepProjectile, sticky
// attach in resolveProjectileCollisions, carryAttachedProjectiles and isProjectileExpired, each
// against its header contract. Every fuse boundary is read from the weapon's own weapon::Fuse row
// (or weapon::describe), never written as a literal.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::int64_t k_tick = k_physics_tick_ns;

weapon::Fuse const& fuseOf(WeaponType w) { return *extension<weapon::Fuse>(w); }

std::int64_t nanos(NanosecondI64 d) { return d.numerical_value_in(ns); }

TickPoint at(std::int64_t ns_since_origin) { return tickFromNanos(ns_since_origin); }

ProjectileState freeRound(WeaponType w) {
    ProjectileState p;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = at(0);
    return p;
}

// A round a short distance above the flat floor, falling onto it fast enough to touch it this tick.
ProjectileState fallingOntoFloor(WeaponType w) {
    ProjectileState p = freeRound(w);
    p.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 300 * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -60'000 * mm / s};
    return p;
}

void expectZeroVelocity(Vec3<ExactSpeed> const& v) {
    EXPECT_QUANTITY_EQ(0 * mm / s, v.x);
    EXPECT_QUANTITY_EQ(0 * mm / s, v.y);
    EXPECT_QUANTITY_EQ(0 * mm / s, v.z);
}

void expectSamePosition(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    EXPECT_EQ(toMillimeters(a.x - b.x), 0);
    EXPECT_EQ(toMillimeters(a.y - b.y), 0);
    EXPECT_EQ(toMillimeters(a.z - b.z), 0);
}

// One standing Light-suit agent at the origin.
PlayerState standingAgent(std::uint64_t id) {
    PlayerState a;
    a.spawn.agent_id = id;
    a.spawn.suit_type = suit::SuitType::k_light;
    a.live.vitals.shield = 0;
    a.live.vitals.armor = 1'000'000;
    a.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    a.live.body.prev_position = a.live.body.position;
    return a;
}

// A round swept this tick from 3 m in front of the agent at the origin into its capsule's middle.
ProjectileState roundSweepingIntoAgent(WeaponType w) {
    Millimeters const mid = static_cast<Millimeters>(
        toMillimetersF64(suit::describe(suit::SuitType::k_light).height) / 2);
    ProjectileState p = freeRound(w);
    p.spawn.owner = 7;
    p.spawn.id = 99;
    p.live.prev_position = Vec3Point<ExactLength>{3000 * mm, 0 * mm, mid * mm};
    p.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, mid * mm};
    p.live.velocity = Vec3<ExactSpeed>{-300'000 * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

}  // namespace

// --- contactRule ---

TEST(ContactRuleTest, ImpactWeaponSetsNothing) {
    ASSERT_EQ(weapon::behavior(WeaponType::k_disc_launcher_s), weapon::ImpactBehavior::k_impact);
    ContactRule const r = contactRule(freeRound(WeaponType::k_disc_launcher_s), at(0));
    EXPECT_FALSE(r.bounces);
    EXPECT_FALSE(r.sticks);
    EXPECT_FALSE(r.hovers);
    EXPECT_QUANTITY_EQ(0.0 * mm, r.proximity_radius);
}

TEST(ContactRuleTest, BouncyFusedRoundBouncesUntilItsWindowThenHasItsProximityRadius) {
    WeaponType const w = WeaponType::k_grenade_launcher_s;
    ASSERT_EQ(weapon::behavior(w), weapon::ImpactBehavior::k_bouncy);
    ProjectileState const p = freeRound(w);
    std::int64_t const window = nanos(fuseOf(w).bounce_window);

    ContactRule const inside = contactRule(p, at(window - k_tick));
    EXPECT_TRUE(inside.bounces);
    EXPECT_QUANTITY_EQ(0.0 * mm, inside.proximity_radius);

    ContactRule const past = contactRule(p, at(window));
    EXPECT_FALSE(past.bounces);
    EXPECT_QUANTITY_EQ(fuseOf(w).proximity_radius, past.proximity_radius);
    EXPECT_FALSE(past.sticks);
}

TEST(ContactRuleTest, BouncyRoundWithoutAFuseBouncesAtAnyAgeWithoutProximity) {
    WeaponType const w = WeaponType::k_ball_launcher;
    ASSERT_EQ(weapon::behavior(w), weapon::ImpactBehavior::k_bouncy);
    ASSERT_EQ(extension<weapon::Fuse>(w), nullptr);
    for (std::int64_t age : std::vector<std::int64_t>{0, 1'000'000'000, 100'000'000'000}) {
        ContactRule const r = contactRule(freeRound(w), at(age));
        EXPECT_TRUE(r.bounces) << "age " << age;
        EXPECT_QUANTITY_EQ(0.0 * mm, r.proximity_radius);
        EXPECT_FALSE(r.hard_fuse_due) << "a weapon without a Fuse never has a hard fuse";
    }
}

TEST(ContactRuleTest, StickyWeaponsStickAndNeverBounce) {
    for (WeaponType w : {WeaponType::k_grenade_sticky_explosive, WeaponType::k_imploder_s}) {
        ASSERT_EQ(weapon::behavior(w), weapon::ImpactBehavior::k_sticky);
        ContactRule const r = contactRule(freeRound(w), at(0));
        EXPECT_TRUE(r.sticks) << static_cast<int>(w);
        EXPECT_FALSE(r.bounces) << static_cast<int>(w);
        EXPECT_FALSE(r.hovers) << static_cast<int>(w);
    }
}

TEST(ContactRuleTest, HoverMineBouncesAndHoversAndNeverHasAHardFuse) {
    WeaponType const w = WeaponType::k_mine_explosive;
    ASSERT_EQ(weapon::behavior(w), weapon::ImpactBehavior::k_hover);
    for (std::int64_t age : std::vector<std::int64_t>{0, 100'000'000'000}) {
        ContactRule const r = contactRule(freeRound(w), at(age));
        EXPECT_TRUE(r.bounces);
        EXPECT_TRUE(r.hovers);
        EXPECT_FALSE(r.sticks);
        EXPECT_FALSE(r.hard_fuse_due);
    }
}

TEST(ContactRuleTest, HardFuseIsDueFromTheRowsHardFuseOnwardOnlyWhileFree) {
    WeaponType const w = WeaponType::k_grenade_sticky_explosive;
    std::int64_t const hard = nanos(fuseOf(w).hard_fuse);
    ASSERT_GT(hard, 0);
    ProjectileState p = freeRound(w);

    EXPECT_FALSE(contactRule(p, at(hard - k_tick)).hard_fuse_due);
    EXPECT_TRUE(contactRule(p, at(hard)).hard_fuse_due);

    p.live.motion = ProjectileMotion::k_stuck;
    EXPECT_FALSE(contactRule(p, at(hard)).hard_fuse_due);
    p.live.motion = ProjectileMotion::k_attached;
    EXPECT_FALSE(contactRule(p, at(hard)).hard_fuse_due);
}

TEST(ContactRuleTest, BouncyFusedRoundsHardFuseComesDueAtTheRowsValue) {
    WeaponType const w = WeaponType::k_grenade_launcher_s;
    std::int64_t const hard = nanos(fuseOf(w).hard_fuse);
    ASSERT_GT(hard, 0);
    EXPECT_FALSE(contactRule(freeRound(w), at(hard - k_tick)).hard_fuse_due);
    EXPECT_TRUE(contactRule(freeRound(w), at(hard)).hard_fuse_due);
}

// --- stepProjectile, one round per behavior class against a flat floor ---

TEST(StepProjectileBehaviorTest, ImpactRoundDespawnsOnTheContactTick) {
    GameMap const map = flatFloor();
    ProjectileState const next =
        stepProjectile(fallingOntoFloor(WeaponType::k_disc_launcher_s), map, at(0));
    EXPECT_TRUE(next.live.should_despawn);
}

TEST(StepProjectileBehaviorTest, BouncyRoundInsideItsWindowReflectsAndStaysLive) {
    GameMap const map = flatFloor();
    ProjectileState const next =
        stepProjectile(fallingOntoFloor(WeaponType::k_grenade_launcher_s), map, at(0));
    EXPECT_FALSE(next.live.should_despawn);
    EXPECT_EQ(next.live.motion, ProjectileMotion::k_free);
    EXPECT_GT(next.live.velocity.z, 0 * mm / s);
}

TEST(StepProjectileBehaviorTest, BouncyRoundPastItsWindowDespawnsOnContact) {
    GameMap const map = flatFloor();
    WeaponType const w = WeaponType::k_grenade_launcher_s;
    TickPoint const now = at(nanos(fuseOf(w).bounce_window));
    ASSERT_FALSE(contactRule(freeRound(w), now).hard_fuse_due) << "isolate contact from hard fuse";

    ProjectileState high = freeRound(w);
    high.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    high.live.prev_position = high.live.position;
    EXPECT_FALSE(stepProjectile(high, map, now).live.should_despawn) << "no contact, no despawn";

    EXPECT_TRUE(stepProjectile(fallingOntoFloor(w), map, now).live.should_despawn);
}

TEST(StepProjectileBehaviorTest, StickyRoundSticksHoldsStillAndDespawnsOneFuseLater) {
    GameMap const map = flatFloor();
    WeaponType const w = WeaponType::k_imploder_s;
    std::int64_t const fuse = nanos(fuseOf(w).fuse_after_impact);
    ASSERT_GT(fuse, 0);

    ProjectileState state = stepProjectile(fallingOntoFloor(w), map, at(0));
    ASSERT_EQ(state.live.motion, ProjectileMotion::k_stuck);
    EXPECT_FALSE(state.live.should_despawn);
    expectZeroVelocity(state.live.velocity);
    EXPECT_QUANTITY_EQ(fuseOf(w).fuse_after_impact, state.live.armed_remaining_ns);
    EXPECT_GE(state.live.position.z, 0 * mm) << "stuck on the floor, not under it";

    Vec3Point<ExactLength> const held = state.live.position;
    std::int64_t ticks = 0;
    std::int64_t const limit = fuse / k_tick + 5;
    while (!state.live.should_despawn && ticks < limit) {
        ++ticks;
        state = stepProjectile(state, map, at(ticks * k_tick));
        expectSamePosition(state.live.position, held);
        expectZeroVelocity(state.live.velocity);
    }
    ASSERT_TRUE(state.live.should_despawn);
    EXPECT_NEAR(static_cast<double>(ticks), static_cast<double>(fuse / k_tick), 1.0);
}

TEST(StepProjectileBehaviorTest, AttachedRoundKeepsItsAttachmentAndCountsDown) {
    GameMap const map = flatFloor();
    ProjectileState p = freeRound(WeaponType::k_imploder_s);
    p.live.motion = ProjectileMotion::k_attached;
    p.live.attached_agent = 5;
    p.live.attach_offset = Vec3<ExactLength>{100 * mm, 0 * mm, 900 * mm};
    p.live.position = Vec3Point<ExactLength>{1100 * mm, 0 * mm, 900 * mm};
    p.live.prev_position = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 900 * mm};
    p.live.velocity = Vec3<ExactSpeed>{10'000 * mm / s, 0 * mm / s, 0 * mm / s};
    p.live.armed_remaining_ns = fuseOf(p.spawn.weapon).fuse_after_impact;

    ProjectileState const next = stepProjectile(p, map, at(k_tick));
    EXPECT_EQ(next.live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(next.live.attached_agent, 5u);
    EXPECT_QUANTITY_EQ(p.live.attach_offset.x, next.live.attach_offset.x);
    EXPECT_QUANTITY_EQ(p.live.attach_offset.z, next.live.attach_offset.z);
    EXPECT_QUANTITY_EQ(p.live.velocity.x, next.live.velocity.x);
    expectSamePosition(next.live.position, p.live.position);
    expectSamePosition(next.live.prev_position, next.live.position);
    EXPECT_LT(next.live.armed_remaining_ns, p.live.armed_remaining_ns);
    EXPECT_FALSE(next.live.should_despawn);
}

// --- resolveProjectileCollisions ---

TEST(ResolveProjectileCollisionsBehaviorTest, ImpactRoundHitsAndDespawns) {
    std::vector<PlayerState> agents = {standingAgent(2)};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(WeaponType::k_disc_launcher_s)};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false, &attaches);

    EXPECT_TRUE(rounds[0].live.should_despawn);
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].target_agent, 2u);
    EXPECT_TRUE(attaches.empty());
}

TEST(ResolveProjectileCollisionsBehaviorTest, StickyRoundHitsThenAttachesToTheAgent) {
    PlayerState agent = standingAgent(2);
    agent.live.body.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};
    std::vector<PlayerState> agents = {agent};
    WeaponType const w = WeaponType::k_imploder_s;
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(w)};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false, &attaches);

    ProjectileState const& p = rounds[0];
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].target_agent, 2u);
    EXPECT_FALSE(p.live.should_despawn);
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(p.live.attached_agent, 2u);
    EXPECT_QUANTITY_EQ(p.live.position.x - agent.live.body.position.x, p.live.attach_offset.x);
    EXPECT_QUANTITY_EQ(p.live.position.y - agent.live.body.position.y, p.live.attach_offset.y);
    EXPECT_QUANTITY_EQ(p.live.position.z - agent.live.body.position.z, p.live.attach_offset.z);
    // The agent IS pushed (head on, along the flight) before the round attaches; the attached
    // round must take that post-push velocity, not the pre-hit one.
    KilogramF64 const mass = suit::describe(agent.spawn.suit_type).mass;
    MomentumF64 const j =
        directImpactImpulse(w, mass,
                            magnitude(Vec3<Speed>{roundSweepingIntoAgent(w).live.velocity} -
                                      Vec3<Speed>{agent.live.body.velocity}));
    ASSERT_GT(j, MomentumF64{})
        << "setup: the round must push, or the post-push check below is vacuous";
    Speed const expected_vx = Speed{agent.live.body.velocity.x} - Speed{j / mass};
    EXPECT_QUANTITY_NEAR(expected_vx, Speed{agents[0].live.body.velocity.x}, 1.0 * mm / s);
    EXPECT_NE(agents[0].live.body.velocity.x, agent.live.body.velocity.x);
    EXPECT_QUANTITY_EQ(agents[0].live.body.velocity.x, p.live.velocity.x);
    EXPECT_QUANTITY_EQ(agents[0].live.body.velocity.z, p.live.velocity.z);
    EXPECT_QUANTITY_EQ(fuseOf(w).fuse_after_impact, p.live.armed_remaining_ns);

    ASSERT_EQ(attaches.size(), 1u);
    EXPECT_EQ(attaches[0].owner, 7u);
    EXPECT_EQ(attaches[0].projectile_id, 99u);
    EXPECT_EQ(attaches[0].agent_id, 2u);
    EXPECT_QUANTITY_EQ(p.live.attach_offset.x, attaches[0].offset.x);
    EXPECT_QUANTITY_EQ(p.live.attach_offset.z, attaches[0].offset.z);

    // The attached round sits inside the capsule on the next call: no second hit, no second attach.
    damage.clear();
    attaches.clear();
    rounds[0].live.prev_position = rounds[0].live.position;
    resolveProjectileCollisions(&agents, at(k_tick), &rounds, &damage, false, &attaches);
    EXPECT_TRUE(damage.empty());
    EXPECT_TRUE(attaches.empty());
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_attached);
}

TEST(ResolveProjectileCollisionsBehaviorTest, StuckRoundInsideACapsuleNeitherHitsNorDetonates) {
    std::vector<PlayerState> agents = {standingAgent(2)};
    ProjectileState stuck = roundSweepingIntoAgent(WeaponType::k_grenade_sticky_explosive);
    stuck.live.prev_position = stuck.live.position;
    stuck.live.velocity = Vec3<ExactSpeed>{};
    stuck.live.motion = ProjectileMotion::k_stuck;
    stuck.live.armed_remaining_ns = fuseOf(stuck.spawn.weapon).fuse_after_impact;
    std::vector<ProjectileState> rounds = {stuck};
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage);

    EXPECT_TRUE(damage.empty());
    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_stuck);
}

TEST(ResolveProjectileCollisionsBehaviorTest, LooseStickyRoundWithARunningCountdownPassesThrough) {
    std::vector<PlayerState> agents = {standingAgent(2)};
    ProjectileState loose = roundSweepingIntoAgent(WeaponType::k_imploder_s);
    loose.live.armed_remaining_ns = fuseOf(loose.spawn.weapon).fuse_after_impact;
    std::vector<ProjectileState> rounds = {loose};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false, &attaches);

    EXPECT_TRUE(damage.empty());
    EXPECT_TRUE(attaches.empty());
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_free);
    EXPECT_FALSE(rounds[0].live.should_despawn);
}

TEST(ResolveProjectileCollisionsBehaviorTest, BulletCrossingAStuckExplosiveDespawnsBoth) {
    ProjectileState stuck = freeRound(WeaponType::k_grenade_sticky_explosive);
    ASSERT_TRUE(yieldPropertiesForWeapon(stuck.spawn.weapon).has_explosion);
    stuck.live.motion = ProjectileMotion::k_stuck;
    stuck.live.armed_remaining_ns = fuseOf(stuck.spawn.weapon).fuse_after_impact;
    stuck.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    stuck.live.prev_position = stuck.live.position;

    ProjectileState bullet = freeRound(WeaponType::k_chaingun_s);
    ASSERT_TRUE(isSmall(projectileBody(bullet)));
    bullet.spawn.owner = 3;
    bullet.live.prev_position = Vec3Point<ExactLength>{-2000 * mm, 0 * mm, 2000 * mm};
    bullet.live.position = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 2000 * mm};
    bullet.live.velocity = Vec3<ExactSpeed>{400'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {stuck, bullet};
    resolveProjectileCollisions(&agents, at(0), &rounds);
    EXPECT_TRUE(rounds[0].live.should_despawn);
    EXPECT_TRUE(rounds[1].live.should_despawn);
}

TEST(ResolveProjectileCollisionsBehaviorTest, LargeRoundCrossingAStuckRoundLeavesItUntouched) {
    ProjectileState stuck = freeRound(WeaponType::k_grenade_sticky_explosive);
    stuck.live.motion = ProjectileMotion::k_stuck;
    stuck.live.armed_remaining_ns = fuseOf(stuck.spawn.weapon).fuse_after_impact;
    stuck.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    stuck.live.prev_position = stuck.live.position;

    ProjectileState ball = freeRound(WeaponType::k_ball_launcher);
    ASSERT_FALSE(isSmall(projectileBody(ball)));
    ball.spawn.owner = 3;
    ball.live.prev_position = Vec3Point<ExactLength>{-500 * mm, 0 * mm, 2000 * mm};
    ball.live.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 2000 * mm};
    ball.live.velocity = Vec3<ExactSpeed>{60'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {stuck, ball};
    resolveProjectileCollisions(&agents, at(0), &rounds);
    expectSamePosition(rounds[0].live.position, stuck.live.position);
    expectZeroVelocity(rounds[0].live.velocity);
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_stuck);
}

// --- carryAttachedProjectiles ---

namespace {

ProjectileState attachedTo(std::uint64_t agent_id) {
    ProjectileState p = freeRound(WeaponType::k_imploder_s);
    p.live.motion = ProjectileMotion::k_attached;
    p.live.attached_agent = agent_id;
    p.live.attach_offset = Vec3<ExactLength>{150 * mm, -20 * mm, 900 * mm};
    p.live.position = Vec3Point<ExactLength>{150 * mm, -20 * mm, 900 * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{1000 * mm / s, 0 * mm / s, 0 * mm / s};
    p.live.armed_remaining_ns = fuseOf(p.spawn.weapon).fuse_after_impact / 2;
    return p;
}

PlayerState movedAgent(std::uint64_t id) {
    PlayerState a = standingAgent(id);
    a.live.vitals.armor = 100;
    a.live.body.position = Vec3Point<ExactLength>{3000 * mm, 400 * mm, 1200 * mm};
    a.live.body.velocity = Vec3<ExactSpeed>{5000 * mm / s, -700 * mm / s, 300 * mm / s};
    return a;
}

void expectDetachedInPlace(ProjectileState const& before, ProjectileState const& after) {
    EXPECT_EQ(after.live.motion, ProjectileMotion::k_free);
    EXPECT_EQ(after.live.attached_agent, 0u);
    EXPECT_QUANTITY_EQ(0 * mm, after.live.attach_offset.x);
    EXPECT_QUANTITY_EQ(0 * mm, after.live.attach_offset.y);
    EXPECT_QUANTITY_EQ(0 * mm, after.live.attach_offset.z);
    expectSamePosition(after.live.position, before.live.position);
    expectSamePosition(after.live.prev_position, before.live.prev_position);
    EXPECT_QUANTITY_EQ(before.live.velocity.x, after.live.velocity.x);
    EXPECT_QUANTITY_EQ(before.live.velocity.z, after.live.velocity.z);
    EXPECT_QUANTITY_EQ(before.live.armed_remaining_ns, after.live.armed_remaining_ns);
}

}  // namespace

TEST(CarryAttachedProjectilesTest, AttachedRoundFollowsItsAgent) {
    PlayerState const agent = movedAgent(4);
    ProjectileState const before = attachedTo(4);
    std::vector<ProjectileState> rounds = {before};
    carryAttachedProjectiles({agent}, &rounds);

    ProjectileState const& p = rounds[0];
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_attached);
    expectSamePosition(p.live.prev_position, before.live.position);
    expectSamePosition(p.live.position, agent.live.body.position + before.live.attach_offset);
    EXPECT_QUANTITY_EQ(agent.live.body.velocity.x, p.live.velocity.x);
    EXPECT_QUANTITY_EQ(agent.live.body.velocity.y, p.live.velocity.y);
    EXPECT_QUANTITY_EQ(agent.live.body.velocity.z, p.live.velocity.z);
    EXPECT_QUANTITY_EQ(before.live.armed_remaining_ns, p.live.armed_remaining_ns);
}

TEST(CarryAttachedProjectilesTest, MissingAgentDetachesInPlaceKeepingTheCountdown) {
    ProjectileState const before = attachedTo(4);
    std::vector<ProjectileState> rounds = {before};
    carryAttachedProjectiles({movedAgent(5)}, &rounds);
    expectDetachedInPlace(before, rounds[0]);
}

TEST(CarryAttachedProjectilesTest, DeadAgentDetachesTheRound) {
    PlayerState agent = movedAgent(4);
    agent.live.vitals.armor = 0;
    ProjectileState const before = attachedTo(4);
    std::vector<ProjectileState> rounds = {before};
    carryAttachedProjectiles({agent}, &rounds);
    expectDetachedInPlace(before, rounds[0]);
}

TEST(CarryAttachedProjectilesTest, SpawnHeldAgentDetachesTheRound) {
    PlayerState agent = movedAgent(4);
    agent.live.vitals.spawn_hold_remaining_ns = 100'000'000 * ns;
    ProjectileState const before = attachedTo(4);
    std::vector<ProjectileState> rounds = {before};
    carryAttachedProjectiles({agent}, &rounds);
    expectDetachedInPlace(before, rounds[0]);
}

TEST(CarryAttachedProjectilesTest, NonAttachedRoundsAreUntouched) {
    ProjectileState flying = freeRound(WeaponType::k_disc_launcher_s);
    flying.live.position = Vec3Point<ExactLength>{10 * mm, 20 * mm, 30 * mm};
    flying.live.prev_position = Vec3Point<ExactLength>{5 * mm, 20 * mm, 30 * mm};
    flying.live.velocity = Vec3<ExactSpeed>{500 * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState stuck = attachedTo(4);
    stuck.live.motion = ProjectileMotion::k_stuck;
    stuck.live.attached_agent = 0;
    stuck.live.attach_offset = Vec3<ExactLength>{};
    stuck.live.velocity = Vec3<ExactSpeed>{};

    std::vector<ProjectileState> rounds = {flying, stuck};
    carryAttachedProjectiles({movedAgent(4)}, &rounds);
    expectSamePosition(rounds[0].live.position, flying.live.position);
    expectSamePosition(rounds[0].live.prev_position, flying.live.prev_position);
    EXPECT_QUANTITY_EQ(flying.live.velocity.x, rounds[0].live.velocity.x);
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_free);
    expectSamePosition(rounds[1].live.position, stuck.live.position);
    EXPECT_EQ(rounds[1].live.motion, ProjectileMotion::k_stuck);
}

// --- isProjectileExpired ---

TEST(IsProjectileExpiredTest, OnlyAFreeUnarmedRoundExpiresAtItsLifetime) {
    WeaponType const w = WeaponType::k_grenade_sticky_explosive;
    NanosecondI64 const lifetime = weapon::describe(w).lifetime;
    ASSERT_NE(lifetime, weapon::k_infinite_lifetime);
    TickPoint const before = at(nanos(lifetime) - k_tick);
    TickPoint const past = at(nanos(lifetime) + k_tick);

    ProjectileState free_round = freeRound(w);
    EXPECT_FALSE(isProjectileExpired(free_round, before));
    EXPECT_TRUE(isProjectileExpired(free_round, at(nanos(lifetime))));
    EXPECT_TRUE(isProjectileExpired(free_round, past));

    ProjectileState stuck = freeRound(w);
    stuck.live.motion = ProjectileMotion::k_stuck;
    EXPECT_FALSE(isProjectileExpired(stuck, past));

    ProjectileState attached = freeRound(w);
    attached.live.motion = ProjectileMotion::k_attached;
    EXPECT_FALSE(isProjectileExpired(attached, past));

    ProjectileState armed = freeRound(w);
    armed.live.armed_remaining_ns = 1 * ns;
    EXPECT_FALSE(isProjectileExpired(armed, past));
}

TEST(IsProjectileExpiredTest, InfiniteLifetimeNeverExpires) {
    WeaponType const w = WeaponType::k_mine_explosive;
    ASSERT_EQ(weapon::describe(w).lifetime, weapon::k_infinite_lifetime);
    EXPECT_FALSE(isProjectileExpired(freeRound(w), at(1'000'000'000'000LL)));
}

// --- stepWorld smoke: an imploder fired at a standing agent ---

namespace {

constexpr std::uint64_t k_shooter = 1;
constexpr std::uint64_t k_target = 2;

GameMap smokeMap() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, 9, 9, 10'000.0);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(9, 9, 10'000.0, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

WorldState impalerDuel() {
    WorldState world;
    PlayerState shooter = standingAgent(k_shooter);
    shooter.live.vitals.armor = 1000;
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    shooter.spawn.loadout.weapons[slot] = WeaponType::k_imploder_s;
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    shooter.live.slots.magazine_rounds[slot] = magazineRounds(WeaponType::k_imploder_s);
    PlayerState target = standingAgent(k_target);
    target.live.vitals.armor = 1'000'000;
    target.live.body.position = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 0 * mm};
    target.live.body.prev_position = target.live.body.position;
    world.agents = {shooter, target};
    return world;
}

PlayerInputState fireAtTarget(PlayerState const& target, bool fire, Millimeters aim_height) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    in.controls.aim_target =
        target.live.body.position + Vec3<ExactLength>{0 * mm, 0 * mm, aim_height * mm};
    in.controls.fire_held = fire;
    in.intents.fire_pressed = fire;
    return in;
}

PlayerState const* agentById(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

ProjectileState const* roundById(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

double distanceMm(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    auto const d = [](ExactLength v) { return static_cast<double>(toMillimeters(v)); };
    double const dx = d(a.x - b.x);
    double const dy = d(a.y - b.y);
    double const dz = d(a.z - b.z);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// Fires one imploder round at the target and steps until it attaches. Returns the attach event.
std::optional<AttachEvent> fireUntilAttached(WorldState* world, GameMap const& map,
                                             bool* target_hit, Millimeters aim_height = 900) {
    for (int t = 0; t < 200; ++t) {
        PlayerState const* target = agentById(*world, k_target);
        WorldInput input;
        input.agent_inputs = {fireAtTarget(*target, t == 0, aim_height), PlayerInputState{}};
        WorldStepEvents events;
        *world = stepWorld(*world, input, map, nullptr, &events);
        for (DamageEvent const& d : events.damage) {
            if (d.source_owner == k_shooter && d.target_agent == k_target &&
                d.source == DamageSource::k_projectile) {
                *target_hit = true;
            }
        }
        if (!events.attaches.empty()) return events.attaches.front();
    }
    return std::nullopt;
}

}  // namespace

TEST(ImploderSmokeTest, RoundRidesTheWalkingTargetAndExplodesOnceAFuseLaterAtItsPosition) {
    GameMap const map = smokeMap();
    WorldState world = impalerDuel();
    bool hit = false;
    std::optional<AttachEvent> const attach = fireUntilAttached(&world, map, &hit);
    ASSERT_TRUE(attach.has_value()) << "the imploder round must attach to the target";
    EXPECT_TRUE(hit) << "the attach follows a direct hit";
    EXPECT_EQ(attach->agent_id, k_target);
    EXPECT_EQ(attach->owner, k_shooter);
    TickPoint const attach_tick = attach->tick;
    std::int64_t const fuse_ticks =
        nanos(fuseOf(WeaponType::k_imploder_s).fuse_after_impact) / k_tick;

    double const start_x =
        static_cast<double>(toMillimeters(agentById(world, k_target)->live.body.position.x));
    std::vector<ExplosionEvent> explosions;
    std::int64_t explosion_ticks_after_attach = -1;
    Vec3Point<ExactLength> target_at_explosion{};
    double max_step_mm = 0.0;
    for (std::int64_t t = 1; t <= fuse_ticks + 5; ++t) {
        PlayerInputState walk;
        walk.controls.move_right = true;
        WorldInput input;
        input.agent_inputs = {PlayerInputState{}, walk};
        WorldStepEvents events;
        Vec3Point<ExactLength> const target_before = agentById(world, k_target)->live.body.position;
        world = stepWorld(world, input, map, nullptr, &events);
        PlayerState const* target = agentById(world, k_target);
        ASSERT_NE(target, nullptr);
        max_step_mm = std::max(max_step_mm, distanceMm(target->live.body.position, target_before));
        for (ExplosionEvent const& e : events.explosions) {
            explosions.push_back(e);
            explosion_ticks_after_attach = (toNanos(e.tick) - toNanos(attach_tick)) / k_tick;
            target_at_explosion = target->live.body.position;
        }
        ProjectileState const* p = roundById(world, attach->projectile_id);
        if (p == nullptr || p->live.should_despawn) continue;
        // The carry runs after every agent's step: the round sits exactly at the target's
        // post-step position plus its offset, with the target's velocity.
        EXPECT_EQ(p->live.motion, ProjectileMotion::k_attached) << "tick " << t;
        expectSamePosition(p->live.position, target->live.body.position + attach->offset);
        EXPECT_QUANTITY_EQ(target->live.body.velocity.x, p->live.velocity.x) << "tick " << t;
    }

    double const walked =
        static_cast<double>(toMillimeters(agentById(world, k_target)->live.body.position.x)) -
        start_x;
    EXPECT_GT(walked, 500.0) << "test setup: the target must actually walk";

    ASSERT_EQ(explosions.size(), 1u);
    EXPECT_EQ(explosions[0].projectile_id, attach->projectile_id);
    EXPECT_NEAR(static_cast<double>(explosion_ticks_after_attach), static_cast<double>(fuse_ticks),
                1.0);
    // A round whose countdown ends this tick is still carried: the blast is at the target's
    // post-step position plus the offset.
    expectSamePosition(explosions[0].position, target_at_explosion + attach->offset);
    (void)max_step_mm;
}

// An agent walking into an unarmed mortar shell rolling toward it (or lying still): each contact
// is an unarmed bounce (projectile.hpp) whose damage follows the normal closing speed, so the
// shell and the agent pressing on after the first contact add no further hit: the agent is never
// hit on two ticks in a row while the shell is unarmed.
namespace {

int consecutiveUnarmedShellHits(Millimeters shell_speed_x, int* hit_ticks) {
    GameMap const map = smokeMap();
    WorldState world;
    world.agents = {standingAgent(k_shooter), standingAgent(k_target)};
    world.agents[0].live.body.position = Vec3Point<ExactLength>{-6000 * mm, 0 * mm, 0 * mm};
    world.agents[0].live.body.prev_position = world.agents[0].live.body.position;
    double const agent_radius =
        suitCapsule(suit::SuitType::k_light).radiusMm().numerical_value_in(mm);
    double const shell_radius =
        weapon::describe(weapon::ProjectileType::k_mortar_shell).radius.numerical_value_in(mm);
    ProjectileState shell = freeRound(WeaponType::k_mortar);
    shell.spawn.owner = k_shooter;
    shell.spawn.id = 42;
    shell.live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::ceil(agent_radius + shell_radius + 1000.0)) * mm, 0 * mm,
        static_cast<Millimeters>(std::ceil(shell_radius)) * mm};
    shell.live.prev_position = shell.live.position;
    shell.live.velocity = Vec3<ExactSpeed>{shell_speed_x * mm / s, 0 * mm / s, 0 * mm / s};
    world.projectiles = {shell};

    int consecutive = 0;
    bool hit_last_tick = false;
    for (int t = 0; t < 200; ++t) {
        ProjectileState const* p = roundById(world, shell.spawn.id);
        if (p == nullptr) {
            ADD_FAILURE() << "the unarmed shell vanished, tick " << t;
            break;
        }
        if (contactRule(*p, world.tick).armed) break;
        PlayerInputState walk;
        walk.controls.move_right = true;
        WorldInput input;
        input.agent_inputs = {PlayerInputState{}, walk};
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        bool hit = false;
        for (DamageEvent const& d : events.damage) {
            if (d.target_agent == k_target && d.source == DamageSource::k_projectile) hit = true;
        }
        if (hit) ++*hit_ticks;
        if (hit && hit_last_tick) ++consecutive;
        hit_last_tick = hit;
        EXPECT_TRUE(events.explosions.empty()) << "an unarmed shell makes no blast, tick " << t;
    }
    return consecutive;
}

}  // namespace

TEST(MortarShellTest, AnAgentWalkingIntoAnUnarmedShellIsNeverHitOnConsecutiveTicks) {
    int all_hits = 0;
    for (Millimeters const speed : {0, -8000, -25'000}) {
        int hit_ticks = 0;
        EXPECT_EQ(consecutiveUnarmedShellHits(speed, &hit_ticks), 0) << "shell speed " << speed;
        all_hits += hit_ticks;
    }
    ASSERT_GT(all_hits, 0) << "setup: some approach must hit the agent while the shell is unarmed";
}

// The kill path: the target, on 1 armor, is killed by a second shot while the first round
// rides on it. stepWorld: killed in T by a projectile -> carried in T, pruned at the end of T;
// in T+1 held and then detached at T's position; flies from T+2.
TEST(ImploderSmokeTest, RoundFallsFreeWhenItsTargetDiesAndStillExplodesOneFuseAfterAttaching) {
    GameMap const map = smokeMap();
    WorldState world = impalerDuel();
    bool hit = false;
    // Aimed low so the loose round has a short fall to the floor inside its fuse.
    std::optional<AttachEvent> const attach = fireUntilAttached(&world, map, &hit, 300);
    ASSERT_TRUE(attach.has_value());
    std::uint64_t const round_id = attach->projectile_id;
    std::int64_t const fuse_ticks =
        nanos(fuseOf(WeaponType::k_imploder_s).fuse_after_impact) / k_tick;

    for (PlayerState& a : world.agents) {
        if (a.spawn.agent_id == k_target) {
            a.live.vitals.armor = 1;
            a.live.vitals.shield = 0;
        }
    }

    std::optional<std::int64_t> kill_tick;
    std::optional<Vec3Point<ExactLength>> position_at_kill;
    bool reached_stuck = false;
    std::optional<std::int64_t> last_free_z;
    std::optional<std::int64_t> explosion_ticks_after_attach;
    for (std::int64_t t = 1; t <= fuse_ticks + 5 && !explosion_ticks_after_attach; ++t) {
        PlayerState const* target = agentById(world, k_target);
        WorldInput input;
        if (target != nullptr) {
            // The killing shot is aimed high so it lands well clear of the first round.
            input.agent_inputs = {fireAtTarget(*target, true, 1300), PlayerInputState{}};
        }
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        for (ExplosionEvent const& e : events.explosions) {
            if (e.projectile_id == round_id) {
                explosion_ticks_after_attach = (toNanos(e.tick) - toNanos(attach->tick)) / k_tick;
            }
        }
        ProjectileState const* p = roundById(world, round_id);
        for (DeathEvent const& d : events.deaths) {
            if (d.victim == k_target) {
                kill_tick = t;
                ASSERT_NE(p, nullptr);
                EXPECT_EQ(p->live.motion, ProjectileMotion::k_attached)
                    << "carried in the kill tick";
                position_at_kill = p->live.position;
            }
        }
        if (p == nullptr || p->live.should_despawn || !kill_tick || t == *kill_tick) continue;
        if (t == *kill_tick + 1) {
            EXPECT_EQ(p->live.motion, ProjectileMotion::k_free)
                << "detached in the tick after the kill";
            expectSamePosition(p->live.position, *position_at_kill);
            last_free_z = toMillimeters(p->live.position.z);
            continue;
        }
        if (p->live.motion == ProjectileMotion::k_free) {
            EXPECT_FALSE(reached_stuck) << "tick " << t;
            ASSERT_TRUE(last_free_z.has_value());
            EXPECT_LT(toMillimeters(p->live.position.z), *last_free_z) << "tick " << t;
            last_free_z = toMillimeters(p->live.position.z);
        } else {
            EXPECT_EQ(p->live.motion, ProjectileMotion::k_stuck) << "tick " << t;
            reached_stuck = true;
            EXPECT_GE(p->live.position.z, 0 * mm) << "tick " << t;
        }
    }

    ASSERT_TRUE(kill_tick.has_value()) << "test setup: the second shot must kill the target";
    EXPECT_TRUE(reached_stuck) << "the loose round must fall and stick to the floor";
    ASSERT_TRUE(explosion_ticks_after_attach.has_value());
    EXPECT_NEAR(static_cast<double>(*explosion_ticks_after_attach), static_cast<double>(fuse_ticks),
                1.0);
}

// M1 (stepProjectile's stuck_this_tick + resolveProjectileCollisions): a free round whose one
// step crosses an agent's capsule and ends on a structure wall behind it hits and attaches to the
// agent, through stepWorld.
namespace {

void expectCrossingRoundAttaches(WeaponType w) {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 7900.0;
    wall.half_x_mm = 100.0;
    wall.half_y_mm = 2000.0;
    wall.center_z_mm = 2000.0;
    wall.half_z_mm = 2000.0;
    map.structures.push_back(wall);
    Millimeters const mid = static_cast<Millimeters>(
        toMillimetersF64(suit::describe(suit::SuitType::k_light).height) / 2);
    WorldState world;
    PlayerState shooter = standingAgent(k_shooter);
    shooter.live.body.position = Vec3Point<ExactLength>{-6000 * mm, 0 * mm, 0 * mm};
    shooter.live.body.prev_position = shooter.live.body.position;
    PlayerState target = standingAgent(k_target);
    target.live.body.position = Vec3Point<ExactLength>{7400 * mm, 0 * mm, 0 * mm};
    target.live.body.prev_position = target.live.body.position;
    world.agents = {shooter, target};

    ProjectileState round = freeRound(w);
    round.spawn.owner = k_shooter;
    round.spawn.id = 555;
    round.spawn.spawn_timestamp = world.tick;
    round.live.position = Vec3Point<ExactLength>{6600 * mm, 0 * mm, mid * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{250'000 * mm / s, 0 * mm / s, 0 * mm / s};  // 2.5 m/tick
    world.projectiles = {round};

    WorldStepEvents events;
    world = stepWorld(world, WorldInput{}, map, nullptr, &events);

    std::size_t hits = 0;
    std::optional<std::uint16_t> source_yaw;
    for (DamageEvent const& d : events.damage) {
        if (d.target_agent != k_target || d.source != DamageSource::k_projectile) continue;
        ++hits;
        source_yaw = d.source_yaw;
        // stepProjectile zeroed the stored velocity when it stuck; the hit uses the segment
        // velocity instead: along +x, no faster than the launch (the segment ends at the wall).
        EXPECT_GT(d.velocity.x, 0 * mm / s) << static_cast<int>(w);
        EXPECT_LE(d.velocity.x, round.live.velocity.x) << static_cast<int>(w);
        EXPECT_LT(std::abs(d.velocity.z.numerical_value_in(mm / s)),
                  d.velocity.x.numerical_value_in(mm / s) / 10)
            << static_cast<int>(w);
    }
    EXPECT_EQ(hits, 1u) << static_cast<int>(w);
    PlayerState const* hurt = agentById(world, k_target);
    ASSERT_NE(hurt, nullptr);
    ASSERT_TRUE(hurt->live.vitals.last_damage.has_value());
    // Hurt direction points back where the round flew in from (-x, a half turn), which needs a
    // non-zero impact velocity.
    ASSERT_TRUE(source_yaw.has_value()) << static_cast<int>(w);
    EXPECT_NEAR(static_cast<double>(*source_yaw), 32768.0, 200.0) << static_cast<int>(w);
    ASSERT_EQ(events.attaches.size(), 1u) << static_cast<int>(w);
    EXPECT_EQ(events.attaches[0].agent_id, k_target);
    ProjectileState const* p = roundById(world, 555);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(p->live.attached_agent, k_target);
}

}  // namespace

// Regression for the frozen pair: several rounds attached at the same point come loose together
// when their carrier is killed by a projectile; each falls (never rises), sticks on the floor and
// explodes one fuse after its attach.
TEST(ImploderSmokeTest, StackedRoundsAllFallStickAndExplodeWhenTheirCarrierDies) {
    GameMap const map = smokeMap();
    WeaponType const w = WeaponType::k_imploder_s;
    std::int64_t const fuse_ticks = nanos(fuseOf(w).fuse_after_impact) / k_tick;
    Millimeters const mid = static_cast<Millimeters>(
        toMillimetersF64(suit::describe(suit::SuitType::k_light).height) / 2);

    WorldState world;
    world.tick = at(100 * k_tick);
    PlayerState shooter = standingAgent(k_shooter);
    shooter.live.body.position = Vec3Point<ExactLength>{-10'000 * mm, 0 * mm, 0 * mm};
    shooter.live.body.prev_position = shooter.live.body.position;
    PlayerState carrier = standingAgent(k_target);
    carrier.live.vitals.armor = 1;
    carrier.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    carrier.live.body.prev_position = carrier.live.body.position;
    world.agents = {shooter, carrier};

    Vec3<ExactLength> const offset{-200 * mm, 0 * mm, 350 * mm};
    std::vector<std::uint64_t> const stacked = {11, 12, 13};
    for (std::uint64_t id : stacked) {
        ProjectileState p = freeRound(w);
        p.spawn.id = id;
        p.spawn.owner = k_shooter;
        p.spawn.spawn_timestamp = at(90 * k_tick);
        p.live.motion = ProjectileMotion::k_attached;
        p.live.attached_agent = k_target;
        p.live.attach_offset = offset;
        p.live.position = carrier.live.body.position + offset;
        p.live.prev_position = p.live.position;
        p.live.armed_remaining_ns = fuseOf(w).fuse_after_impact;
        world.projectiles.push_back(p);
    }
    // The killing shot: a ball swept into the carrier's upper body, clear of the stacked rounds.
    ProjectileState ball = freeRound(WeaponType::k_ball_launcher);
    ball.spawn.id = 99;
    ball.spawn.owner = k_shooter;
    ball.spawn.spawn_timestamp = at(90 * k_tick);
    ball.live.prev_position = Vec3Point<ExactLength>{2500 * mm, 0 * mm, (mid + 400) * mm};
    ball.live.position = ball.live.prev_position;
    ball.live.velocity = Vec3<ExactSpeed>{-100'000 * mm / s, 0 * mm / s, 0 * mm / s};
    world.projectiles.push_back(ball);

    std::vector<std::optional<std::int64_t>> last_z(stacked.size());
    std::vector<bool> stuck(stacked.size(), false);
    std::vector<std::optional<std::int64_t>> exploded_at(stacked.size());
    bool carrier_died = false;
    for (std::int64_t t = 1; t <= fuse_ticks + 5; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        for (DeathEvent const& d : events.deaths) carrier_died |= d.victim == k_target;
        for (std::size_t i = 0; i < stacked.size(); ++i) {
            for (ExplosionEvent const& e : events.explosions) {
                if (e.projectile_id == stacked[i]) exploded_at[i] = t;
            }
            ProjectileState const* p = roundById(world, stacked[i]);
            if (p == nullptr || p->live.motion == ProjectileMotion::k_attached) continue;
            std::int64_t const z = toMillimeters(p->live.position.z);
            if (last_z[i]) EXPECT_LE(z, *last_z[i]) << "round " << i << " rose at tick " << t;
            if (p->live.motion == ProjectileMotion::k_free && last_z[i] &&
                !p->live.should_despawn) {
                EXPECT_LT(z, *last_z[i]) << "round " << i << " hangs at tick " << t;
            }
            if (p->live.motion == ProjectileMotion::k_stuck) stuck[i] = true;
            last_z[i] = z;
        }
    }

    ASSERT_TRUE(carrier_died) << "test setup: the ball must kill the carrier";
    for (std::size_t i = 0; i < stacked.size(); ++i) {
        EXPECT_TRUE(stuck[i]) << "round " << i << " must reach the floor and stick";
        ASSERT_TRUE(exploded_at[i].has_value()) << "round " << i;
        EXPECT_NEAR(static_cast<double>(*exploded_at[i]), static_cast<double>(fuse_ticks), 1.0)
            << "round " << i;
    }
}

TEST(StickyCrossingTest, ExTipCrossingAnAgentIntoAWallAttachesToTheAgent) {
    expectCrossingRoundAttaches(WeaponType::k_imploder_s);
}

TEST(StickyCrossingTest, StickyGrenadeCrossingAnAgentIntoAWallAttachesToTheAgent) {
    expectCrossingRoundAttaches(WeaponType::k_grenade_sticky_explosive);
}

TEST(ContactRuleTest, LooseRoundWithARunningCountdownIsNeverHardFuseDue) {
    WeaponType const w = WeaponType::k_grenade_sticky_explosive;
    std::int64_t const hard = nanos(fuseOf(w).hard_fuse);
    ProjectileState loose = freeRound(w);
    loose.live.armed_remaining_ns = 1 * ns;
    EXPECT_FALSE(contactRule(loose, at(hard)).hard_fuse_due);
    EXPECT_FALSE(contactRule(loose, at(hard * 10)).hard_fuse_due);
}

TEST(ContactRuleTest, MortarBouncesUntilItsWindowThenHasItsRowsProximityRadius) {
    WeaponType const w = WeaponType::k_mortar;
    ASSERT_EQ(weapon::behavior(w), weapon::ImpactBehavior::k_bouncy);
    std::int64_t const window = nanos(fuseOf(w).bounce_window);
    ContactRule const inside = contactRule(freeRound(w), at(window - k_tick));
    EXPECT_TRUE(inside.bounces);
    EXPECT_QUANTITY_EQ(0.0 * mm, inside.proximity_radius);
    ContactRule const past = contactRule(freeRound(w), at(window));
    EXPECT_FALSE(past.bounces);
    EXPECT_QUANTITY_EQ(fuseOf(w).proximity_radius, past.proximity_radius);
}

TEST(ResolveProjectileCollisionsBehaviorTest, TeammateStillCarriesTheRoundWithFriendlyFireOff) {
    PlayerState agent = standingAgent(2);
    agent.spawn.team_id = 1;
    PlayerState firer = standingAgent(7);
    firer.spawn.team_id = 1;
    firer.live.body.position = Vec3Point<ExactLength>{-20'000 * mm, 0 * mm, 0 * mm};
    firer.live.body.prev_position = firer.live.body.position;
    std::vector<PlayerState> agents = {agent, firer};
    ProjectileState round = roundSweepingIntoAgent(WeaponType::k_imploder_s);
    round.spawn.owner_team = 1;
    std::vector<ProjectileState> rounds = {round};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false, &attaches);

    EXPECT_EQ(agents[0].live.vitals.armor, agent.live.vitals.armor)
        << "friendly fire off: no damage";
    EXPECT_TRUE(damage.empty());
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(rounds[0].live.attached_agent, 2u);
    EXPECT_EQ(attaches.size(), 1u);
}

TEST(ExplosionNonFreeRoundsTest, BlastPushesOnlyFreeRounds) {
    Explosion blast;
    blast.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    blast.source_weapon = WeaponType::k_disc_launcher_s;

    ProjectileState free_round = freeRound(WeaponType::k_ball_launcher);
    free_round.live.position = Vec3Point<ExactLength>{500 * mm, 0 * mm, 500 * mm};
    ProjectileState stuck = freeRound(WeaponType::k_grenade_sticky_explosive);
    stuck.live.motion = ProjectileMotion::k_stuck;
    stuck.live.position = Vec3Point<ExactLength>{-500 * mm, 0 * mm, 500 * mm};
    ProjectileState attached = attachedTo(4);
    attached.live.position = Vec3Point<ExactLength>{0 * mm, 500 * mm, 500 * mm};
    std::vector<ProjectileState> rounds = {free_round, stuck, attached};
    std::vector<PlayerState> agents;

    applyExplosionForce(blast, 1'000'000.0 * kg * mm / s, 100.0, 3, 0, &agents, &rounds);

    EXPECT_GT(rounds[0].live.velocity.x, 0 * mm / s)
        << "test setup: the blast reaches the free round";
    expectZeroVelocity(rounds[1].live.velocity);
    EXPECT_QUANTITY_EQ(attached.live.velocity.x, rounds[2].live.velocity.x);
    EXPECT_QUANTITY_EQ(attached.live.velocity.y, rounds[2].live.velocity.y);
    EXPECT_QUANTITY_EQ(attached.live.velocity.z, rounds[2].live.velocity.z);
}

TEST(ExplosionNonFreeRoundsTest, BlastDoesNotPushALooseRoundWithARunningCountdown) {
    Explosion blast;
    blast.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    blast.source_weapon = WeaponType::k_disc_launcher_s;
    ProjectileState loose = freeRound(WeaponType::k_imploder_s);
    loose.live.armed_remaining_ns = fuseOf(loose.spawn.weapon).fuse_after_impact;
    loose.live.position = Vec3Point<ExactLength>{500 * mm, 0 * mm, 500 * mm};
    loose.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -300 * mm / s};
    ProjectileState control = freeRound(WeaponType::k_imploder_s);
    control.live.position = loose.live.position;
    control.live.velocity = loose.live.velocity;
    std::vector<ProjectileState> rounds = {loose, control};
    std::vector<PlayerState> agents;

    applyExplosionForce(blast, 1'000'000.0 * kg * mm / s, 100.0, 3, 0, &agents, &rounds);

    EXPECT_GT(rounds[1].live.velocity.x, 0 * mm / s)
        << "test setup: the blast reaches an unarmed round";
    EXPECT_QUANTITY_EQ(loose.live.velocity.x, rounds[0].live.velocity.x);
    EXPECT_QUANTITY_EQ(loose.live.velocity.y, rounds[0].live.velocity.y);
    EXPECT_QUANTITY_EQ(loose.live.velocity.z, rounds[0].live.velocity.z);
}

// --- the k_landing flag round (k_flag_throw) ---

namespace {

std::int64_t flagRoundRadiusMm() {
    return std::llround(
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm));
}

ProjectileState flagRound() {
    ProjectileState p = freeRound(WeaponType::k_flag_throw);
    p.spawn.id = flagProjectileId(0, 1);
    return p;
}

ProjectileState bulletCrossing(Vec3Point<ExactLength> const& through) {
    ProjectileState bullet = freeRound(WeaponType::k_chaingun_s);
    bullet.spawn.id = 5;
    bullet.spawn.owner = 3;
    bullet.live.prev_position = through;
    bullet.live.prev_position.x -= 2000 * mm;
    bullet.live.position = through;
    bullet.live.position.x += 2000 * mm;
    bullet.live.velocity = Vec3<ExactSpeed>{400'000 * mm / s, 0 * mm / s, 0 * mm / s};
    return bullet;
}

}  // namespace

TEST(ContactRuleTest, FlagRoundBouncesAndLandsWithoutProximityOrHardFuse) {
    ASSERT_EQ(weapon::behavior(WeaponType::k_flag_throw), weapon::ImpactBehavior::k_landing);
    ProjectileState const p = flagRound();
    for (std::int64_t age : {std::int64_t{0}, k_tick, 60'000 * k_tick}) {
        ContactRule const r = contactRule(p, at(age));
        EXPECT_TRUE(r.bounces) << age;
        EXPECT_TRUE(r.lands) << age;
        EXPECT_FALSE(r.sticks) << age;
        EXPECT_FALSE(r.hovers) << age;
        EXPECT_FALSE(r.hard_fuse_due) << age;
        EXPECT_QUANTITY_EQ(0.0 * mm, r.proximity_radius);
    }
}

TEST(StepProjectileBehaviorTest, FlagRoundFallingOntoAFloorComesToRestAndIsNeverDespawned) {
    GameMap const map = flatFloor();
    ProjectileState p = fallingOntoFloor(WeaponType::k_flag_throw);
    p.live.velocity.x = 2000 * mm / s;

    std::int64_t now = 0;
    for (int tick = 0; tick < 50 && p.live.motion == ProjectileMotion::k_free; ++tick) {
        now += k_tick;
        p = stepProjectile(p, map, at(now));
        ASSERT_FALSE(p.live.should_despawn) << "tick " << tick;
    }
    ASSERT_EQ(p.live.motion, ProjectileMotion::k_stuck);
    expectZeroVelocity(p.live.velocity);
    EXPECT_NEAR(toMillimeters(p.live.position.z), flagRoundRadiusMm(), 1.0)
        << "resting on the floor";
    Vec3Point<ExactLength> const rest = p.live.position;
    for (int tick = 0; tick < 200; ++tick) {
        now += k_tick;
        p = stepProjectile(p, map, at(now));
        ASSERT_FALSE(p.live.should_despawn) << "tick " << tick;
        ASSERT_EQ(p.live.motion, ProjectileMotion::k_stuck) << "tick " << tick;
        expectSamePosition(p.live.position, rest);
    }
}

// verticalSideCavern: a solid wall whose face is at x = +7800 mm (8000 minus its half-width).
TEST(StepProjectileBehaviorTest, FlagRoundHittingAWallLosesItsIntoWallSpeedThenLandsAtItsFoot) {
    GameMap const map = verticalSideCavern();
    constexpr std::int64_t k_wall_face_mm = 7800;
    ProjectileState p = flagRound();
    p.live.position = Vec3Point<ExactLength>{7000 * mm, 0 * mm, 2000 * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{20'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::int64_t now = 0;
    bool hit_wall = false;
    for (int tick = 0; tick < 500 && p.live.motion == ProjectileMotion::k_free; ++tick) {
        now += k_tick;
        p = stepProjectile(p, map, at(now));
        ASSERT_FALSE(p.live.should_despawn) << "tick " << tick;
        ASSERT_LE(toMillimeters(p.live.position.x) + flagRoundRadiusMm(), k_wall_face_mm + 1)
            << "inside the wall, tick " << tick;
        if (!hit_wall && p.live.velocity.x <= 0 * mm / s) {
            hit_wall = true;
            EXPECT_EQ(p.live.motion, ProjectileMotion::k_free) << "a wall contact never lands it";
            EXPECT_GT(toMillimeters(p.live.position.z), 1000) << "still well above the floor";
            EXPECT_QUANTITY_NEAR(0.0 * mm / s, Speed{p.live.velocity.x}, 1.0 * mm / s)
                << "restitution 0: the into-wall component is removed, not reflected";
        }
    }
    ASSERT_TRUE(hit_wall) << "setup: the round never reached the wall";
    ASSERT_EQ(p.live.motion, ProjectileMotion::k_stuck) << "it slid down and landed on the floor";
    EXPECT_NEAR(toMillimeters(p.live.position.z), flagRoundRadiusMm(), 1.0);
    EXPECT_FALSE(p.live.should_despawn);
}

TEST(ResolveProjectileCollisionsBehaviorTest, FlagRoundPassesThroughAnAgentWithoutAHit) {
    ProjectileState p = roundSweepingIntoAgent(WeaponType::k_flag_throw);
    p.spawn.id = flagProjectileId(0, 1);
    std::vector<PlayerState> agents = {standingAgent(2)};
    auto const armor_before = agents[0].live.vitals.armor;
    std::vector<ProjectileState> rounds = {p};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;

    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, true, &attaches);

    EXPECT_TRUE(damage.empty());
    EXPECT_TRUE(attaches.empty());
    EXPECT_EQ(agents[0].live.vitals.armor, armor_before);
    ASSERT_EQ(rounds.size(), 1u);
    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_free);
    expectSamePosition(rounds[0].live.position, p.live.position);
    EXPECT_QUANTITY_EQ(p.live.velocity.x, rounds[0].live.velocity.x);
    EXPECT_QUANTITY_EQ(p.live.velocity.z, rounds[0].live.velocity.z);
}

TEST(ResolveProjectileCollisionsBehaviorTest, BulletCrossingAFreeFlagRoundPushesIt) {
    ProjectileState flag = flagRound();
    flag.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    flag.live.prev_position = flag.live.position;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {flag, bulletCrossing(flag.live.position)};

    resolveProjectileCollisions(&agents, at(0), &rounds);

    EXPECT_GT(rounds[0].live.velocity.x, 0 * mm / s) << "the flag round is pushed along the bullet";
    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_free);
}

// A blast pushes a free flag round by applyExplosionForce's documented linear falloff (at the
// nearest point of its hit volume) over
// the k_flag body mass, scaled by k_flag_impulse_scale and not capped -- even a push of tens of
// m/s.
TEST(ExplosionNonFreeRoundsTest, BlastPushesAFlyingFlagRoundScaledUncapped) {
    Explosion blast;
    blast.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    blast.source_weapon = WeaponType::k_disc_launcher_s;
    Length const radius = explosionRadius(blast);
    ProjectileState flag = flagRound();
    flag.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1000 * mm};
    flag.live.prev_position = flag.live.position;
    std::vector<PlayerState> agents;

    for (double peak_kg_mm_s : {1'000'000.0, 100'000'000.0}) {
        std::vector<ProjectileState> rounds = {flag};
        MomentumF64 const peak = peak_kg_mm_s * kg * mm / s;
        applyExplosionForce(blast, peak, 0.0, 3, 0, &agents, &rounds);
        Vec3<Length> const blast_at{0.0 * mm, 0.0 * mm, 0.0 * mm};
        Vec3Point<ExactLength> const pole_base = flagPoleBaseOf(flag.live.position);
        Vec3<Length> const base{Length{pole_base.x}, Length{pole_base.y}, Length{pole_base.z}};
        Length const d = magnitude(nearestFlagPoint(base, blast_at) - blast_at);
        double const ratio = (d / radius).numerical_value_in(mp_units::one);
        double const falloff = ratio <= 0.5 ? 1.0 : (1.0 - ratio) / 0.5;
        Speed const expected = peak * falloff * k_flag_impulse_scale /
                               weapon::describe(weapon::ProjectileType::k_flag).mass;
        EXPECT_QUANTITY_NEAR(expected, Speed{rounds[0].live.velocity.z}, 1.0 * mm / s)
            << peak_kg_mm_s;
        EXPECT_QUANTITY_EQ(0 * mm / s, rounds[0].live.velocity.x);
    }
}

TEST(ResolveProjectileCollisionsBehaviorTest, BulletCrossingARestingFlagRoundLeavesItUntouched) {
    ProjectileState flag = flagRound();
    flag.live.motion = ProjectileMotion::k_stuck;
    flag.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    flag.live.prev_position = flag.live.position;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {flag, bulletCrossing(flag.live.position)};

    resolveProjectileCollisions(&agents, at(0), &rounds);

    expectZeroVelocity(rounds[0].live.velocity);
    expectSamePosition(rounds[0].live.position, flag.live.position);
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_stuck);
    EXPECT_FALSE(rounds[0].live.should_despawn);
}

// --- ProjectileScratch::rest_normal ---

namespace {

// flatFloor() with one unyawed wedge 4 m long rising 1 m along +x, its footprint on the floor.
GameMap floorWithWedge() {
    GameMap map = flatFloor();
    StructurePrimitive wedge;
    wedge.kind = StructureKind::k_wedge;
    wedge.center_z_mm = 500.0;
    wedge.half_x_mm = 2000.0;
    wedge.half_y_mm = 2000.0;
    wedge.half_z_mm = 500.0;
    map.structures.push_back(wedge);
    return map;
}

// The outward normal of that wedge's top face, from structure_primitive.hpp's geometry: the top
// rises 2 * half_z over 2 * half_x along +x.
Vec3<double> wedgeTopNormal() {
    double const len = std::sqrt(1.0 * 1.0 + 4.0 * 4.0);
    return Vec3<double>{-1.0 / len, 0.0, 4.0 / len};
}

void expectZeroNormal(Vec3<double> const& n) {
    EXPECT_EQ(n.x, 0.0);
    EXPECT_EQ(n.y, 0.0);
    EXPECT_EQ(n.z, 0.0);
}

void expectNormalNear(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_NEAR(actual.x, expected.x, 1e-9);
    EXPECT_NEAR(actual.y, expected.y, 1e-9);
    EXPECT_NEAR(actual.z, expected.z, 1e-9);
}

}  // namespace

TEST(StepProjectileRestNormalTest, FlagRoundOnFlatGroundRestsWithUpNormalAndZeroBefore) {
    GameMap const map = flatFloor();
    ProjectileState p = flagRound();
    p.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1500 * mm};
    p.live.prev_position = p.live.position;

    std::int64_t now = 0;
    for (int tick = 0; tick < 200 && p.live.motion == ProjectileMotion::k_free; ++tick) {
        now += k_tick;
        p = stepProjectile(p, map, at(now));
        if (p.live.motion == ProjectileMotion::k_free) expectZeroNormal(p.scratch.rest_normal);
    }
    ASSERT_EQ(p.live.motion, ProjectileMotion::k_stuck);
    ASSERT_TRUE(p.scratch.stuck_this_tick);
    expectNormalNear(Vec3<double>{0.0, 0.0, 1.0}, p.scratch.rest_normal);
}

TEST(StepProjectileRestNormalTest, FlagRoundOnAWalkableWedgeTopRestsWithThatTopsNormal) {
    ASSERT_GE(wedgeTopNormal().z, k_walk_support_cos) << "setup: the wedge top is a floor";
    GameMap const map = floorWithWedge();
    ProjectileState p = flagRound();
    p.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    p.live.prev_position = p.live.position;

    std::int64_t now = 0;
    for (int tick = 0; tick < 200 && p.live.motion == ProjectileMotion::k_free; ++tick) {
        now += k_tick;
        p = stepProjectile(p, map, at(now));
    }
    ASSERT_EQ(p.live.motion, ProjectileMotion::k_stuck);
    EXPECT_GT(toMillimeters(p.live.position.z), 400)
        << "setup: resting on the wedge, not the floor";
    expectNormalNear(wedgeTopNormal(), p.scratch.rest_normal);
}

// verticalSideCavern: a vertical wall face at x = +7800 mm.
TEST(StepProjectileRestNormalTest, FlagRoundStrikingAVerticalWallHasNoRestNormal) {
    GameMap const map = verticalSideCavern();
    ProjectileState p = flagRound();
    p.live.position = Vec3Point<ExactLength>{7000 * mm, 0 * mm, 2000 * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{20'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::int64_t now = 0;
    bool hit_wall = false;
    for (int tick = 0; tick < 500 && !hit_wall; ++tick) {
        now += k_tick;
        p = stepProjectile(p, map, at(now));
        if (p.live.velocity.x <= 0 * mm / s) hit_wall = true;
        ASSERT_EQ(p.live.motion, ProjectileMotion::k_free) << "tick " << tick;
        expectZeroNormal(p.scratch.rest_normal);
    }
    ASSERT_TRUE(hit_wall) << "setup: the round never reached the wall";
}

TEST(StepProjectileRestNormalTest, FlagRoundAlreadyAtRestHasNoRestNormal) {
    GameMap const map = flatFloor();
    ProjectileState p = flagRound();
    p.live.motion = ProjectileMotion::k_stuck;
    p.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, flagRoundRadiusMm() * mm};
    p.live.prev_position = p.live.position;
    p.scratch.rest_normal = Vec3<double>{0.0, 0.0, 1.0};  // a leftover from an earlier call

    ProjectileState const next = stepProjectile(p, map, at(k_tick));

    ASSERT_EQ(next.live.motion, ProjectileMotion::k_stuck);
    expectZeroNormal(next.scratch.rest_normal);
}

TEST(StepProjectileRestNormalTest, FlagRoundHeldByTheContainmentBackstopRestsWithUpNormal) {
    GameMap const map = flatFloor();  // solid below z == 0
    ProjectileState p = flagRound();
    p.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, -3000 * mm};
    p.live.prev_position = p.live.position;

    ProjectileState const next = stepProjectile(p, map, at(k_tick));

    ASSERT_EQ(next.live.motion, ProjectileMotion::k_stuck);
    expectNormalNear(Vec3<double>{0.0, 0.0, 1.0}, next.scratch.rest_normal);
}

TEST(StepProjectileRestNormalTest, StickyRoundStickingToTheGroundHasNoRestNormal) {
    GameMap const map = flatFloor();
    ProjectileState const next =
        stepProjectile(fallingOntoFloor(WeaponType::k_imploder_s), map, at(0));
    ASSERT_EQ(next.live.motion, ProjectileMotion::k_stuck);
    expectZeroNormal(next.scratch.rest_normal);
}

// --- Fuse::arm_delay, ContactRule::armed, the unarmed agent bounce ---
// Every boundary is read from the mortar's own weapon::Fuse row.

TEST(ContactRuleTest, MortarIsUnarmedBeforeItsArmDelayAndBouncesWithoutProximityOrHardFuse) {
    WeaponType const w = WeaponType::k_mortar;
    std::int64_t const arm = nanos(fuseOf(w).arm_delay);
    ASSERT_GT(arm, k_tick);
    for (std::int64_t age : {std::int64_t{0}, arm - k_tick}) {
        ContactRule const r = contactRule(freeRound(w), at(age));
        EXPECT_FALSE(r.armed) << "age " << age;
        EXPECT_TRUE(r.bounces) << "age " << age;
        EXPECT_QUANTITY_EQ(0.0 * mm, r.proximity_radius);
        EXPECT_FALSE(r.hard_fuse_due) << "age " << age;
    }
}

TEST(ContactRuleTest, MortarIsArmedFromItsArmDelayAndStillBouncesInsideItsWindow) {
    WeaponType const w = WeaponType::k_mortar;
    std::int64_t const arm = nanos(fuseOf(w).arm_delay);
    std::int64_t const window = nanos(fuseOf(w).bounce_window);
    ASSERT_LT(arm, window);
    for (std::int64_t age : {arm, window - k_tick}) {
        ContactRule const r = contactRule(freeRound(w), at(age));
        EXPECT_TRUE(r.armed) << "age " << age;
        EXPECT_TRUE(r.bounces) << "age " << age;
        EXPECT_QUANTITY_EQ(0.0 * mm, r.proximity_radius);
        EXPECT_FALSE(r.hard_fuse_due) << "age " << age;
    }
}

TEST(ContactRuleTest, MortarPastItsWindowIsArmedWithProximityAndHardFuseComesDueAtItsRow) {
    WeaponType const w = WeaponType::k_mortar;
    std::int64_t const window = nanos(fuseOf(w).bounce_window);
    std::int64_t const hard = nanos(fuseOf(w).hard_fuse);
    ASSERT_GT(hard, window);

    ContactRule const past = contactRule(freeRound(w), at(window));
    EXPECT_TRUE(past.armed);
    EXPECT_FALSE(past.bounces);
    EXPECT_GT(past.proximity_radius, 0.0 * mm);
    EXPECT_FALSE(past.hard_fuse_due);

    ContactRule const fused = contactRule(freeRound(w), at(hard));
    EXPECT_TRUE(fused.armed);
    EXPECT_TRUE(fused.hard_fuse_due);
    EXPECT_GT(fused.proximity_radius, 0.0 * mm);
}

TEST(ContactRuleTest, WeaponsWithoutAnArmDelayAreArmedAtLaunch) {
    for (auto const& entry : weapon::k_fuse_extensions) {
        if (entry.value.arm_delay > 0 * ns) continue;
        EXPECT_TRUE(contactRule(freeRound(entry.key), at(0)).armed)
            << "weapon " << static_cast<int>(entry.key);
    }
    for (int i = 0; i < static_cast<int>(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (w == WeaponType::k_none || hasExtension<weapon::Fuse>(w)) continue;
        EXPECT_TRUE(contactRule(freeRound(w), at(0)).armed) << "no Fuse, weapon " << i;
    }
}

// An unarmed shell touching an agent damages it, bounces off and flies on.
TEST(ResolveProjectileCollisionsBehaviorTest, UnarmedMortarHitsAnAgentThenBouncesOffWithoutABlast) {
    PlayerState const before = standingAgent(2);
    std::vector<PlayerState> agents = {before};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(WeaponType::k_mortar)};
    ASSERT_FALSE(contactRule(rounds[0], at(0)).armed);
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false, &attaches);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].target_agent, 2u);
    EXPECT_LT(agents[0].live.vitals.armor, before.live.vitals.armor);
    EXPECT_TRUE(attaches.empty());

    ProjectileState const& p = rounds[0];
    EXPECT_FALSE(p.live.should_despawn) << "no blast before arm_delay";
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_free);
    // It came in along -x at the agent standing at the origin: it now flies back along +x and the
    // agent is pushed along -x (resolveBodyCollision with the agent's mass).
    EXPECT_GT(p.live.velocity.x, 0 * mm / s);
    EXPECT_LT(agents[0].live.body.velocity.x, 0 * mm / s);
    EXPECT_GT(p.live.position.x, before.live.body.position.x)
        << "pushed out on the side it came from";
}

// --- bouncing contacts and blunt direct hits ---------------

namespace {

std::int32_t hitpointsOf(PlayerState const& a) {
    return a.live.vitals.shield + a.live.vitals.armor;
}

// bounceContactHitpoints at the head-on closing speed of `round` on `before`, less the suit's
// armor damage reduction: what a bouncing contact removes from an agent with no shield.
std::int64_t bouncingDemand(PlayerState const& before, ProjectileState const& round) {
    Speed const closing =
        magnitude(Vec3<Speed>{round.live.velocity} - Vec3<Speed>{before.live.body.velocity});
    return bounceContactHitpoints(round.spawn.weapon, suit::describe(before.spawn.suit_type).mass,
                                  closing) -
           suit::describe(before.spawn.suit_type).armor_damage_reduction;
}

}  // namespace

TEST(ResolveProjectileCollisionsBehaviorTest,
     UnarmedMortarContactDemandsItsBounceContactHitpoints) {
    PlayerState const before = standingAgent(2);
    std::vector<PlayerState> agents = {before};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(WeaponType::k_mortar)};
    ASSERT_FALSE(contactRule(rounds[0], at(0)).armed);
    resolveProjectileCollisions(&agents, at(0), &rounds, nullptr, false);
    ASSERT_NE(agents[0].live.body.velocity.x, 0 * mm / s)
        << "setup: the shell must bounce off the agent";
    EXPECT_EQ(hitpointsOf(before) - hitpointsOf(agents[0]),
              bouncingDemand(before, roundSweepingIntoAgent(WeaponType::k_mortar)));
}

TEST(ResolveProjectileCollisionsBehaviorTest, BallContactDemandsItsBounceContactHitpoints) {
    PlayerState const before = standingAgent(2);
    std::vector<PlayerState> agents = {before};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(WeaponType::k_ball_launcher)};
    resolveProjectileCollisions(&agents, at(0), &rounds, nullptr, false);
    ASSERT_NE(agents[0].live.body.velocity.x, 0 * mm / s)
        << "setup: the ball must bounce off the agent";
    EXPECT_EQ(hitpointsOf(before) - hitpointsOf(agents[0]),
              bouncingDemand(before, roundSweepingIntoAgent(WeaponType::k_ball_launcher)));
}

// projectile.hpp: an unarmed shell returning to its shooter after the owner grace but before its
// arm_delay hits the shooter with its bouncing-contact damage (self-damage always lands).
TEST(ResolveProjectileCollisionsBehaviorTest,
     UnarmedMortarReturningToItsShooterDealsBouncingDamage) {
    WeaponType const w = WeaponType::k_mortar;
    ASSERT_LT(nanos(k_owner_collision_grace), nanos(fuseOf(w).arm_delay) - k_tick)
        << "setup: the owner grace has ended before the shell is armed";
    TickPoint const now = at(nanos(fuseOf(w).arm_delay) - k_tick);
    PlayerState const before = standingAgent(7);  // the round's owner
    std::vector<PlayerState> agents = {before};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(w)};
    ASSERT_EQ(rounds[0].spawn.owner, before.spawn.agent_id);
    ASSERT_FALSE(contactRule(rounds[0], now).armed);
    resolveProjectileCollisions(&agents, now, &rounds, nullptr, false);
    ASSERT_NE(agents[0].live.body.velocity.x, 0 * mm / s)
        << "setup: the shell must reach its shooter";
    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_EQ(hitpointsOf(before) - hitpointsOf(agents[0]),
              bouncingDemand(before, roundSweepingIntoAgent(w)));
}

// An exploding row's round despawning on an agent deals its direct hit and pushes the agent along
// its flight by directImpactImpulse (head on here).
TEST(ResolveProjectileCollisionsBehaviorTest,
     ExplodingRoundDespawningOnAnAgentDealsItsDirectHitAndPushesIt) {
    for (WeaponType const w :
         {WeaponType::k_disc_launcher_s, WeaponType::k_grenade_launcher_m, WeaponType::k_mortar}) {
        TickPoint const now =
            hasExtension<weapon::Fuse>(w) ? at(nanos(fuseOf(w).arm_delay)) : at(0);
        PlayerState const before = standingAgent(2);
        std::vector<PlayerState> agents = {before};
        ProjectileState const sweeping = roundSweepingIntoAgent(w);
        std::vector<ProjectileState> rounds = {sweeping};
        ASSERT_TRUE(contactRule(rounds[0], now).armed) << static_cast<int>(w);
        resolveProjectileCollisions(&agents, now, &rounds, nullptr, false);
        EXPECT_TRUE(rounds[0].live.should_despawn) << static_cast<int>(w);
        Speed const relative_speed =
            magnitude(Vec3<Speed>{sweeping.live.velocity} - Vec3<Speed>{before.live.body.velocity});
        KilogramF64 const mass = suit::describe(before.spawn.suit_type).mass;
        EXPECT_EQ(hitpointsOf(before) - hitpointsOf(agents[0]),
                  directImpactHitpoints(w, mass, relative_speed) -
                      suit::describe(before.spawn.suit_type).armor_damage_reduction)
            << static_cast<int>(w);
        Speed const expected_vx{-directImpactImpulse(w, mass, relative_speed) / mass};
        ASSERT_LT(expected_vx, Speed{}) << static_cast<int>(w);
        EXPECT_QUANTITY_NEAR(expected_vx, Speed{agents[0].live.body.velocity.x}, 2.0 * mm / s)
            << static_cast<int>(w);
    }
}

namespace {

// A round and an agent at the middle of its capsule, both moving at `velocity`, so the two touch
// at relative speed 0.
struct RestingContact {
    PlayerState agent;
    ProjectileState round;
};

RestingContact restingContact(WeaponType w, Vec3<ExactSpeed> const& velocity) {
    RestingContact c{standingAgent(2), freeRound(w)};
    Millimeters const mid = static_cast<Millimeters>(
        toMillimetersF64(suit::describe(suit::SuitType::k_light).height) / 2);
    c.agent.live.body.velocity = velocity;
    c.round.spawn.owner = 7;
    c.round.spawn.id = 99;
    c.round.live.prev_position = Vec3Point<ExactLength>{0 * mm, 0 * mm, mid * mm};
    c.round.live.position = c.round.live.prev_position;
    c.round.live.velocity = velocity;
    return c;
}

}  // namespace

TEST(ResolveProjectileCollisionsBehaviorTest,
     BouncingContactExchangingNoImpulseRemovesNothingAndEmitsNoEvent) {
    for (WeaponType const w : {WeaponType::k_ball_launcher, WeaponType::k_mortar}) {
        RestingContact const c =
            restingContact(w, Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s});
        std::vector<PlayerState> agents = {c.agent};
        std::vector<ProjectileState> rounds = {c.round};
        std::vector<DamageEvent> damage;
        resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false);
        ASSERT_FALSE(rounds[0].live.should_despawn) << "setup: a bouncing contact keeps flying";
        expectZeroVelocity(agents[0].live.body.velocity);
        EXPECT_EQ(hitpointsOf(agents[0]), hitpointsOf(c.agent)) << static_cast<int>(w);
        EXPECT_TRUE(damage.empty()) << static_cast<int>(w);
    }
}

TEST(ResolveProjectileCollisionsBehaviorTest,
     ArmedRoundHittingAtRelativeSpeedZeroDealsItsYieldAlone) {
    for (WeaponType const w :
         {WeaponType::k_disc_launcher_s, WeaponType::k_chaingun_s, WeaponType::k_mortar}) {
        PlayerState const probe = standingAgent(2);
        std::int64_t const removed = std::max<std::int64_t>(
            0, directImpactHitpoints(w, suit::describe(probe.spawn.suit_type).mass, Speed{}) -
                   suit::describe(probe.spawn.suit_type).armor_damage_reduction);
        TickPoint const now =
            hasExtension<weapon::Fuse>(w) ? at(nanos(fuseOf(w).arm_delay)) : at(0);
        for (std::int64_t const speed_mm_s : {std::int64_t{0}, std::int64_t{4000}}) {
            Vec3<ExactSpeed> const velocity{speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};
            RestingContact const c = restingContact(w, velocity);
            std::vector<PlayerState> agents = {c.agent};
            std::vector<ProjectileState> rounds = {c.round};
            std::vector<DamageEvent> damage;
            ASSERT_TRUE(contactRule(rounds[0], now).armed) << static_cast<int>(w);
            resolveProjectileCollisions(&agents, now, &rounds, &damage, false);
            EXPECT_TRUE(rounds[0].live.should_despawn) << static_cast<int>(w);
            EXPECT_EQ(hitpointsOf(c.agent) - hitpointsOf(agents[0]), removed)
                << static_cast<int>(w);
            EXPECT_EQ(damage.empty(), removed == 0) << static_cast<int>(w);
        }
    }
}

TEST(ResolveProjectileCollisionsBehaviorTest, ADemandThatRoundsToZeroAtASmallSpeedEmitsNoEvent) {
    RestingContact c = restingContact(WeaponType::k_disc_launcher_s,
                                      Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s});
    c.round.live.velocity = Vec3<ExactSpeed>{1 * mm / s, 0 * mm / s, 0 * mm / s};
    ASSERT_EQ(
        directImpactHitpoints(WeaponType::k_disc_launcher_s,
                              suit::describe(c.agent.spawn.suit_type).mass, Speed{1 * mm / s}),
        0);
    std::vector<PlayerState> agents = {c.agent};
    std::vector<ProjectileState> rounds = {c.round};
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false);
    EXPECT_TRUE(rounds[0].live.should_despawn);
    EXPECT_EQ(hitpointsOf(agents[0]), hitpointsOf(c.agent));
    EXPECT_TRUE(damage.empty());
}

TEST(ResolveProjectileCollisionsBehaviorTest,
     AnArmThrowableAtRelativeSpeedZeroStillEmitsItsForcedFlagDropWithNothingRemoved) {
    WeaponType const w = WeaponType::k_grenade_impact_impulse;
    ASSERT_TRUE(weapon::isArmThrowable(w));
    TickPoint const now = hasExtension<weapon::Fuse>(w) ? at(nanos(fuseOf(w).arm_delay)) : at(0);
    RestingContact c = restingContact(w, Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s});
    c.agent.live.arm.item = ArmItem::k_flag;
    std::vector<PlayerState> agents = {c.agent};
    std::vector<ProjectileState> rounds = {c.round};
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, now, &rounds, &damage, false);
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].amount, 0);
    EXPECT_EQ(damage[0].flag_drop, FlagDropKind::k_conc);
    EXPECT_EQ(hitpointsOf(agents[0]), hitpointsOf(c.agent));
}

// The same contact once armed (inside the bounce window) is a blast.
TEST(ResolveProjectileCollisionsBehaviorTest, ArmedMortarInsideItsWindowExplodesOnAnAgent) {
    WeaponType const w = WeaponType::k_mortar;
    TickPoint const now = at(nanos(fuseOf(w).arm_delay));
    std::vector<PlayerState> agents = {standingAgent(2)};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(w)};
    ASSERT_TRUE(contactRule(rounds[0], now).armed);
    ASSERT_TRUE(contactRule(rounds[0], now).bounces) << "setup: still inside the bounce window";
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, now, &rounds, &damage);

    EXPECT_EQ(damage.size(), 1u);
    EXPECT_TRUE(rounds[0].live.should_despawn);
}

// A surface contact bounces the shell until its bounce window ends,
// armed or not, and despawns (blasts) it from then on.
TEST(StepProjectileBehaviorTest, MortarBouncesOffTheFloorUntilItsWindowThenDespawns) {
    GameMap const map = flatFloor();
    WeaponType const w = WeaponType::k_mortar;
    std::int64_t const window = nanos(fuseOf(w).bounce_window);
    for (std::int64_t age : {std::int64_t{0}, window - k_tick}) {
        ProjectileState const next = stepProjectile(fallingOntoFloor(w), map, at(age));
        EXPECT_FALSE(next.live.should_despawn) << "age " << age;
        EXPECT_EQ(next.live.motion, ProjectileMotion::k_free);
        EXPECT_GT(next.live.velocity.z, 0 * mm / s) << "age " << age;
    }
    EXPECT_TRUE(stepProjectile(fallingOntoFloor(w), map, at(window)).live.should_despawn);
}

// The entity class and the table agree on the mortar shell's restitution.
TEST(MortarShellTest, RestitutionMatchesTheTableInBothPlaces) {
    EXPECT_DOUBLE_EQ(MortarShell::restitution(),
                     weapon::describe(weapon::ProjectileType::k_mortar_shell).restitution);
}

// Dropped the same way inside the bounce window, the mortar shell rebounds lower than a bouncy
// round of higher restitution.
TEST(StepProjectileBehaviorTest, MortarShellReboundsLowerThanABodyOfHigherRestitution) {
    GameMap const map = flatFloor();
    WeaponType const mortar = WeaponType::k_mortar;
    WeaponType const bouncier = WeaponType::k_grenade_launcher_s;
    ASSERT_GT(weapon::describe(weapon::projectile(bouncier)).restitution,
              weapon::describe(weapon::projectile(mortar)).restitution);
    ProjectileState const shell = stepProjectile(fallingOntoFloor(mortar), map, at(0));
    ProjectileState const other = stepProjectile(fallingOntoFloor(bouncier), map, at(0));
    ASSERT_GT(shell.live.velocity.z, 0 * mm / s) << "setup: the shell rebounds";
    ASSERT_GT(other.live.velocity.z, 0 * mm / s) << "setup: the other body rebounds";
    EXPECT_LT(shell.live.velocity.z, other.live.velocity.z);
}

// Smoke: a heavy fires the mortar at the floor 2 m ahead through stepWorld. No blast before the
// shell is armed; exactly one blast before its hard fuse.
TEST(MortarArmingSmokeTest, ShellFiredAtTheFloorNeverBlastsBeforeItsArmDelayAndBlastsOnce) {
    WeaponType const w = WeaponType::k_mortar;
    // A wide flat floor, so the shell's shallow rebound lands again before it leaves the map.
    GameMap map;
    map_fixtures_detail::initExtent(&map, 9, 9, 100'000.0);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(9, 9, 100'000.0, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    WorldState world;
    PlayerState shooter = standingAgent(k_shooter);
    shooter.spawn.suit_type = suit::SuitType::k_heavy;
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    shooter.spawn.loadout.weapons[slot] = w;
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    shooter.live.slots.magazine_rounds[slot] = magazineRounds(w);
    world.agents = {shooter};

    std::optional<std::uint64_t> shell_id;
    std::optional<std::int64_t> spawn_ns;
    std::vector<ExplosionEvent> blasts;
    std::int64_t const limit = nanos(fuseOf(w).hard_fuse) / k_tick + 5;
    for (std::int64_t t = 0; t < limit && blasts.empty(); ++t) {
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        in.controls.aim_target = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};
        in.controls.fire_held = t == 0;
        in.intents.fire_pressed = t == 0;
        WorldInput input;
        input.agent_inputs = {in};
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        if (!shell_id.has_value()) {
            for (ProjectileState const& p : world.projectiles) {
                if (p.spawn.owner == k_shooter && p.spawn.weapon == w) {
                    shell_id = p.spawn.id;
                    spawn_ns = toNanos(p.spawn.spawn_timestamp);
                }
            }
        }
        for (ExplosionEvent const& e : events.explosions) blasts.push_back(e);
    }
    ASSERT_TRUE(shell_id.has_value()) << "the heavy must fire a mortar shell";
    ASSERT_EQ(blasts.size(), 1u) << "exactly one blast before the hard fuse runs out";
    EXPECT_EQ(blasts[0].projectile_id, *shell_id);
    std::int64_t const blast_age = toNanos(blasts[0].tick) - *spawn_ns;
    EXPECT_GE(blast_age, nanos(fuseOf(w).arm_delay)) << "no blast before the shell is armed";
    EXPECT_GE(blast_age, nanos(fuseOf(w).bounce_window))
        << "ground contacts inside the bounce window bounce the shell";
    EXPECT_LT(blast_age, nanos(fuseOf(w).hard_fuse)) << "the blast is a contact, not the hard fuse";
    EXPECT_LE(blasts[0].position.z, weapon::describe(weapon::projectile(w)).radius * 2)
        << "the blast is at the floor: the first ground contact past the bounce window";
}

TEST(ContactRuleTest, TheExTipImpalerXsSticksAndThePlainOneDoesNot) {
    EXPECT_TRUE(contactRule(freeRound(WeaponType::k_imploder_xs), at(0)).sticks);
    EXPECT_FALSE(contactRule(freeRound(WeaponType::k_impaler_xs), at(0)).sticks);
}

// --- DeathEvent attribution: a zero-amount event never wins ---

// A fatal direct hit and a later zero-amount hit (a shock throwable's slow contact on an empty
// energy pool, kept only for its forced flag drop) land on one victim in the same tick: the death
// is attributed from the fatal hit, the last one with amount > 0.
TEST(StepWorldDeathAttributionTest, AZeroAmountHitAfterTheFatalOneNeverWinsAttribution) {
    constexpr std::uint64_t k_victim = 2;
    constexpr std::uint64_t k_killer = 1;
    constexpr std::uint64_t k_shocker = 3;
    GameMap const map = flatFloor();
    Millimeters const mid = static_cast<Millimeters>(
        toMillimetersF64(suit::describe(suit::SuitType::k_light).height) / 2);
    Millimeters const radius =
        static_cast<Millimeters>(toMillimetersF64(suit::describe(suit::SuitType::k_light).radius));

    WorldState world;
    PlayerState victim = standingAgent(k_victim);
    victim.live.vitals.armor = 1;
    victim.live.vitals.energy = 0;
    PlayerState killer = standingAgent(k_killer);
    killer.live.body.position = Vec3Point<ExactLength>{-20'000 * mm, 0 * mm, 0 * mm};
    killer.live.body.prev_position = killer.live.body.position;
    PlayerState shocker = standingAgent(k_shocker);
    shocker.live.body.position = Vec3Point<ExactLength>{0 * mm, -20'000 * mm, 0 * mm};
    shocker.live.body.prev_position = shocker.live.body.position;
    world.agents = {killer, victim, shocker};

    ProjectileState fatal = freeRound(WeaponType::k_disc_launcher_s);
    fatal.spawn.owner = k_killer;
    fatal.spawn.id = 10;
    fatal.live.position = Vec3Point<ExactLength>{(radius + 500) * mm, 0 * mm, mid * mm};
    fatal.live.prev_position = fatal.live.position;
    fatal.live.velocity = Vec3<ExactSpeed>{-300'000 * mm / s, 0 * mm / s, 0 * mm / s};

    ProjectileState shock = freeRound(
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact, weapon::PayloadType::k_shock));
    shock.spawn.owner = k_shocker;
    shock.spawn.id = 20;
    shock.live.position = Vec3Point<ExactLength>{0 * mm, (radius + 5) * mm, mid * mm};
    shock.live.prev_position = shock.live.position;
    shock.live.velocity = Vec3<ExactSpeed>{0 * mm / s, -2'000 * mm / s, 0 * mm / s};
    world.projectiles = {fatal, shock};

    WorldInput input;
    input.agent_inputs = {PlayerInputState{}, PlayerInputState{}, PlayerInputState{}};
    WorldStepEvents events;
    WorldState const next = stepWorld(world, input, map, nullptr, &events);

    std::vector<DamageEvent> on_victim;
    for (DamageEvent const& d : events.damage) {
        if (d.target_agent == k_victim) on_victim.push_back(d);
    }
    ASSERT_FALSE(on_victim.empty()) << "setup: both rounds must hit the victim this tick";
    ASSERT_TRUE(std::ranges::any_of(on_victim, [](DamageEvent const& d) {
        return d.source_owner == k_killer && d.amount > 0;
    })) << "setup: the disc must deal real damage";
    ASSERT_EQ(on_victim.back().source_owner, k_shocker)
        << "setup: the shock hit must be the victim's last event this tick";
    ASSERT_EQ(on_victim.back().amount, 0) << "setup: the shock hit must remove nothing";

    EXPECT_EQ(agentById(next, k_victim), nullptr) << "the fatal hit kills the victim";
    ASSERT_EQ(events.deaths.size(), 1u);
    EXPECT_EQ(events.deaths.front().victim, k_victim);
    EXPECT_EQ(events.deaths.front().killer, k_killer);
    EXPECT_EQ(events.deaths.front().cause, DamageSource::k_projectile);
    EXPECT_EQ(events.deaths.front().weapon, WeaponType::k_disc_launcher_s);
}

}  // namespace unbound
