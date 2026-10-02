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

#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"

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
    a.suit_type = suit::SuitType::k_light;
    a.vitals.shield = 0;
    a.vitals.armor = 1'000'000;
    a.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    a.body.prev_position = a.body.position;
    return a;
}

// A round swept this tick from 3 m in front of the agent at the origin into its capsule's middle.
ProjectileState roundSweepingIntoAgent(WeaponType w) {
    Millimeters const mid = static_cast<Millimeters>(
        toMillimetersF64(suit::describe(suit::SuitType::k_light).height) / 2);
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
    agent.body.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};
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
    EXPECT_QUANTITY_EQ(p.position.x - agent.body.position.x, p.attach_offset.x);
    EXPECT_QUANTITY_EQ(p.position.y - agent.body.position.y, p.attach_offset.y);
    EXPECT_QUANTITY_EQ(p.position.z - agent.body.position.z, p.attach_offset.z);
    // The ex-tip impaler carries a hit_impulse, so the agent IS pushed before the round attaches;
    // the attached round must take that post-push velocity, not the pre-hit one.
    ASSERT_GT(weapon::describe(w).firing.hit_impulse, 0.0 * kg * m / s)
        << "setup: the round must push, or the post-push check below is vacuous";
    Vec3<MomentumF64> const j = projectileHitImpulse(
        roundSweepingIntoAgent(w),
        Vec3<Speed>{roundSweepingIntoAgent(w).velocity} - Vec3<Speed>{agent.body.velocity});
    Speed const expected_vx =
        Speed{agent.body.velocity.x} + Speed{j.x / suit::describe(agent.suit_type).mass};
    EXPECT_QUANTITY_NEAR(expected_vx, Speed{agents[0].body.velocity.x}, 1.0 * mm / s);
    EXPECT_NE(agents[0].body.velocity.x, agent.body.velocity.x);
    EXPECT_QUANTITY_EQ(agents[0].body.velocity.x, p.velocity.x);
    EXPECT_QUANTITY_EQ(agents[0].body.velocity.z, p.velocity.z);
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
    a.vitals.armor = 100;
    a.body.position = Vec3Point<ExactLength>{3000 * mm, 400 * mm, 1200 * mm};
    a.body.velocity = Vec3<ExactSpeed>{5000 * mm / s, -700 * mm / s, 300 * mm / s};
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
    expectSamePosition(p.position, agent.body.position + before.attach_offset);
    EXPECT_QUANTITY_EQ(agent.body.velocity.x, p.velocity.x);
    EXPECT_QUANTITY_EQ(agent.body.velocity.y, p.velocity.y);
    EXPECT_QUANTITY_EQ(agent.body.velocity.z, p.velocity.z);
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
    agent.vitals.armor = 0;
    ProjectileState const before = attachedTo(4);
    std::vector<ProjectileState> rounds = {before};
    carryAttachedProjectiles({agent}, &rounds);
    expectDetachedInPlace(before, rounds[0]);
}

TEST(CarryAttachedProjectilesTest, SpawnHeldAgentDetachesTheRound) {
    PlayerState agent = movedAgent(4);
    agent.vitals.spawn_hold_remaining_ns = 100'000'000 * ns;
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
    shooter.vitals.armor = 1000;
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    shooter.loadout.weapons[slot] = WeaponType::k_impaler_ex_s;
    shooter.slots.current = static_cast<std::uint8_t>(slot);
    shooter.slots.magazine_rounds[slot] = magazineRounds(WeaponType::k_impaler_ex_s);
    PlayerState target = standingAgent(k_target);
    target.vitals.armor = 1'000'000;
    target.body.position = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 0 * mm};
    target.body.prev_position = target.body.position;
    world.agents = {shooter, target};
    return world;
}

PlayerInputState fireAtTarget(PlayerState const& target, bool fire, Millimeters aim_height) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    in.controls.aim_target =
        target.body.position + Vec3<ExactLength>{0 * mm, 0 * mm, aim_height * mm};
    in.controls.fire_held = fire;
    in.intents.fire_pressed = fire;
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
        static_cast<double>(toMillimeters(agentById(world, k_target)->body.position.x));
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
        Vec3Point<ExactLength> const target_before = agentById(world, k_target)->body.position;
        world = stepWorld(world, input, map, nullptr, &events);
        PlayerState const* target = agentById(world, k_target);
        ASSERT_NE(target, nullptr);
        max_step_mm = std::max(max_step_mm, distanceMm(target->body.position, target_before));
        for (ExplosionEvent const& e : events.explosions) {
            explosions.push_back(e);
            explosion_ticks_after_attach = (toNanos(e.tick) - toNanos(attach_tick)) / k_tick;
            target_at_explosion = target->body.position;
        }
        ProjectileState const* p = roundById(world, attach->projectile_id);
        if (p == nullptr || p->should_despawn) continue;
        // The carry runs after every agent's step: the round sits exactly at the target's
        // post-step position plus its offset, with the target's velocity.
        EXPECT_EQ(p->motion, ProjectileMotion::k_attached) << "tick " << t;
        expectSamePosition(p->position, target->body.position + attach->offset);
        EXPECT_QUANTITY_EQ(target->body.velocity.x, p->velocity.x) << "tick " << t;
    }

    double const walked =
        static_cast<double>(toMillimeters(agentById(world, k_target)->body.position.x)) - start_x;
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

// The plan's kill path: the target, on 1 armor, is killed by a second shot while the first round
// rides on it. stepWorld: killed in T by a projectile -> carried in T, pruned at the end of T;
// in T+1 held and then detached at T's position; flies from T+2.
TEST(ImpalerExSmokeTest, RoundFallsFreeWhenItsTargetDiesAndStillExplodesOneFuseAfterAttaching) {
    GameMap const map = smokeMap();
    WorldState world = impalerDuel();
    bool hit = false;
    // Aimed low so the loose round has a short fall to the floor inside its fuse.
    std::optional<AttachEvent> const attach = fireUntilAttached(&world, map, &hit, 300);
    ASSERT_TRUE(attach.has_value());
    std::uint64_t const round_id = attach->projectile_id;
    std::int64_t const fuse_ticks =
        nanos(fuseOf(WeaponType::k_impaler_ex_s).fuse_after_impact) / k_tick;

    for (PlayerState& a : world.agents) {
        if (a.agent_id == k_target) {
            a.vitals.armor = 1;
            a.vitals.shield = 0;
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
                EXPECT_EQ(p->motion, ProjectileMotion::k_attached) << "carried in the kill tick";
                position_at_kill = p->position;
            }
        }
        if (p == nullptr || p->should_despawn || !kill_tick || t == *kill_tick) continue;
        if (t == *kill_tick + 1) {
            EXPECT_EQ(p->motion, ProjectileMotion::k_free) << "detached in the tick after the kill";
            expectSamePosition(p->position, *position_at_kill);
            last_free_z = toMillimeters(p->position.z);
            continue;
        }
        if (p->motion == ProjectileMotion::k_free) {
            EXPECT_FALSE(reached_stuck) << "tick " << t;
            ASSERT_TRUE(last_free_z.has_value());
            EXPECT_LT(toMillimeters(p->position.z), *last_free_z) << "tick " << t;
            last_free_z = toMillimeters(p->position.z);
        } else {
            EXPECT_EQ(p->motion, ProjectileMotion::k_stuck) << "tick " << t;
            reached_stuck = true;
            EXPECT_GE(p->position.z, 0 * mm) << "tick " << t;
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
    shooter.body.position = Vec3Point<ExactLength>{-6000 * mm, 0 * mm, 0 * mm};
    shooter.body.prev_position = shooter.body.position;
    PlayerState target = standingAgent(k_target);
    target.body.position = Vec3Point<ExactLength>{7400 * mm, 0 * mm, 0 * mm};
    target.body.prev_position = target.body.position;
    world.agents = {shooter, target};

    ProjectileState round = freeRound(w);
    round.owner = k_shooter;
    round.id = 555;
    round.spawn_timestamp = world.tick;
    round.position = Vec3Point<ExactLength>{6600 * mm, 0 * mm, mid * mm};
    round.prev_position = round.position;
    round.velocity = Vec3<ExactSpeed>{250'000 * mm / s, 0 * mm / s, 0 * mm / s};  // 2.5 m/tick
    world.projectiles = {round};

    WorldStepEvents events;
    world = stepWorld(world, WorldInput{}, map, nullptr, &events);

    std::size_t hits = 0;
    for (DamageEvent const& d : events.damage) {
        if (d.target_agent != k_target || d.source != DamageSource::k_projectile) continue;
        ++hits;
        // stepProjectile zeroed the stored velocity when it stuck; the hit uses the segment
        // velocity instead: along +x, no faster than the launch (the segment ends at the wall).
        EXPECT_GT(d.velocity.x, 0 * mm / s) << static_cast<int>(w);
        EXPECT_LE(d.velocity.x, round.velocity.x) << static_cast<int>(w);
        EXPECT_LT(std::abs(d.velocity.z.numerical_value_in(mm / s)),
                  d.velocity.x.numerical_value_in(mm / s) / 10)
            << static_cast<int>(w);
    }
    EXPECT_EQ(hits, 1u) << static_cast<int>(w);
    PlayerState const* hurt = agentById(world, k_target);
    ASSERT_NE(hurt, nullptr);
    ASSERT_TRUE(hurt->vitals.last_damage.has_value());
    // Hurt direction points back where the round flew in from (-x, a half turn), which needs a
    // non-zero impact velocity.
    EXPECT_NEAR(static_cast<double>(hurt->vitals.last_damage_yaw), 32768.0, 200.0)
        << static_cast<int>(w);
    ASSERT_EQ(events.attaches.size(), 1u) << static_cast<int>(w);
    EXPECT_EQ(events.attaches[0].agent_id, k_target);
    ProjectileState const* p = roundById(world, 555);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->motion, ProjectileMotion::k_attached);
    EXPECT_EQ(p->attached_agent, k_target);
}

}  // namespace

// Regression for the frozen pair: several rounds attached at the same point come loose together
// when their carrier is killed by a projectile; each falls (never rises), sticks on the floor and
// explodes one fuse after its attach.
TEST(ImpalerExSmokeTest, StackedRoundsAllFallStickAndExplodeWhenTheirCarrierDies) {
    GameMap const map = smokeMap();
    WeaponType const w = WeaponType::k_impaler_ex_s;
    std::int64_t const fuse_ticks = nanos(fuseOf(w).fuse_after_impact) / k_tick;
    Millimeters const mid = static_cast<Millimeters>(
        toMillimetersF64(suit::describe(suit::SuitType::k_light).height) / 2);

    WorldState world;
    world.tick = at(100 * k_tick);
    PlayerState shooter = standingAgent(k_shooter);
    shooter.body.position = Vec3Point<ExactLength>{-10'000 * mm, 0 * mm, 0 * mm};
    shooter.body.prev_position = shooter.body.position;
    PlayerState carrier = standingAgent(k_target);
    carrier.vitals.armor = 1;
    carrier.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    carrier.body.prev_position = carrier.body.position;
    world.agents = {shooter, carrier};

    Vec3<ExactLength> const offset{-200 * mm, 0 * mm, 350 * mm};
    std::vector<std::uint64_t> const stacked = {11, 12, 13};
    for (std::uint64_t id : stacked) {
        ProjectileState p = freeRound(w);
        p.id = id;
        p.owner = k_shooter;
        p.spawn_timestamp = at(90 * k_tick);
        p.motion = ProjectileMotion::k_attached;
        p.attached_agent = k_target;
        p.attach_offset = offset;
        p.position = carrier.body.position + offset;
        p.prev_position = p.position;
        p.armed_remaining_ns = fuseOf(w).fuse_after_impact;
        world.projectiles.push_back(p);
    }
    // The killing shot: a ball swept into the carrier's upper body, clear of the stacked rounds.
    ProjectileState ball = freeRound(WeaponType::k_ball_launcher);
    ball.id = 99;
    ball.owner = k_shooter;
    ball.spawn_timestamp = at(90 * k_tick);
    ball.prev_position = Vec3Point<ExactLength>{2500 * mm, 0 * mm, (mid + 400) * mm};
    ball.position = ball.prev_position;
    ball.velocity = Vec3<ExactSpeed>{-100'000 * mm / s, 0 * mm / s, 0 * mm / s};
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
            if (p == nullptr || p->motion == ProjectileMotion::k_attached) continue;
            std::int64_t const z = toMillimeters(p->position.z);
            if (last_z[i]) EXPECT_LE(z, *last_z[i]) << "round " << i << " rose at tick " << t;
            if (p->motion == ProjectileMotion::k_free && last_z[i] && !p->should_despawn) {
                EXPECT_LT(z, *last_z[i]) << "round " << i << " hangs at tick " << t;
            }
            if (p->motion == ProjectileMotion::k_stuck) stuck[i] = true;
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
    expectCrossingRoundAttaches(WeaponType::k_impaler_ex_s);
}

TEST(StickyCrossingTest, StickyGrenadeCrossingAnAgentIntoAWallAttachesToTheAgent) {
    expectCrossingRoundAttaches(WeaponType::k_grenade_sticky_explosive);
}

// --- review round 1 additions ---

TEST(ContactRuleTest, LooseRoundWithARunningCountdownIsNeverHardFuseDue) {
    WeaponType const w = WeaponType::k_grenade_sticky_explosive;
    std::int64_t const hard = nanos(fuseOf(w).hard_fuse);
    ProjectileState loose = freeRound(w);
    loose.armed_remaining_ns = 1 * ns;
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
    agent.team_id = 1;
    PlayerState firer = standingAgent(7);
    firer.team_id = 1;
    firer.body.position = Vec3Point<ExactLength>{-20'000 * mm, 0 * mm, 0 * mm};
    firer.body.prev_position = firer.body.position;
    std::vector<PlayerState> agents = {agent, firer};
    ProjectileState round = roundSweepingIntoAgent(WeaponType::k_impaler_ex_s);
    round.owner_team = 1;
    std::vector<ProjectileState> rounds = {round};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, false, &attaches);

    EXPECT_EQ(agents[0].vitals.armor, agent.vitals.armor) << "friendly fire off: no damage";
    EXPECT_TRUE(damage.empty());
    EXPECT_EQ(rounds[0].motion, ProjectileMotion::k_attached);
    EXPECT_EQ(rounds[0].attached_agent, 2u);
    EXPECT_EQ(attaches.size(), 1u);
}

TEST(ExplosionNonFreeRoundsTest, BlastPushesOnlyFreeRounds) {
    Explosion blast;
    blast.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    blast.source_weapon = WeaponType::k_disc_launcher_s;

    ProjectileState free_round = freeRound(WeaponType::k_ball_launcher);
    free_round.position = Vec3Point<ExactLength>{500 * mm, 0 * mm, 500 * mm};
    ProjectileState stuck = freeRound(WeaponType::k_grenade_sticky_explosive);
    stuck.motion = ProjectileMotion::k_stuck;
    stuck.position = Vec3Point<ExactLength>{-500 * mm, 0 * mm, 500 * mm};
    ProjectileState attached = attachedTo(4);
    attached.position = Vec3Point<ExactLength>{0 * mm, 500 * mm, 500 * mm};
    std::vector<ProjectileState> rounds = {free_round, stuck, attached};
    std::vector<PlayerState> agents;

    applyExplosionForce(blast, 1'000'000.0 * kg * mm / s, 100.0, 3, 0, &agents, &rounds);

    EXPECT_GT(rounds[0].velocity.x, 0 * mm / s) << "test setup: the blast reaches the free round";
    expectZeroVelocity(rounds[1].velocity);
    EXPECT_QUANTITY_EQ(attached.velocity.x, rounds[2].velocity.x);
    EXPECT_QUANTITY_EQ(attached.velocity.y, rounds[2].velocity.y);
    EXPECT_QUANTITY_EQ(attached.velocity.z, rounds[2].velocity.z);
}

TEST(ExplosionNonFreeRoundsTest, BlastDoesNotPushALooseRoundWithARunningCountdown) {
    Explosion blast;
    blast.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    blast.source_weapon = WeaponType::k_disc_launcher_s;
    ProjectileState loose = freeRound(WeaponType::k_impaler_ex_s);
    loose.armed_remaining_ns = fuseOf(loose.weapon).fuse_after_impact;
    loose.position = Vec3Point<ExactLength>{500 * mm, 0 * mm, 500 * mm};
    loose.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -300 * mm / s};
    ProjectileState control = freeRound(WeaponType::k_impaler_ex_s);
    control.position = loose.position;
    control.velocity = loose.velocity;
    std::vector<ProjectileState> rounds = {loose, control};
    std::vector<PlayerState> agents;

    applyExplosionForce(blast, 1'000'000.0 * kg * mm / s, 100.0, 3, 0, &agents, &rounds);

    EXPECT_GT(rounds[1].velocity.x, 0 * mm / s) << "test setup: the blast reaches an unarmed round";
    EXPECT_QUANTITY_EQ(loose.velocity.x, rounds[0].velocity.x);
    EXPECT_QUANTITY_EQ(loose.velocity.y, rounds[0].velocity.y);
    EXPECT_QUANTITY_EQ(loose.velocity.z, rounds[0].velocity.z);
}

// --- PLAN-flag-as-projectile: the k_landing flag round (k_flag_throw) ---

namespace {

std::int64_t flagRoundRadiusMm() {
    return std::llround(
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm));
}

ProjectileState flagRound() {
    ProjectileState p = freeRound(WeaponType::k_flag_throw);
    p.id = flagProjectileId(0, 1);
    return p;
}

ProjectileState bulletCrossing(Vec3Point<ExactLength> const& through) {
    ProjectileState bullet = freeRound(WeaponType::k_chaingun_s);
    bullet.id = 5;
    bullet.owner = 3;
    bullet.prev_position = through;
    bullet.prev_position.x -= 2000 * mm;
    bullet.position = through;
    bullet.position.x += 2000 * mm;
    bullet.velocity = Vec3<ExactSpeed>{400'000 * mm / s, 0 * mm / s, 0 * mm / s};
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
    p.velocity.x = 2000 * mm / s;

    std::int64_t now = 0;
    for (int tick = 0; tick < 50 && p.motion == ProjectileMotion::k_free; ++tick) {
        now += k_tick;
        p = stepProjectile(p, map, at(now));
        ASSERT_FALSE(p.should_despawn) << "tick " << tick;
    }
    ASSERT_EQ(p.motion, ProjectileMotion::k_stuck);
    expectZeroVelocity(p.velocity);
    EXPECT_NEAR(toMillimeters(p.position.z), flagRoundRadiusMm(), 1.0) << "resting on the floor";
    Vec3Point<ExactLength> const rest = p.position;
    for (int tick = 0; tick < 200; ++tick) {
        now += k_tick;
        p = stepProjectile(p, map, at(now));
        ASSERT_FALSE(p.should_despawn) << "tick " << tick;
        ASSERT_EQ(p.motion, ProjectileMotion::k_stuck) << "tick " << tick;
        expectSamePosition(p.position, rest);
    }
}

// verticalSideCavern: a solid wall whose face is at x = +7800 mm (8000 minus its half-width).
TEST(StepProjectileBehaviorTest, FlagRoundHittingAWallLosesItsIntoWallSpeedThenLandsAtItsFoot) {
    GameMap const map = verticalSideCavern();
    constexpr std::int64_t k_wall_face_mm = 7800;
    ProjectileState p = flagRound();
    p.position = Vec3Point<ExactLength>{7000 * mm, 0 * mm, 2000 * mm};
    p.prev_position = p.position;
    p.velocity = Vec3<ExactSpeed>{20'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::int64_t now = 0;
    bool hit_wall = false;
    for (int tick = 0; tick < 500 && p.motion == ProjectileMotion::k_free; ++tick) {
        now += k_tick;
        p = stepProjectile(p, map, at(now));
        ASSERT_FALSE(p.should_despawn) << "tick " << tick;
        ASSERT_LE(toMillimeters(p.position.x) + flagRoundRadiusMm(), k_wall_face_mm + 1)
            << "inside the wall, tick " << tick;
        if (!hit_wall && p.velocity.x <= 0 * mm / s) {
            hit_wall = true;
            EXPECT_EQ(p.motion, ProjectileMotion::k_free) << "a wall contact never lands it";
            EXPECT_GT(toMillimeters(p.position.z), 1000) << "still well above the floor";
            EXPECT_QUANTITY_NEAR(0.0 * mm / s, Speed{p.velocity.x}, 1.0 * mm / s)
                << "restitution 0: the into-wall component is removed, not reflected";
        }
    }
    ASSERT_TRUE(hit_wall) << "setup: the round never reached the wall";
    ASSERT_EQ(p.motion, ProjectileMotion::k_stuck) << "it slid down and landed on the floor";
    EXPECT_NEAR(toMillimeters(p.position.z), flagRoundRadiusMm(), 1.0);
    EXPECT_FALSE(p.should_despawn);
}

TEST(ResolveProjectileCollisionsBehaviorTest, FlagRoundPassesThroughAnAgentWithoutAHit) {
    ProjectileState p = roundSweepingIntoAgent(WeaponType::k_flag_throw);
    p.id = flagProjectileId(0, 1);
    std::vector<PlayerState> agents = {standingAgent(2)};
    auto const armor_before = agents[0].vitals.armor;
    std::vector<ProjectileState> rounds = {p};
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;

    resolveProjectileCollisions(&agents, at(0), &rounds, &damage, true, &attaches);

    EXPECT_TRUE(damage.empty());
    EXPECT_TRUE(attaches.empty());
    EXPECT_EQ(agents[0].vitals.armor, armor_before);
    ASSERT_EQ(rounds.size(), 1u);
    EXPECT_FALSE(rounds[0].should_despawn);
    EXPECT_EQ(rounds[0].motion, ProjectileMotion::k_free);
    expectSamePosition(rounds[0].position, p.position);
    EXPECT_QUANTITY_EQ(p.velocity.x, rounds[0].velocity.x);
    EXPECT_QUANTITY_EQ(p.velocity.z, rounds[0].velocity.z);
}

TEST(ResolveProjectileCollisionsBehaviorTest, BulletCrossingAFreeFlagRoundPushesIt) {
    ProjectileState flag = flagRound();
    flag.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    flag.prev_position = flag.position;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {flag, bulletCrossing(flag.position)};

    resolveProjectileCollisions(&agents, at(0), &rounds);

    EXPECT_GT(rounds[0].velocity.x, 0 * mm / s) << "the flag round is pushed along the bullet";
    EXPECT_FALSE(rounds[0].should_despawn);
    EXPECT_EQ(rounds[0].motion, ProjectileMotion::k_free);
}

// AC4: a blast pushes a free flag round by applyExplosionForce's documented linear falloff (at the
// nearest point of its hit volume, PLAN-flag-blast-push) over
// the k_flag body mass, scaled by k_flag_impulse_scale and not capped -- even a push of tens of
// m/s.
TEST(ExplosionNonFreeRoundsTest, BlastPushesAFlyingFlagRoundScaledUncapped) {
    Explosion blast;
    blast.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    blast.source_weapon = WeaponType::k_disc_launcher_s;
    Length const radius = explosionRadius(blast);
    ProjectileState flag = flagRound();
    flag.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1000 * mm};
    flag.prev_position = flag.position;
    std::vector<PlayerState> agents;

    for (double peak_kg_mm_s : {1'000'000.0, 100'000'000.0}) {
        std::vector<ProjectileState> rounds = {flag};
        MomentumF64 const peak = peak_kg_mm_s * kg * mm / s;
        applyExplosionForce(blast, peak, 0.0, 3, 0, &agents, &rounds);
        Vec3<Length> const blast_at{0.0 * mm, 0.0 * mm, 0.0 * mm};
        Vec3Point<ExactLength> const pole_base = flagPoleBaseOf(flag.position);
        Vec3<Length> const base{Length{pole_base.x}, Length{pole_base.y}, Length{pole_base.z}};
        Length const d = magnitude(nearestFlagPoint(base, blast_at) - blast_at);
        double const ratio = (d / radius).numerical_value_in(mp_units::one);
        double const falloff = ratio <= 0.5 ? 1.0 : (1.0 - ratio) / 0.5;
        Speed const expected = peak * falloff * k_flag_impulse_scale /
                               weapon::describe(weapon::ProjectileType::k_flag).mass;
        EXPECT_QUANTITY_NEAR(expected, Speed{rounds[0].velocity.z}, 1.0 * mm / s) << peak_kg_mm_s;
        EXPECT_QUANTITY_EQ(0 * mm / s, rounds[0].velocity.x);
    }
}

TEST(ResolveProjectileCollisionsBehaviorTest, BulletCrossingARestingFlagRoundLeavesItUntouched) {
    ProjectileState flag = flagRound();
    flag.motion = ProjectileMotion::k_stuck;
    flag.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    flag.prev_position = flag.position;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {flag, bulletCrossing(flag.position)};

    resolveProjectileCollisions(&agents, at(0), &rounds);

    expectZeroVelocity(rounds[0].velocity);
    expectSamePosition(rounds[0].position, flag.position);
    EXPECT_EQ(rounds[0].motion, ProjectileMotion::k_stuck);
    EXPECT_FALSE(rounds[0].should_despawn);
}

// --- PLAN-mortar-arming: Fuse::arm_delay, ContactRule::armed, the unarmed agent bounce ---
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
    ASSERT_EQ(fuseOf(WeaponType::k_grenade_launcher_s).arm_delay, 0 * ns);
    EXPECT_TRUE(contactRule(freeRound(WeaponType::k_grenade_launcher_s), at(0)).armed);
    for (auto const& entry : weapon::k_fuse_extensions) {
        if (entry.value.arm_delay > 0 * ns) continue;
        EXPECT_TRUE(contactRule(freeRound(entry.key), at(0)).armed)
            << "weapon " << static_cast<int>(entry.key);
    }
    ASSERT_EQ(extension<weapon::Fuse>(WeaponType::k_disc_launcher_s), nullptr);
    EXPECT_TRUE(contactRule(freeRound(WeaponType::k_disc_launcher_s), at(0)).armed)
        << "no Fuse: armed";
}

// Test contract (a): an unarmed shell touching an agent damages it, bounces off and flies on.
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
    EXPECT_LT(agents[0].vitals.armor, before.vitals.armor);
    EXPECT_TRUE(attaches.empty());

    ProjectileState const& p = rounds[0];
    EXPECT_FALSE(p.should_despawn) << "no blast before arm_delay";
    EXPECT_EQ(p.motion, ProjectileMotion::k_free);
    // It came in along -x at the agent standing at the origin: it now flies back along +x and the
    // agent is pushed along -x (resolveBodyCollision with the agent's mass).
    EXPECT_GT(p.velocity.x, 0 * mm / s);
    EXPECT_LT(agents[0].body.velocity.x, 0 * mm / s);
    EXPECT_GT(p.position.x, before.body.position.x) << "pushed out on the side it came from";
}

// --- PLAN-unify-force-damage: bouncing contacts and zero-impulse penetrating hits ---------------

namespace {

std::int32_t hitpointsOf(PlayerState const& a) { return a.vitals.shield + a.vitals.armor; }

// max(1, llround(bluntHitpoints(agent mass · |Δv|))): a bouncing contact's documented demand.
std::int64_t bouncingDemand(PlayerState const& before, PlayerState const& after) {
    Vec3<ExactSpeed> const dv = after.body.velocity - before.body.velocity;
    double const x = static_cast<double>(dv.x.numerical_value_in(mm / s));
    double const y = static_cast<double>(dv.y.numerical_value_in(mm / s));
    double const z = static_cast<double>(dv.z.numerical_value_in(mm / s));
    MomentumF64 const j{suit::describe(before.suit_type).mass * std::sqrt(x * x + y * y + z * z) *
                        mm / s};
    return std::max<std::int64_t>(1, std::llround(bluntHitpoints(j)));
}

}  // namespace

TEST(ResolveProjectileCollisionsBehaviorTest,
     UnarmedMortarContactDemandsTheBluntHitpointsOfThePush) {
    PlayerState const before = standingAgent(2);
    std::vector<PlayerState> agents = {before};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(WeaponType::k_mortar)};
    ASSERT_FALSE(contactRule(rounds[0], at(0)).armed);
    resolveProjectileCollisions(&agents, at(0), &rounds, nullptr, false);
    ASSERT_NE(agents[0].body.velocity.x, 0 * mm / s)
        << "setup: the shell must bounce off the agent";
    EXPECT_EQ(hitpointsOf(before) - hitpointsOf(agents[0]), bouncingDemand(before, agents[0]));
}

TEST(ResolveProjectileCollisionsBehaviorTest, BallContactDemandsTheBluntHitpointsOfThePush) {
    PlayerState const before = standingAgent(2);
    std::vector<PlayerState> agents = {before};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(WeaponType::k_ball_launcher)};
    resolveProjectileCollisions(&agents, at(0), &rounds, nullptr, false);
    ASSERT_NE(agents[0].body.velocity.x, 0 * mm / s) << "setup: the ball must bounce off the agent";
    EXPECT_EQ(hitpointsOf(before) - hitpointsOf(agents[0]), bouncingDemand(before, agents[0]));
}

// projectile.hpp: an unarmed shell returning to its shooter after the owner grace but before its
// arm_delay hits the shooter with its bouncing-contact damage (self-damage always lands).
TEST(ResolveProjectileCollisionsBehaviorTest,
     UnarmedMortarReturningToItsShooterDealsBouncingDamage) {
    WeaponType const w = WeaponType::k_mortar;
    TickPoint const now = at(nanos(fuseOf(w).arm_delay) - k_tick);
    PlayerState const before = standingAgent(7);  // the round's owner
    std::vector<PlayerState> agents = {before};
    std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(w)};
    ASSERT_EQ(rounds[0].owner, before.agent_id);
    ASSERT_FALSE(contactRule(rounds[0], now).armed);
    resolveProjectileCollisions(&agents, now, &rounds, nullptr, false);
    ASSERT_NE(agents[0].body.velocity.x, 0 * mm / s) << "setup: the shell must reach its shooter";
    EXPECT_FALSE(rounds[0].should_despawn);
    EXPECT_EQ(hitpointsOf(before) - hitpointsOf(agents[0]), bouncingDemand(before, agents[0]));
}

// weapon_description.hpp Firing::hit_impulse: an exploding row (other than the ex-tip impalers)
// has hit_impulse 0, so its round despawning on an agent pushes nothing and deals the 1-hp floor.
TEST(ResolveProjectileCollisionsBehaviorTest,
     ExplodingRoundDespawningOnAnAgentDealsOneAndPushesNothing) {
    for (WeaponType const w :
         {WeaponType::k_disc_launcher_s, WeaponType::k_grenade_launcher_m, WeaponType::k_mortar}) {
        TickPoint const now =
            hasExtension<weapon::Fuse>(w) ? at(nanos(fuseOf(w).arm_delay)) : at(0);
        PlayerState const before = standingAgent(2);
        std::vector<PlayerState> agents = {before};
        std::vector<ProjectileState> rounds = {roundSweepingIntoAgent(w)};
        ASSERT_TRUE(contactRule(rounds[0], now).armed) << static_cast<int>(w);
        resolveProjectileCollisions(&agents, now, &rounds, nullptr, false);
        EXPECT_TRUE(rounds[0].should_despawn) << static_cast<int>(w);
        EXPECT_EQ(hitpointsOf(before) - hitpointsOf(agents[0]), 1) << static_cast<int>(w);
        expectZeroVelocity(agents[0].body.velocity);
    }
}

// Test contract (b): the same contact once armed (inside the bounce window) is a blast.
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
    EXPECT_TRUE(rounds[0].should_despawn);
}

// Test contract (c) and AC1: a surface contact bounces the shell until its bounce window ends,
// armed or not, and despawns (blasts) it from then on.
TEST(StepProjectileBehaviorTest, MortarBouncesOffTheFloorUntilItsWindowThenDespawns) {
    GameMap const map = flatFloor();
    WeaponType const w = WeaponType::k_mortar;
    std::int64_t const window = nanos(fuseOf(w).bounce_window);
    for (std::int64_t age : {std::int64_t{0}, window - k_tick}) {
        ProjectileState const next = stepProjectile(fallingOntoFloor(w), map, at(age));
        EXPECT_FALSE(next.should_despawn) << "age " << age;
        EXPECT_EQ(next.motion, ProjectileMotion::k_free);
        EXPECT_GT(next.velocity.z, 0 * mm / s) << "age " << age;
    }
    EXPECT_TRUE(stepProjectile(fallingOntoFloor(w), map, at(window)).should_despawn);
}

// AC4: the mortar row's restitution is 0.75x the value it replaced (projectile.hpp's MortarShell
// states the earlier value, 0.2); the entity class and the table agree.
TEST(MortarShellTest, RestitutionIsThreeQuartersOfTheEarlierValueInBothPlaces) {
    constexpr double k_earlier_restitution = 0.2;
    double const table = weapon::describe(weapon::ProjectileType::k_mortar_shell).restitution;
    EXPECT_DOUBLE_EQ(table, 0.75 * k_earlier_restitution);
    EXPECT_DOUBLE_EQ(MortarShell::restitution(), table);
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
    shooter.suit_type = suit::SuitType::k_heavy;
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    shooter.loadout.weapons[slot] = w;
    shooter.slots.current = static_cast<std::uint8_t>(slot);
    shooter.slots.magazine_rounds[slot] = magazineRounds(w);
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
                if (p.owner == k_shooter && p.weapon == w) {
                    shell_id = p.id;
                    spawn_ns = toNanos(p.spawn_timestamp);
                }
            }
        }
        for (ExplosionEvent const& e : events.explosions) blasts.push_back(e);
    }
    ASSERT_TRUE(shell_id.has_value()) << "the heavy must fire a mortar shell";
    ASSERT_EQ(blasts.size(), 1u) << "exactly one blast before the hard fuse runs out";
    EXPECT_EQ(blasts[0].projectile_id, *shell_id);
    EXPECT_GE(toNanos(blasts[0].tick) - *spawn_ns, nanos(fuseOf(w).arm_delay))
        << "no blast before the shell is armed";
}

}  // namespace unbound
