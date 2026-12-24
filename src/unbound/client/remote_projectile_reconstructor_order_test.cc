/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// RemoteProjectileReconstructor when the end or attach event of a round is ingested before its
// k_fire (ingest(): "events of one round may arrive in any order, over several calls").

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/catch_up_clock.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/impact_behavior.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_local_id = 0;
constexpr std::uint64_t k_remote_id = 1;
constexpr std::uint64_t k_round = 42;
constexpr std::int64_t k_fire_tick = 1'000;

constexpr weapon::WeaponType k_disc = weapon::WeaponType::k_disc_launcher_m;
constexpr weapon::WeaponType k_sticky = weapon::WeaponType::k_imploder_s;

weapon::WeaponType bulletWeapon() {
    return referenceWeapon(weapon::ProjectileType::k_bullet_light);
}
weapon::WeaponType beamWeapon() { return referenceWeapon(weapon::ProjectileType::k_rail_slug); }

TickPoint tickAt(std::int64_t index) { return tickFromNanos(index * k_physics_tick_ns); }

constexpr std::int64_t k_retention_ticks =
    toNanos(k_remote_unmatched_event_retention) / k_physics_tick_ns;
constexpr std::int64_t k_beam_linger_ticks = toNanos(k_remote_beam_linger) / k_physics_tick_ns;

NetGameEvent eventOf(NetEventKind kind, std::int64_t tick, std::uint64_t owner = k_remote_id) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickAt(tick);
    e.owner = owner;
    e.projectile_id = k_round;
    return e;
}

// Fired level, 500 m up: it flies until its lifetime ends or an event ends it.
NetGameEvent levelFire(std::int64_t tick, weapon::WeaponType w, std::uint64_t owner = k_remote_id) {
    NetGameEvent e = eventOf(NetEventKind::k_fire, tick, owner);
    e.weapon = w;
    e.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 500'000 * mm};
    e.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    return e;
}

// Fired straight down from 2 m: it reaches the flat ground within a few ticks.
NetGameEvent groundFire(std::int64_t tick, weapon::WeaponType w) {
    NetGameEvent e = levelFire(tick, w);
    e.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000 * mm};
    e.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
    return e;
}

NetGameEvent attachTo(std::uint64_t agent, std::int64_t tick) {
    NetGameEvent e = eventOf(NetEventKind::k_attach, tick);
    e.attached_agent = agent;
    e.attach_offset = Vec3<ExactLength>{100 * mm, 0 * mm, 900 * mm};
    return e;
}

// A reconstructor on the flat map with two agents that fired nothing, far from every round.
struct Rig {
    GameMap map = makeFlatMap();
    MovementConstraint constraint;
    std::vector<PlayerState> agents{makeAgent(300'000.0, 0.0, 5), makeAgent(400'000.0, 0.0, 6)};
    RemoteProjectileReconstructor rounds{k_local_id};

    void ingest(std::vector<NetGameEvent> const& events) { rounds.ingest(events, constraint); }
    void step(std::int64_t tick) { rounds.step(tickAt(tick), map, constraint, {}, agents); }
    [[nodiscard]] std::size_t flying() const { return rounds.projectiles().size(); }
};

void expectSamePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

void expectSameRounds(std::vector<ProjectileState> const& a,
                      std::vector<ProjectileState> const& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].spawn.id, b[i].spawn.id);
        EXPECT_EQ(a[i].spawn.spawn_timestamp, b[i].spawn.spawn_timestamp);
        EXPECT_EQ(a[i].live.motion, b[i].live.motion);
        EXPECT_EQ(a[i].live.attached_agent, b[i].live.attached_agent);
        EXPECT_EQ(a[i].live.should_despawn, b[i].live.should_despawn);
        expectSamePoint(a[i].live.position, b[i].live.position);
        expectSamePoint(a[i].live.prev_position, b[i].live.prev_position);
    }
}

void expectSameBlasts(std::vector<ExplosionEvent> const& a, std::vector<ExplosionEvent> const& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].projectile_id, b[i].projectile_id);
        EXPECT_EQ(a[i].tick, b[i].tick);
        expectSamePoint(a[i].position, b[i].position);
    }
}

void expectSameOutputs(RemoteProjectileReconstructor const& a,
                       RemoteProjectileReconstructor const& b) {
    expectSameRounds(a.projectiles(), b.projectiles());
    expectSameRounds(a.presentedProjectiles(), b.presentedProjectiles());
    expectSameRounds(a.newRounds(), b.newRounds());
    expectSameBlasts(a.detonations(), b.detonations());
    expectSameBlasts(a.leadableDetonations(), b.leadableDetonations());
    ASSERT_EQ(a.clocks().size(), b.clocks().size());
    for (std::size_t i = 0; i < a.clocks().size(); ++i) {
        EXPECT_EQ(a.clocks()[i].projectile_id, b.clocks()[i].projectile_id);
        EXPECT_EQ(a.clocks()[i].clock.origin, b.clocks()[i].clock.origin);
        EXPECT_EQ(a.clocks()[i].clock.first_shown, b.clocks()[i].clock.first_shown);
    }
    ASSERT_EQ(a.unseenEnded().size(), b.unseenEnded().size());
    for (std::size_t i = 0; i < a.unseenEnded().size(); ++i) {
        EXPECT_EQ(a.unseenEnded()[i].id, b.unseenEnded()[i].id);
        EXPECT_EQ(a.unseenEnded()[i].spawn_tick, b.unseenEnded()[i].spawn_tick);
        EXPECT_EQ(a.unseenEnded()[i].end_tick, b.unseenEnded()[i].end_tick);
        expectSamePoint(a.unseenEnded()[i].end_position, b.unseenEnded()[i].end_position);
    }
}

constexpr NetEventKind k_end_kinds[] = {NetEventKind::k_despawn, NetEventKind::k_explosion};

// Steps both every tick from `from` past the end of every warp and linger.
void expectSameFrom(std::int64_t from, Rig& a, Rig& b) {
    for (std::int64_t t = from; t <= from + 60; ++t) {
        SCOPED_TRACE(::testing::Message() << "tick " << t);
        a.step(t);
        b.step(t);
        expectSameOutputs(a.rounds, b.rounds);
    }
}

TEST(RemoteReconstructorOrderTest, AnEndThenItsFireWithNoStepBetweenActsAsOneBatch) {
    for (NetEventKind const kind : k_end_kinds) {
        for (NetGameEvent const& fire :
             {levelFire(k_fire_tick, bulletWeapon()), levelFire(k_fire_tick, k_disc),
              groundFire(k_fire_tick, k_disc), levelFire(k_fire_tick, beamWeapon())}) {
            SCOPED_TRACE(::testing::Message() << "end kind " << static_cast<int>(kind) << " weapon "
                                              << static_cast<int>(fire.weapon));
            NetGameEvent const end = eventOf(kind, k_fire_tick + 10);
            Rig batch;
            Rig swapped;
            batch.step(k_fire_tick + 11);
            swapped.step(k_fire_tick + 11);
            batch.ingest({fire, end});
            swapped.ingest({end});
            swapped.ingest({fire});
            expectSameFrom(k_fire_tick + 12, batch, swapped);
            EXPECT_EQ(swapped.flying(), 0U);
        }
    }
}

TEST(RemoteReconstructorOrderTest, AnEndAheadOfItsFireInOneBatchCountsToo) {
    Rig rig;
    rig.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick + 3),
                levelFire(k_fire_tick, bulletWeapon())});
    rig.step(k_fire_tick + 5);
    EXPECT_EQ(rig.flying(), 0U);
}

TEST(RemoteReconstructorOrderTest, AStepBetweenTheEndAndItsFireLeavesOnlyTheTrail) {
    for (NetEventKind const kind : k_end_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        NetGameEvent const fire = groundFire(k_fire_tick, k_disc);
        NetGameEvent const end = eventOf(kind, k_fire_tick + 10);
        Rig batch;
        batch.ingest({fire, end});
        batch.step(k_fire_tick + 20);
        ASSERT_EQ(batch.rounds.clocks().size(), 1U) << "test setup: in one batch it is warped";
        ASSERT_EQ(batch.rounds.detonations().size(), 1U) << "test setup: and it detonates";
        ASSERT_EQ(batch.rounds.leadableDetonations().size(), 1U);

        Rig rig;
        rig.ingest({end});
        rig.step(k_fire_tick + 19);
        rig.ingest({fire});
        rig.step(k_fire_tick + 20);
        EXPECT_EQ(rig.flying(), 0U);
        ASSERT_EQ(rig.rounds.unseenEnded().size(), 1U);
        EXPECT_EQ(rig.rounds.unseenEnded()[0].id, k_round);
        EXPECT_EQ(rig.rounds.unseenEnded()[0].spawn_tick, fire.tick);
        EXPECT_LE(rig.rounds.unseenEnded()[0].end_tick, end.tick);
        for (std::int64_t t = k_fire_tick + 20; t <= k_fire_tick + 60; ++t) {
            if (t > k_fire_tick + 20) rig.step(t);
            EXPECT_TRUE(rig.rounds.clocks().empty()) << t;
            EXPECT_TRUE(rig.rounds.detonations().empty()) << t;
            EXPECT_TRUE(rig.rounds.leadableDetonations().empty()) << t;
            EXPECT_TRUE(rig.rounds.presentedProjectiles().empty()) << t;
        }
    }
}

// An explosive round ends with a k_explosion and a k_despawn: the step after the first one counts.
TEST(RemoteReconstructorOrderTest, AStepAfterTheFirstOfTwoEndsIsAStepBetween) {
    Rig rig;
    rig.ingest({eventOf(NetEventKind::k_explosion, k_fire_tick + 10)});
    rig.step(k_fire_tick + 19);
    rig.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick + 10)});
    rig.ingest({groundFire(k_fire_tick, k_disc)});
    rig.step(k_fire_tick + 20);
    EXPECT_TRUE(rig.rounds.detonations().empty());
    EXPECT_TRUE(rig.rounds.clocks().empty());
    EXPECT_EQ(rig.rounds.unseenEnded().size(), 1U);
}

TEST(RemoteReconstructorOrderTest, ABeamWhoseEndCameAStepEarlierShowsForItsLinger) {
    for (NetEventKind const kind : k_end_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        Rig rig;
        rig.ingest({eventOf(kind, k_fire_tick + 2)});
        rig.step(k_fire_tick + 3);
        rig.ingest({levelFire(k_fire_tick, beamWeapon())});
        rig.step(k_fire_tick + 4);
        ASSERT_EQ(rig.flying(), 1U);
        Vec3Point<ExactLength> const frozen_at = rig.rounds.projectiles()[0].live.position;
        rig.step(k_fire_tick + 5);
        ASSERT_EQ(rig.flying(), 1U);
        expectSamePoint(rig.rounds.projectiles()[0].live.position, frozen_at);
        EXPECT_FALSE(rig.rounds.projectiles()[0].live.should_despawn);
        EXPECT_TRUE(rig.rounds.clocks().empty());
        EXPECT_TRUE(rig.rounds.unseenEnded().empty());
        std::int64_t const flight_ticks =
            toNanos(weapon::describe(beamWeapon()).lifetime) / k_physics_tick_ns + 1;
        rig.step(k_fire_tick + flight_ticks + k_beam_linger_ticks);
        EXPECT_EQ(rig.flying(), 0U);
    }
}

TEST(RemoteReconstructorOrderTest, AnAttachBeforeItsFireRidesTheAgentAsOneBatchDoes) {
    ASSERT_EQ(weapon::behavior(k_sticky), weapon::ImpactBehavior::k_sticky);
    NetGameEvent const fire = levelFire(k_fire_tick, k_sticky);
    NetGameEvent const attach = attachTo(5, k_fire_tick + 2);
    for (bool const step_between : {false, true}) {
        SCOPED_TRACE(step_between);
        Rig batch;
        Rig swapped;
        swapped.ingest({attach});
        if (step_between) {
            batch.step(k_fire_tick + 3);
            swapped.step(k_fire_tick + 3);
        }
        swapped.ingest({fire});
        batch.ingest({fire, attach});
        batch.step(k_fire_tick + 4);
        swapped.step(k_fire_tick + 4);
        ASSERT_EQ(swapped.flying(), 1U);
        ProjectileState const& round = swapped.rounds.projectiles()[0];
        EXPECT_EQ(round.live.motion, ProjectileMotion::k_attached);
        EXPECT_EQ(round.live.attached_agent, 5U);
        expectSamePoint(round.live.position,
                        swapped.agents[0].live.body.position + attach.attach_offset);
        expectSameFrom(k_fire_tick + 5, batch, swapped);
    }
}

TEST(RemoteReconstructorOrderTest, TheFirstOfTwoEarlyAttachesCounts) {
    Rig rig;
    rig.ingest({attachTo(6, k_fire_tick + 2)});
    rig.ingest({attachTo(5, k_fire_tick + 1)});
    rig.ingest({levelFire(k_fire_tick, k_sticky)});
    rig.step(k_fire_tick + 4);
    ASSERT_EQ(rig.flying(), 1U);
    EXPECT_EQ(rig.rounds.projectiles()[0].live.attached_agent, 6U);
}

// The step lies between the attach and the end, not between the end and the fire.
TEST(RemoteReconstructorOrderTest, AnAttachThenAnEndThenTheFireActsAsOneBatch) {
    NetGameEvent const fire = levelFire(k_fire_tick, k_sticky);
    NetGameEvent const attach = attachTo(5, k_fire_tick + 2);
    NetGameEvent const end = eventOf(NetEventKind::k_explosion, k_fire_tick + 6);
    Rig batch;
    Rig swapped;
    swapped.ingest({attach});
    batch.step(k_fire_tick + 7);
    swapped.step(k_fire_tick + 7);
    swapped.ingest({end});
    swapped.ingest({fire});
    batch.ingest({fire, attach, end});
    batch.step(k_fire_tick + 8);
    swapped.step(k_fire_tick + 8);
    EXPECT_EQ(swapped.flying(), 0U);
    ASSERT_EQ(batch.rounds.clocks().size(), 1U) << "test setup: in one batch it is warped";
    expectSameOutputs(batch.rounds, swapped.rounds);
    expectSameFrom(k_fire_tick + 9, batch, swapped);
}

TEST(RemoteReconstructorOrderTest, TheEarliestOfTwoEarlyEndTicksCounts) {
    for (bool const earliest_first : {false, true}) {
        Rig rig;
        rig.ingest({eventOf(NetEventKind::k_explosion, k_fire_tick + (earliest_first ? 3 : 9))});
        rig.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick + (earliest_first ? 9 : 3))});
        rig.ingest({levelFire(k_fire_tick, bulletWeapon())});
        rig.step(k_fire_tick + 12);
        ASSERT_EQ(rig.rounds.unseenEnded().size(), 1U);
        EXPECT_EQ(rig.rounds.unseenEnded()[0].end_tick, tickAt(k_fire_tick + 3));
    }
}

// A round id may come again: an end of the earlier round does not hide the one of this round.
TEST(RemoteReconstructorOrderTest, AnOlderEndOfTheSameIdLeavesTheNewerOneToCount) {
    NetGameEvent const fire = groundFire(k_fire_tick, k_disc);
    NetGameEvent const older = eventOf(NetEventKind::k_despawn, k_fire_tick - 50);
    NetGameEvent const newer = eventOf(NetEventKind::k_explosion, k_fire_tick + 10);
    for (bool const older_first : {false, true}) {
        SCOPED_TRACE(older_first);
        Rig batch;
        Rig swapped;
        batch.step(k_fire_tick + 11);
        swapped.step(k_fire_tick + 11);
        batch.ingest({fire, newer});
        swapped.ingest({older_first ? older : newer});
        swapped.ingest({older_first ? newer : older});
        swapped.ingest({fire});
        expectSameFrom(k_fire_tick + 12, batch, swapped);
        EXPECT_EQ(swapped.flying(), 0U);
    }
}

// Only an end that applies to the round can have drawn its blast already.
TEST(RemoteReconstructorOrderTest, AStepAfterAnOlderEndOnlyIsNoStepBetween) {
    NetGameEvent const fire = groundFire(k_fire_tick, k_disc);
    NetGameEvent const newer = eventOf(NetEventKind::k_explosion, k_fire_tick + 10);
    Rig batch;
    Rig swapped;
    swapped.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick - 50)});
    batch.step(k_fire_tick + 19);
    swapped.step(k_fire_tick + 19);
    swapped.ingest({newer});
    swapped.ingest({fire});
    batch.ingest({fire, newer});
    batch.step(k_fire_tick + 20);
    swapped.step(k_fire_tick + 20);
    ASSERT_EQ(batch.rounds.clocks().size(), 1U) << "test setup: in one batch it is warped";
    ASSERT_EQ(batch.rounds.detonations().size(), 1U) << "test setup: and it detonates";
    expectSameOutputs(batch.rounds, swapped.rounds);
    expectSameFrom(k_fire_tick + 21, batch, swapped);
}

// The first ingested end decides about the step between, the earliest tick about the round's end.
TEST(RemoteReconstructorOrderTest, AStepAfterTheLaterOfTwoEndsIsAStepBetweenToo) {
    Rig rig;
    rig.ingest({eventOf(NetEventKind::k_explosion, k_fire_tick + 9)});
    rig.step(k_fire_tick + 10);
    rig.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick + 3)});
    rig.ingest({levelFire(k_fire_tick, k_disc)});
    rig.step(k_fire_tick + 12);
    EXPECT_TRUE(rig.rounds.clocks().empty());
    ASSERT_EQ(rig.rounds.unseenEnded().size(), 1U);
    EXPECT_EQ(rig.rounds.unseenEnded()[0].end_tick, tickAt(k_fire_tick + 3));
}

TEST(RemoteReconstructorOrderTest, AnEndOlderThanTheFireIsIgnoredAndOneOfItsTickApplies) {
    for (NetEventKind const kind : k_end_kinds) {
        Rig older;
        older.ingest({eventOf(kind, k_fire_tick - 1)});
        older.ingest({levelFire(k_fire_tick, bulletWeapon())});
        older.step(k_fire_tick + 5);
        EXPECT_EQ(older.flying(), 1U);

        Rig equal;
        equal.ingest({eventOf(kind, k_fire_tick)});
        equal.ingest({levelFire(k_fire_tick, bulletWeapon())});
        equal.step(k_fire_tick + 5);
        EXPECT_EQ(equal.flying(), 0U);
        EXPECT_EQ(equal.rounds.unseenEnded().size(), 1U);
    }
}

TEST(RemoteReconstructorOrderTest, AnAttachOlderThanTheFireIsIgnored) {
    Rig rig;
    rig.ingest({attachTo(5, k_fire_tick - 1)});
    rig.ingest({levelFire(k_fire_tick, k_sticky)});
    rig.step(k_fire_tick + 5);
    ASSERT_EQ(rig.flying(), 1U);
    EXPECT_EQ(rig.rounds.projectiles()[0].live.motion, ProjectileMotion::k_free);
}

// A round id may come again: the remembered end belongs to the first round only.
TEST(RemoteReconstructorOrderTest, ARememberedEndIsUsedOnce) {
    Rig rig;
    rig.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick + 8)});
    rig.ingest({levelFire(k_fire_tick, bulletWeapon())});
    rig.step(k_fire_tick + 9);
    ASSERT_EQ(rig.flying(), 0U);
    rig.ingest({levelFire(k_fire_tick + 5, bulletWeapon())});
    rig.step(k_fire_tick + 10);
    EXPECT_EQ(rig.flying(), 1U);
}

// --- How long an unmatched event is remembered ---

// Steps at each of `steps_before`, ingests an end, steps at each of `steps`, then ingests its fire,
// whose tick is the last of `steps`. The end lies 3 ticks after the fire. Returns whether the round
// still flies 5 ticks after its fire: the end was forgotten.
bool fliesAfter(std::vector<std::int64_t> const& steps_before, std::vector<std::int64_t> steps) {
    Rig rig;
    for (std::int64_t t : steps_before) rig.step(t);
    std::int64_t const fire_tick = steps.back();
    rig.ingest({eventOf(NetEventKind::k_despawn, fire_tick + 3)});
    for (std::int64_t t : steps) rig.step(t);
    rig.ingest({levelFire(fire_tick, bulletWeapon())});
    rig.step(fire_tick + 5);
    return rig.flying() == 1U;
}

TEST(RemoteReconstructorOrderTest, AnEndIsForgottenAtTheRetentionAfterTheStepBeforeIt) {
    constexpr std::int64_t k_noted = 100;
    EXPECT_FALSE(fliesAfter({k_noted}, {k_noted + k_retention_ticks - 1}));
    EXPECT_TRUE(fliesAfter({k_noted}, {k_noted + k_retention_ticks}));
}

TEST(RemoteReconstructorOrderTest, AnEndBeforeAnyStepCountsFromTheNextStep) {
    constexpr std::int64_t k_first = 100;
    EXPECT_FALSE(fliesAfter({}, {k_first, k_first + k_retention_ticks - 1}));
    EXPECT_TRUE(fliesAfter({}, {k_first, k_first + k_retention_ticks}));
}

TEST(RemoteReconstructorOrderTest, AStepAtAnEarlierTickStartsTheRetentionThere) {
    constexpr std::int64_t k_noted = 500;
    constexpr std::int64_t k_rebuilt = 100;
    EXPECT_FALSE(fliesAfter({k_noted}, {k_rebuilt, k_rebuilt + k_retention_ticks - 1}));
    EXPECT_TRUE(fliesAfter({k_noted}, {k_rebuilt, k_rebuilt + k_retention_ticks}));
}

TEST(RemoteReconstructorOrderTest, TheEventsOfARoundAreForgottenTogetherFromTheFirstOne) {
    constexpr std::int64_t k_noted = 100;
    std::int64_t const fire_tick = k_noted + k_retention_ticks;
    Rig rig;
    rig.step(k_noted);
    rig.ingest({attachTo(5, fire_tick + 1)});
    rig.step(k_noted + k_retention_ticks / 2);
    rig.ingest({eventOf(NetEventKind::k_despawn, fire_tick + 3)});
    rig.step(fire_tick);
    rig.ingest({levelFire(fire_tick, k_sticky)});
    rig.step(fire_tick + 5);
    ASSERT_EQ(rig.flying(), 1U);
    EXPECT_EQ(rig.rounds.projectiles()[0].live.motion, ProjectileMotion::k_free);
}

// --- reset() and setLocalAgent() ---

TEST(RemoteReconstructorOrderTest, ResetForgetsRememberedEvents) {
    Rig rig;
    rig.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick + 3)});
    rig.rounds.reset();
    rig.ingest({levelFire(k_fire_tick, bulletWeapon())});
    rig.step(k_fire_tick + 5);
    EXPECT_EQ(rig.flying(), 1U);
}

TEST(RemoteReconstructorOrderTest, SetLocalAgentKeepsRememberedEvents) {
    Rig rig;
    rig.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick + 3)});
    rig.rounds.setLocalAgent(9);
    rig.ingest({levelFire(k_fire_tick, bulletWeapon())});
    rig.step(k_fire_tick + 5);
    EXPECT_EQ(rig.flying(), 0U);
    EXPECT_EQ(rig.rounds.unseenEnded().size(), 1U);
}

TEST(RemoteReconstructorOrderTest, AStepBeforeSetLocalAgentIsStillAStepBetween) {
    Rig rig;
    rig.ingest({eventOf(NetEventKind::k_explosion, k_fire_tick + 10)});
    rig.step(k_fire_tick + 19);
    rig.rounds.setLocalAgent(9);
    rig.ingest({groundFire(k_fire_tick, k_disc)});
    rig.step(k_fire_tick + 20);
    EXPECT_TRUE(rig.rounds.detonations().empty());
    EXPECT_TRUE(rig.rounds.leadableDetonations().empty());
    EXPECT_TRUE(rig.rounds.clocks().empty());
    EXPECT_EQ(rig.rounds.unseenEnded().size(), 1U);
}

TEST(RemoteReconstructorOrderTest, SetLocalAgentDoesNotStartTheRetentionAnew) {
    constexpr std::int64_t k_noted = 100;
    for (bool const forgotten : {false, true}) {
        SCOPED_TRACE(forgotten);
        std::int64_t const fire_tick = k_noted + k_retention_ticks - (forgotten ? 0 : 1);
        Rig rig;
        rig.step(k_noted);
        rig.ingest({eventOf(NetEventKind::k_despawn, fire_tick + 3)});
        rig.step(k_noted + 50);
        rig.rounds.setLocalAgent(9);
        rig.step(fire_tick);
        rig.ingest({levelFire(fire_tick, bulletWeapon())});
        rig.step(fire_tick + 5);
        EXPECT_EQ(rig.flying(), forgotten ? 1U : 0U);
    }
}

// Beside a twin that never learns an id: nothing of the other agents' rounds changes.
TEST(RemoteReconstructorOrderTest, SetLocalAgentKeepsTheRoundsAndOutputsOfOtherAgents) {
    Rig rig;
    Rig twin;
    for (Rig* r : {&rig, &twin}) {
        r->ingest({levelFire(k_fire_tick, k_disc)});
        r->step(k_fire_tick + 5);
    }
    ASSERT_EQ(rig.flying(), 1U);
    ASSERT_FALSE(rig.rounds.clocks().empty()) << "test setup: the round is not warped";
    ASSERT_FALSE(rig.rounds.newRounds().empty());
    rig.rounds.setLocalAgent(9);
    expectSameOutputs(rig.rounds, twin.rounds);
    expectSameFrom(k_fire_tick + 6, rig, twin);
    EXPECT_EQ(rig.flying(), 1U);
}

// Neither a blast nor a trail tells of the round it drops.
TEST(RemoteReconstructorOrderTest, SetLocalAgentDropsTheRoundsOfTheNewLocalAgent) {
    for (bool const stepped : {false, true}) {
        SCOPED_TRACE(stepped);
        Rig rig;
        rig.ingest({levelFire(k_fire_tick, k_disc)});
        if (stepped) rig.step(k_fire_tick + 5);
        ASSERT_EQ(rig.flying(), stepped ? 1U : 0U);
        rig.rounds.setLocalAgent(k_remote_id);
        rig.step(k_fire_tick + 6);
        EXPECT_EQ(rig.flying(), 0U);
        EXPECT_TRUE(rig.rounds.presentedProjectiles().empty());
        EXPECT_TRUE(rig.rounds.newRounds().empty());
        EXPECT_TRUE(rig.rounds.detonations().empty());
        EXPECT_TRUE(rig.rounds.unseenEnded().empty());
    }
}

TEST(RemoteReconstructorOrderTest, SetLocalAgentIgnoresTheNewAgentsShotsAndTakesTheOldOnes) {
    Rig rig;
    rig.rounds.setLocalAgent(k_remote_id);
    rig.ingest({levelFire(k_fire_tick, bulletWeapon(), k_remote_id)});
    rig.step(k_fire_tick + 1);
    EXPECT_EQ(rig.flying(), 0U);
    rig.ingest({levelFire(k_fire_tick, bulletWeapon(), k_local_id)});
    rig.step(k_fire_tick + 2);
    EXPECT_EQ(rig.flying(), 1U);
}

TEST(RemoteReconstructorOrderTest, AnEndOfTheLocalAgentIsNotRemembered) {
    Rig rig;
    rig.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick + 3, k_local_id)});
    rig.rounds.setLocalAgent(9);
    rig.ingest({levelFire(k_fire_tick, bulletWeapon(), k_local_id)});
    rig.step(k_fire_tick + 5);
    EXPECT_EQ(rig.flying(), 1U);
}

TEST(RemoteReconstructorOrderTest, SetLocalAgentDropsTheRememberedEventsOfTheNewLocalAgent) {
    Rig rig;
    rig.ingest({eventOf(NetEventKind::k_despawn, k_fire_tick + 3)});
    rig.rounds.setLocalAgent(k_remote_id);
    rig.rounds.setLocalAgent(9);
    rig.ingest({levelFire(k_fire_tick, bulletWeapon())});
    rig.step(k_fire_tick + 5);
    EXPECT_EQ(rig.flying(), 1U);
}

}  // namespace
}  // namespace unbound
