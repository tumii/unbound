// PLAN-weapon-behavior-everywhere: contactRule, the per-motion rules of stepProjectile, sticky
// attach in resolveProjectileCollisions, carryAttachedProjectiles and isProjectileExpired, each
// against its header contract. Every fuse boundary is read from the weapon's own weapon::Fuse row
// (or weapon::describe), never written as a literal.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapons.hpp"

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
    p.weapon = w;
    p.spawn_timestamp = at(0);
    return p;
}

// A round a short distance above the flat floor, falling onto it fast enough to touch it this tick.
ProjectileState fallingOntoFloor(WeaponType w) {
    ProjectileState p = freeRound(w);
    p.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 300 * mm};
    p.prev_position = p.position;
    p.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -60'000 * mm / s};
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
    a.agent_id = id;
    a.suit_type = SuitType::k_light;
    a.shield = 0;
    a.armor = 1'000'000;
    a.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    a.prev_position = a.position;
    return a;
}

// A round swept this tick from 3 m in front of the agent at the origin into its capsule's middle.
ProjectileState roundSweepingIntoAgent(WeaponType w) {
    Millimeters const mid = static_cast<Millimeters>(toMillimetersF64(LightSuit{}.heightMm()) / 2);
    ProjectileState p = freeRound(w);
    p.owner = 7;
    p.id = 99;
    p.prev_position = Vec3Point<ExactLength>{3000 * mm, 0 * mm, mid * mm};
    p.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, mid * mm};
    p.velocity = Vec3<ExactSpeed>{-300'000 * mm / s, 0 * mm / s, 0 * mm / s};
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
    for (WeaponType w : {WeaponType::k_grenade_sticky_explosive, WeaponType::k_impaler_ex_s}) {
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

    p.motion = ProjectileMotion::k_stuck;
    EXPECT_FALSE(contactRule(p, at(hard)).hard_fuse_due);
    p.motion = ProjectileMotion::k_attached;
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
    EXPECT_TRUE(next.should_despawn);
}

TEST(StepProjectileBehaviorTest, BouncyRoundInsideItsWindowReflectsAndStaysLive) {
    GameMap const map = flatFloor();
    ProjectileState const next =
        stepProjectile(fallingOntoFloor(WeaponType::k_grenade_launcher_s), map, at(0));
    EXPECT_FALSE(next.should_despawn);
    EXPECT_EQ(next.motion, ProjectileMotion::k_free);
    EXPECT_GT(next.velocity.z, 0 * mm / s);
}

TEST(StepProjectileBehaviorTest, BouncyRoundPastItsWindowDespawnsOnContact) {
    GameMap const map = flatFloor();
    WeaponType const w = WeaponType::k_grenade_launcher_s;
    TickPoint const now = at(nanos(fuseOf(w).bounce_window));
    ASSERT_FALSE(contactRule(freeRound(w), now).hard_fuse_due) << "isolate contact from hard fuse";

    ProjectileState high = freeRound(w);
    high.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    high.prev_position = high.position;
    EXPECT_FALSE(stepProjectile(high, map, now).should_despawn) << "no contact, no despawn";

    EXPECT_TRUE(stepProjectile(fallingOntoFloor(w), map, now).should_despawn);
}

TEST(StepProjectileBehaviorTest, StickyRoundSticksHoldsStillAndDespawnsOneFuseLater) {
    GameMap const map = flatFloor();
    WeaponType const w = WeaponType::k_impaler_ex_s;
    std::int64_t const fuse = nanos(fuseOf(w).fuse_after_impact);
    ASSERT_GT(fuse, 0);

    ProjectileState state = stepProjectile(fallingOntoFloor(w), map, at(0));
    ASSERT_EQ(state.motion, ProjectileMotion::k_stuck);
    EXPECT_FALSE(state.should_despawn);
    expectZeroVelocity(state.velocity);
    EXPECT_QUANTITY_EQ(fuseOf(w).fuse_after_impact, state.armed_remaining_ns);
    EXPECT_GE(state.position.z, 0 * mm) << "stuck on the floor, not under it";

    Vec3Point<ExactLength> const held = state.position;
    std::int64_t ticks = 0;
    std::int64_t const limit = fuse / k_tick + 5;
    while (!state.should_despawn && ticks < limit) {
        ++ticks;
        state = stepProjectile(state, map, at(ticks * k_tick));
        expectSamePosition(state.position, held);
        expectZeroVelocity(state.velocity);
    }
    ASSERT_TRUE(state.should_despawn);
    EXPECT_NEAR(static_cast<double>(ticks), static_cast<double>(fuse / k_tick), 1.0);
}

TEST(StepProjectileBehaviorTest, AttachedRoundKeepsItsAttachmentAndCountsDown) {
    GameMap const map = flatFloor();
    ProjectileState p = freeRound(WeaponType::k_impaler_ex_s);
    p.motion = ProjectileMotion::k_attached;
    p.attached_agent = 5;
    p.attach_offset = Vec3<ExactLength>{100 * mm, 0 * mm, 900 * mm};
    p.position = Vec3Point<ExactLength>{1100 * mm, 0 * mm, 900 * mm};
    p.prev_position = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 900 * mm};
    p.velocity = Vec3<ExactSpeed>{10'000 * mm / s, 0 * mm / s, 0 * mm / s};
    p.armed_remaining_ns = fuseOf(p.weapon).fuse_after_impact;

    ProjectileState const next = stepProjectile(p, map, at(k_tick));
    EXPECT_EQ(next.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(next.attached_agent, 5u);
    EXPECT_QUANTITY_EQ(p.attach_offset.x, next.attach_offset.x);
    EXPECT_QUANTITY_EQ(p.attach_offset.z, next.attach_offset.z);
    EXPECT_QUANTITY_EQ(p.velocity.x, next.velocity.x);
    expectSamePosition(next.position, p.position);
    expectSamePosition(next.prev_position, next.position);
    EXPECT_LT(next.armed_remaining_ns, p.armed_remaining_ns);
    EXPECT_FALSE(next.should_despawn);
}

// --- resolveProjectileCollisions ---

TEST(ResolveProjectileCollisionsBehaviorTest, ImpactRoundHitsAndDespawns) {
    std::vector<PlayerState> agents = {standingAgent(2)};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(WeaponType::k_disc_launcher_s)};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false, &attaches);

    EXPECT_TRUE(rounds[0].should_despawn);
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].target_agent, 2u);
    EXPECT_TRUE(attaches.empty());
}

TEST(ResolveProjectileCollisionsBehaviorTest, StickyRoundHitsThenAttachesToTheAgent) {
    PlayerState agent = standingAgent(2);
    agent.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};
    std::vector<PlayerState> agents = {agent};
    WeaponType const w = WeaponType::k_impaler_ex_s;
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(w)};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false, &attaches);

    ProjectileState const& p = rounds[0];
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].target_agent, 2u);
    EXPECT_FALSE(p.should_despawn);
    EXPECT_EQ(p.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(p.attached_agent, 2u);
    EXPECT_QUANTITY_EQ(p.position.x - agent.position.x, p.attach_offset.x);
    EXPECT_QUANTITY_EQ(p.position.y - agent.position.y, p.attach_offset.y);
    EXPECT_QUANTITY_EQ(p.position.z - agent.position.z, p.attach_offset.z);
    EXPECT_QUANTITY_EQ(agent.velocity.x, p.velocity.x);
    EXPECT_QUANTITY_EQ(agent.velocity.z, p.velocity.z);
    EXPECT_QUANTITY_EQ(fuseOf(w).fuse_after_impact, p.armed_remaining_ns);

    ASSERT_EQ(attaches.size(), 1u);
    EXPECT_EQ(attaches[0].owner, 7u);
    EXPECT_EQ(attaches[0].projectile_id, 99u);
    EXPECT_EQ(attaches[0].agent_id, 2u);
    EXPECT_QUANTITY_EQ(p.attach_offset.x, attaches[0].offset.x);
    EXPECT_QUANTITY_EQ(p.attach_offset.z, attaches[0].offset.z);

    // The attached round sits inside the capsule on the next call: no second hit, no second attach.
    damage.clear();
    attaches.clear();
    rounds[0].prev_position = rounds[0].position;
    resolveProjectileCollisions(&agents, at(k_tick), &rounds, &damage, false, &attaches);
    EXPECT_TRUE(damage.empty());
    EXPECT_TRUE(attaches.empty());
    EXPECT_EQ(rounds[0].motion, ProjectileMotion::k_attached);
}

TEST(ResolveProjectileCollisionsBehaviorTest, StuckRoundInsideACapsuleNeitherHitsNorDetonates) {
    std::vector<PlayerState> agents = {standingAgent(2)};
    ProjectileState stuck = roundSweepingIntoAgent(WeaponType::k_grenade_sticky_explosive);
    stuck.prev_position = stuck.position;
    stuck.velocity = Vec3<ExactSpeed>{};
    stuck.motion = ProjectileMotion::k_stuck;
    stuck.armed_remaining_ns = fuseOf(stuck.weapon).fuse_after_impact;
    std::vector<ProjectileState> rounds = {stuck};
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage);

    EXPECT_TRUE(damage.empty());
    EXPECT_FALSE(rounds[0].should_despawn);
    EXPECT_EQ(rounds[0].motion, ProjectileMotion::k_stuck);
}

TEST(ResolveProjectileCollisionsBehaviorTest, LooseStickyRoundWithARunningCountdownPassesThrough) {
    std::vector<PlayerState> agents = {standingAgent(2)};
    ProjectileState loose = roundSweepingIntoAgent(WeaponType::k_impaler_ex_s);
    loose.armed_remaining_ns = fuseOf(loose.weapon).fuse_after_impact;
    std::vector<ProjectileState> rounds = {loose};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false, &attaches);

    EXPECT_TRUE(damage.empty());
    EXPECT_TRUE(attaches.empty());
    EXPECT_EQ(rounds[0].motion, ProjectileMotion::k_free);
    EXPECT_FALSE(rounds[0].should_despawn);
}

TEST(ResolveProjectileCollisionsBehaviorTest, BulletCrossingAStuckExplosiveDespawnsBoth) {
    ProjectileState stuck = freeRound(WeaponType::k_grenade_sticky_explosive);
    ASSERT_TRUE(yieldPropertiesForWeapon(stuck.weapon).has_explosion);
    stuck.motion = ProjectileMotion::k_stuck;
    stuck.armed_remaining_ns = fuseOf(stuck.weapon).fuse_after_impact;
    stuck.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    stuck.prev_position = stuck.position;

    ProjectileState bullet = freeRound(WeaponType::k_chaingun_s);
    ASSERT_TRUE(isSmall(projectileBody(bullet)));
    bullet.owner = 3;
    bullet.prev_position = Vec3Point<ExactLength>{-2000 * mm, 0 * mm, 2000 * mm};
    bullet.position = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 2000 * mm};
    bullet.velocity = Vec3<ExactSpeed>{400'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {stuck, bullet};
    resolveProjectileCollisions(&agents, at(0), &rounds);
    EXPECT_TRUE(rounds[0].should_despawn);
    EXPECT_TRUE(rounds[1].should_despawn);
}

TEST(ResolveProjectileCollisionsBehaviorTest, LargeRoundCrossingAStuckRoundLeavesItUntouched) {
    ProjectileState stuck = freeRound(WeaponType::k_grenade_sticky_explosive);
    stuck.motion = ProjectileMotion::k_stuck;
    stuck.armed_remaining_ns = fuseOf(stuck.weapon).fuse_after_impact;
    stuck.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    stuck.prev_position = stuck.position;

    ProjectileState ball = freeRound(WeaponType::k_ball_launcher);
    ASSERT_FALSE(isSmall(projectileBody(ball)));
    ball.owner = 3;
    ball.prev_position = Vec3Point<ExactLength>{-500 * mm, 0 * mm, 2000 * mm};
    ball.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 2000 * mm};
    ball.velocity = Vec3<ExactSpeed>{60'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {stuck, ball};
    resolveProjectileCollisions(&agents, at(0), &rounds);
    expectSamePosition(rounds[0].position, stuck.position);
    expectZeroVelocity(rounds[0].velocity);
    EXPECT_EQ(rounds[0].motion, ProjectileMotion::k_stuck);
}

// --- carryAttachedProjectiles ---

namespace {

ProjectileState attachedTo(std::uint64_t agent_id) {
    ProjectileState p = freeRound(WeaponType::k_impaler_ex_s);
    p.motion = ProjectileMotion::k_attached;
    p.attached_agent = agent_id;
    p.attach_offset = Vec3<ExactLength>{150 * mm, -20 * mm, 900 * mm};
    p.position = Vec3Point<ExactLength>{150 * mm, -20 * mm, 900 * mm};
    p.prev_position = p.position;
    p.velocity = Vec3<ExactSpeed>{1000 * mm / s, 0 * mm / s, 0 * mm / s};
    p.armed_remaining_ns = fuseOf(p.weapon).fuse_after_impact / 2;
    return p;
}

PlayerState movedAgent(std::uint64_t id) {
    PlayerState a = standingAgent(id);
    a.armor = 100;
    a.position = Vec3Point<ExactLength>{3000 * mm, 400 * mm, 1200 * mm};
    a.velocity = Vec3<ExactSpeed>{5000 * mm / s, -700 * mm / s, 300 * mm / s};
    return a;
}

void expectDetachedInPlace(ProjectileState const& before, ProjectileState const& after) {
    EXPECT_EQ(after.motion, ProjectileMotion::k_free);
    EXPECT_EQ(after.attached_agent, 0u);
    EXPECT_QUANTITY_EQ(0 * mm, after.attach_offset.x);
    EXPECT_QUANTITY_EQ(0 * mm, after.attach_offset.y);
    EXPECT_QUANTITY_EQ(0 * mm, after.attach_offset.z);
    expectSamePosition(after.position, before.position);
    expectSamePosition(after.prev_position, before.prev_position);
    EXPECT_QUANTITY_EQ(before.velocity.x, after.velocity.x);
    EXPECT_QUANTITY_EQ(before.velocity.z, after.velocity.z);
    EXPECT_QUANTITY_EQ(before.armed_remaining_ns, after.armed_remaining_ns);
}

}  // namespace

TEST(CarryAttachedProjectilesTest, AttachedRoundFollowsItsAgent) {
    PlayerState const agent = movedAgent(4);
    ProjectileState const before = attachedTo(4);
    std::vector<ProjectileState> rounds = {before};
    carryAttachedProjectiles({agent}, &rounds);

    ProjectileState const& p = rounds[0];
    EXPECT_EQ(p.motion, ProjectileMotion::k_attached);
    expectSamePosition(p.prev_position, before.position);
    expectSamePosition(p.position, agent.position + before.attach_offset);
    EXPECT_QUANTITY_EQ(agent.velocity.x, p.velocity.x);
    EXPECT_QUANTITY_EQ(agent.velocity.y, p.velocity.y);
    EXPECT_QUANTITY_EQ(agent.velocity.z, p.velocity.z);
    EXPECT_QUANTITY_EQ(before.armed_remaining_ns, p.armed_remaining_ns);
}

TEST(CarryAttachedProjectilesTest, MissingAgentDetachesInPlaceKeepingTheCountdown) {
    ProjectileState const before = attachedTo(4);
    std::vector<ProjectileState> rounds = {before};
    carryAttachedProjectiles({movedAgent(5)}, &rounds);
    expectDetachedInPlace(before, rounds[0]);
}

TEST(CarryAttachedProjectilesTest, DeadAgentDetachesTheRound) {
    PlayerState agent = movedAgent(4);
    agent.armor = 0;
    ProjectileState const before = attachedTo(4);
    std::vector<ProjectileState> rounds = {before};
    carryAttachedProjectiles({agent}, &rounds);
    expectDetachedInPlace(before, rounds[0]);
}

TEST(CarryAttachedProjectilesTest, SpawnHeldAgentDetachesTheRound) {
    PlayerState agent = movedAgent(4);
    agent.spawn_hold_remaining_ns = 100'000'000 * ns;
    ProjectileState const before = attachedTo(4);
    std::vector<ProjectileState> rounds = {before};
    carryAttachedProjectiles({agent}, &rounds);
    expectDetachedInPlace(before, rounds[0]);
}

TEST(CarryAttachedProjectilesTest, NonAttachedRoundsAreUntouched) {
    ProjectileState flying = freeRound(WeaponType::k_disc_launcher_s);
    flying.position = Vec3Point<ExactLength>{10 * mm, 20 * mm, 30 * mm};
    flying.prev_position = Vec3Point<ExactLength>{5 * mm, 20 * mm, 30 * mm};
    flying.velocity = Vec3<ExactSpeed>{500 * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState stuck = attachedTo(4);
    stuck.motion = ProjectileMotion::k_stuck;
    stuck.attached_agent = 0;
    stuck.attach_offset = Vec3<ExactLength>{};
    stuck.velocity = Vec3<ExactSpeed>{};

    std::vector<ProjectileState> rounds = {flying, stuck};
    carryAttachedProjectiles({movedAgent(4)}, &rounds);
    expectSamePosition(rounds[0].position, flying.position);
    expectSamePosition(rounds[0].prev_position, flying.prev_position);
    EXPECT_QUANTITY_EQ(flying.velocity.x, rounds[0].velocity.x);
    EXPECT_EQ(rounds[0].motion, ProjectileMotion::k_free);
    expectSamePosition(rounds[1].position, stuck.position);
    EXPECT_EQ(rounds[1].motion, ProjectileMotion::k_stuck);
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
    stuck.motion = ProjectileMotion::k_stuck;
    EXPECT_FALSE(isProjectileExpired(stuck, past));

    ProjectileState attached = freeRound(w);
    attached.motion = ProjectileMotion::k_attached;
    EXPECT_FALSE(isProjectileExpired(attached, past));

    ProjectileState armed = freeRound(w);
    armed.armed_remaining_ns = 1 * ns;
    EXPECT_FALSE(isProjectileExpired(armed, past));
}

TEST(IsProjectileExpiredTest, InfiniteLifetimeNeverExpires) {
    WeaponType const w = WeaponType::k_mine_explosive;
    ASSERT_EQ(weapon::describe(w).lifetime, weapon::k_infinite_lifetime);
    EXPECT_FALSE(isProjectileExpired(freeRound(w), at(1'000'000'000'000LL)));
}

// --- stepWorld smoke: an ex-tip impaler fired at a standing agent ---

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
    shooter.armor = 1000;
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    shooter.weapons[slot] = WeaponType::k_impaler_ex_s;
    shooter.current_slot = static_cast<std::uint8_t>(slot);
    shooter.magazine_rounds[slot] = magazineRounds(WeaponType::k_impaler_ex_s);
    PlayerState target = standingAgent(k_target);
    target.armor = 1'000'000;
    target.position = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 0 * mm};
    target.prev_position = target.position;
    world.agents = {shooter, target};
    return world;
}

PlayerInputState fireAtTarget(PlayerState const& target, bool fire, Millimeters aim_height) {
    PlayerInputState in;
    in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    in.aim_target = target.position + Vec3<ExactLength>{0 * mm, 0 * mm, aim_height * mm};
    in.fire_held = fire;
    in.fire_pressed = fire;
    return in;
}

PlayerState const* agentById(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.agent_id == id) return &a;
    }
    return nullptr;
}

ProjectileState const* roundById(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.id == id) return &p;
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

// Fires one ex-tip round at the target and steps until it attaches. Returns the attach event.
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

TEST(ImpalerExSmokeTest, RoundRidesTheWalkingTargetAndExplodesOnceAFuseLaterAtItsPosition) {
    GameMap const map = smokeMap();
    WorldState world = impalerDuel();
    bool hit = false;
    std::optional<AttachEvent> const attach = fireUntilAttached(&world, map, &hit);
    ASSERT_TRUE(attach.has_value()) << "the ex-tip round must attach to the target";
    EXPECT_TRUE(hit) << "the attach follows a direct hit";
    EXPECT_EQ(attach->agent_id, k_target);
    EXPECT_EQ(attach->owner, k_shooter);
    TickPoint const attach_tick = attach->tick;
    std::int64_t const fuse_ticks =
        nanos(fuseOf(WeaponType::k_impaler_ex_s).fuse_after_impact) / k_tick;

    double const start_x =
        static_cast<double>(toMillimeters(agentById(world, k_target)->position.x));
    std::vector<ExplosionEvent> explosions;
    std::int64_t explosion_ticks_after_attach = -1;
    Vec3Point<ExactLength> target_at_explosion{};
    double max_tracking_error_mm = 0.0;
    double max_step_mm = 0.0;
    for (std::int64_t t = 1; t <= fuse_ticks + 5; ++t) {
        PlayerInputState walk;
        walk.move_right = true;
        WorldInput input;
        input.agent_inputs = {PlayerInputState{}, walk};
        WorldStepEvents events;
        Vec3Point<ExactLength> const target_before = agentById(world, k_target)->position;
        world = stepWorld(world, input, map, nullptr, &events);
        PlayerState const* target = agentById(world, k_target);
        ASSERT_NE(target, nullptr);
        max_step_mm = std::max(max_step_mm, distanceMm(target->position, target_before));
        if (ProjectileState const* p = roundById(world, attach->projectile_id)) {
            EXPECT_EQ(p->motion, ProjectileMotion::k_attached) << "tick " << t;
            double const expected = distanceMm(p->position, target->position + attach->offset);
            max_tracking_error_mm = std::max(max_tracking_error_mm, expected);
        }
        for (ExplosionEvent const& e : events.explosions) {
            explosions.push_back(e);
            explosion_ticks_after_attach = (toNanos(e.tick) - toNanos(attach_tick)) / k_tick;
            target_at_explosion = target->position;
        }
    }

    double const walked =
        static_cast<double>(toMillimeters(agentById(world, k_target)->position.x)) - start_x;
    EXPECT_GT(walked, 500.0) << "test setup: the target must actually walk";
    // stepWorld does not document whether the carry runs before or after the agents move, so the
    // round may lag its agent by at most one tick of the agent's own travel.
    EXPECT_LE(max_tracking_error_mm, max_step_mm + 1.0);

    ASSERT_EQ(explosions.size(), 1u);
    EXPECT_EQ(explosions[0].projectile_id, attach->projectile_id);
    EXPECT_NEAR(static_cast<double>(explosion_ticks_after_attach), static_cast<double>(fuse_ticks),
                1.0);
    double const offset_mm = distanceMm(target_at_explosion + attach->offset, target_at_explosion);
    EXPECT_LE(distanceMm(explosions[0].position, target_at_explosion),
              offset_mm + max_step_mm + 1.0)
        << "the blast is where the target is, not where the round first hit";
}

TEST(ImpalerExSmokeTest, RoundFallsFreeWhenItsTargetDiesAndStillExplodesOneFuseAfterAttaching) {
    GameMap const map = smokeMap();
    WorldState world = impalerDuel();
    bool hit = false;
    // Aimed low so the loose round has a short fall to the floor inside its fuse.
    std::optional<AttachEvent> const attach = fireUntilAttached(&world, map, &hit, 400);
    ASSERT_TRUE(attach.has_value());
    std::uint64_t const round_id = attach->projectile_id;
    std::int64_t const fuse_ticks =
        nanos(fuseOf(WeaponType::k_impaler_ex_s).fuse_after_impact) / k_tick;

    for (PlayerState& a : world.agents) {
        if (a.agent_id == k_target) {
            a.armor = 0;  // killed while the round rides on it
            a.shield = 0;
        }
    }

    bool target_pruned = false;
    bool pruned_last_tick = false;
    bool saw_free = false;
    bool reached_stuck = false;
    std::optional<std::int64_t> last_free_z;
    std::optional<std::int64_t> explosion_ticks_after_attach;
    for (std::int64_t t = 1; t <= fuse_ticks + 5 && !explosion_ticks_after_attach; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        for (ExplosionEvent const& e : events.explosions) {
            if (e.projectile_id == round_id) {
                explosion_ticks_after_attach = (toNanos(e.tick) - toNanos(attach->tick)) / k_tick;
            }
        }
        bool const pruned_now = agentById(world, k_target) == nullptr;
        target_pruned = target_pruned || pruned_now;
        ProjectileState const* p = roundById(world, round_id);
        if (p == nullptr) continue;
        if (pruned_last_tick) {
            EXPECT_NE(p->motion, ProjectileMotion::k_attached) << "tick " << t;
        }
        pruned_last_tick = pruned_now;
        if (p->motion == ProjectileMotion::k_free) {
            EXPECT_FALSE(reached_stuck) << "tick " << t;
            saw_free = true;
            if (last_free_z) {
                EXPECT_LT(toMillimeters(p->position.z), *last_free_z) << "tick " << t;
            }
            last_free_z = toMillimeters(p->position.z);
        } else if (p->motion == ProjectileMotion::k_stuck) {
            reached_stuck = true;
            EXPECT_GE(p->position.z, 0 * mm) << "tick " << t;
        }
    }

    ASSERT_TRUE(target_pruned) << "test setup: the dead target must be pruned";
    EXPECT_TRUE(saw_free) << "the round must come loose once its agent is gone";
    EXPECT_TRUE(reached_stuck) << "the loose round must fall and stick to the floor";
    ASSERT_TRUE(explosion_ticks_after_attach.has_value());
    EXPECT_NEAR(static_cast<double>(*explosion_ticks_after_attach), static_cast<double>(fuse_ticks),
                1.0);
}

}  // namespace unbound
