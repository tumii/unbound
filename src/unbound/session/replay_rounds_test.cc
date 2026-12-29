/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/replay_rounds.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/replay/round_backfill.hpp"
#include "src/unbound/replay/round_sightings.hpp"
#include "src/unbound/testing/launch_relative.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3Point<ExactLength> at(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

TickPoint tickAt(std::int64_t index) { return tickFromNanos(index * k_physics_tick_ns); }

bool isBeamWeapon(weapon::WeaponType w) { return isBeamProjectile(weapon::projectile(w)); }

/// The first weapon whose round is a beam kind, so no test names a specific beam weapon.
weapon::WeaponType beamWeapon() {
    for (auto i = 1; i < static_cast<int>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (isBeamWeapon(w)) return w;
    }
    return weapon::WeaponType::k_none;
}

NetGameEvent fire(std::uint64_t id, std::int64_t tick, Vec3Point<ExactLength> pos,
                  std::uint64_t owner = 3, weapon::WeaponType w = beamWeapon()) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tickAt(tick);
    e.owner = owner;
    e.projectile_id = id;
    e.weapon = w;
    e.position = pos;
    return e;
}

NetGameEvent end(std::uint64_t id, std::int64_t tick, Vec3Point<ExactLength> pos,
                 NetEventKind kind = NetEventKind::k_despawn, std::uint64_t owner = 3,
                 weapon::WeaponType w = beamWeapon()) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickAt(tick);
    e.owner = owner;
    e.projectile_id = id;
    e.weapon = w;
    e.position = pos;
    return e;
}

PlayerState agent(std::uint64_t id, std::uint8_t team) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    return p;
}

WorldState worldHolding(std::uint64_t id) {
    WorldState w;
    ProjectileState p;
    p.spawn.id = id;
    w.projectiles.push_back(p);
    return w;
}

void expectSamePoint(Vec3Point<ExactLength> const& expected, Vec3Point<ExactLength> const& actual) {
    EXPECT_QUANTITY_EQ(expected.x, actual.x);
    EXPECT_QUANTITY_EQ(expected.y, actual.y);
    EXPECT_QUANTITY_EQ(expected.z, actual.z);
}

void expectRound(EndedRound const& r, std::uint64_t id, Vec3Point<ExactLength> muzzle,
                 std::int64_t spawn_tick, Vec3Point<ExactLength> end_pos, std::int64_t end_tick,
                 std::uint64_t owner, std::uint8_t team) {
    EXPECT_EQ(r.id, id);
    EXPECT_EQ(r.weapon, beamWeapon());
    expectSamePoint(muzzle, r.muzzle);
    EXPECT_EQ(r.spawn_tick, tickAt(spawn_tick));
    expectSamePoint(end_pos, r.end_position);
    EXPECT_EQ(r.end_tick, tickAt(end_tick));
    EXPECT_EQ(r.owner, owner);
    EXPECT_EQ(r.owner_team, team);
}

TEST(ReplayRoundQueueTest, FireThenDespawnInOneBatchQueuesRoundDueAtItsEndTick) {
    ASSERT_NE(beamWeapon(), weapon::WeaponType::k_none) << "no weapon fires a beam round";
    ReplayRoundQueue q;
    std::vector<PlayerState> const agents{agent(3, 2)};
    std::vector<NetGameEvent> const batch{fire(7, 10, at(1, 2, 3)), end(7, 12, at(400, 5, 6))};
    q.addEvents(batch, agents);

    EXPECT_TRUE(q.takeDue(tickAt(11)).empty());
    auto const due = q.takeDue(tickAt(12));
    ASSERT_EQ(due.size(), 1u);
    expectRound(due[0], 7, at(1, 2, 3), 10, at(400, 5, 6), 12, 3, 2);
    EXPECT_TRUE(q.takeDue(tickAt(100)).empty());
}

TEST(ReplayRoundQueueTest, FireAndEndInSeparateBatchesGiveTheSameRound) {
    ReplayRoundQueue q;
    std::vector<PlayerState> const agents{agent(3, 2)};
    std::vector<NetGameEvent> const first{fire(7, 10, at(1, 2, 3))};
    std::vector<NetGameEvent> const second{end(7, 12, at(400, 5, 6))};
    q.addEvents(first, agents);
    q.addEvents(second, agents);

    EXPECT_TRUE(q.takeDue(tickAt(11)).empty());
    auto const due = q.takeDue(tickAt(20));
    ASSERT_EQ(due.size(), 1u);
    expectRound(due[0], 7, at(1, 2, 3), 10, at(400, 5, 6), 12, 3, 2);
}

TEST(ReplayRoundQueueTest, ExplosionEndsABeamLikeADespawn) {
    ReplayRoundQueue q;
    std::vector<PlayerState> const agents{agent(3, 2)};
    std::vector<NetGameEvent> const batch{fire(7, 10, at(1, 2, 3)),
                                          end(7, 12, at(400, 5, 6), NetEventKind::k_explosion)};
    q.addEvents(batch, agents);

    auto const due = q.takeDue(tickAt(12));
    ASSERT_EQ(due.size(), 1u);
    expectRound(due[0], 7, at(1, 2, 3), 10, at(400, 5, 6), 12, 3, 2);
}

TEST(ReplayRoundQueueTest, NonBeamFireQueuesNothing) {
    ReplayRoundQueue q;
    auto const disc = weapon::WeaponType::k_disc_launcher_m;
    ASSERT_FALSE(isBeamWeapon(disc)) << "the disc launcher must not fire a beam round";
    std::vector<NetGameEvent> const batch{
        fire(7, 10, at(1, 2, 3), 3, disc),
        end(7, 12, at(400, 5, 6), NetEventKind::k_explosion, 3, disc)};
    q.addEvents(batch, {});
    EXPECT_TRUE(q.takeDue(tickAt(100)).empty());
}

TEST(ReplayRoundQueueTest, EndWithoutRememberedFireQueuesNothing) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{fire(8, 10, at(1, 2, 3)), end(7, 12, at(400, 5, 6))};
    q.addEvents(batch, {});
    EXPECT_TRUE(q.takeDue(tickAt(100)).empty());
}

TEST(ReplayRoundQueueTest, OwnerTeamComesFromTheMatchingAgent) {
    ReplayRoundQueue q;
    std::vector<PlayerState> const agents{agent(1, 1), agent(3, 2), agent(5, 1)};
    std::vector<NetGameEvent> const batch{fire(7, 10, at(0, 0, 0), 3), end(7, 12, at(1, 0, 0))};
    q.addEvents(batch, agents);
    auto const due = q.takeDue(tickAt(12));
    ASSERT_EQ(due.size(), 1u);
    EXPECT_EQ(due[0].owner, 3u);
    EXPECT_EQ(due[0].owner_team, 2);
}

TEST(ReplayRoundQueueTest, OwnerTeamIsZeroWhenOwnerIsAbsent) {
    ReplayRoundQueue q;
    std::vector<PlayerState> const agents{agent(1, 1), agent(5, 2)};
    std::vector<NetGameEvent> const batch{fire(7, 10, at(0, 0, 0), 3), end(7, 12, at(1, 0, 0))};
    q.addEvents(batch, agents);
    auto const due = q.takeDue(tickAt(12));
    ASSERT_EQ(due.size(), 1u);
    EXPECT_EQ(due[0].owner_team, 0);
}

TEST(ReplayRoundQueueTest, RoundSeenByAWorldIsDroppedForGood) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{fire(7, 10, at(0, 0, 0)), end(7, 12, at(1, 0, 0))};
    q.addEvents(batch, {});
    q.noteWorld(worldHolding(7));
    EXPECT_TRUE(q.takeDue(tickAt(12)).empty());
    EXPECT_TRUE(q.takeDue(tickAt(100)).empty());
}

TEST(ReplayRoundQueueTest, WorldHoldingAnotherIdDoesNotDropTheRound) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{fire(7, 10, at(0, 0, 0)), end(7, 12, at(1, 0, 0))};
    q.addEvents(batch, {});
    q.noteWorld(worldHolding(8));
    EXPECT_EQ(q.takeDue(tickAt(12)).size(), 1u);
}

TEST(ReplayRoundQueueTest, RoundsDueTogetherComeInQueueOrder) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{fire(9, 10, at(0, 0, 0)), fire(4, 10, at(0, 0, 0)),
                                          end(9, 13, at(1, 0, 0)), end(4, 12, at(2, 0, 0))};
    q.addEvents(batch, {});
    auto const due = q.takeDue(tickAt(13));
    ASSERT_EQ(due.size(), 2u);
    EXPECT_EQ(due[0].id, 9u);
    EXPECT_EQ(due[1].id, 4u);
}

TEST(ReplayRoundQueueTest, LaterRoundStaysQueuedWhenAnEarlierOneIsDue) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{fire(9, 10, at(0, 0, 0)), fire(4, 10, at(0, 0, 0)),
                                          end(9, 20, at(1, 0, 0)), end(4, 12, at(2, 0, 0))};
    q.addEvents(batch, {});
    auto const first = q.takeDue(tickAt(12));
    ASSERT_EQ(first.size(), 1u);
    EXPECT_EQ(first[0].id, 4u);
    auto const second = q.takeDue(tickAt(20));
    ASSERT_EQ(second.size(), 1u);
    EXPECT_EQ(second[0].id, 9u);
}

TEST(ReplayRoundQueueTest, ResetForgetsRememberedFires) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const fires{fire(7, 10, at(0, 0, 0))};
    q.addEvents(fires, {});
    q.reset();
    std::vector<NetGameEvent> const ends{end(7, 12, at(1, 0, 0))};
    q.addEvents(ends, {});
    EXPECT_TRUE(q.takeDue(tickAt(100)).empty());
}

TEST(ReplayRoundQueueTest, ResetDropsQueuedRounds) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{fire(7, 10, at(0, 0, 0)), end(7, 12, at(1, 0, 0))};
    q.addEvents(batch, {});
    q.reset();
    EXPECT_TRUE(q.takeDue(tickAt(100)).empty());
}

TEST(ReplayRoundQueueTest, ResetForgetsSeenIds) {
    ReplayRoundQueue q;
    q.noteWorld(worldHolding(7));
    q.reset();
    std::vector<NetGameEvent> const batch{fire(7, 10, at(0, 0, 0)), end(7, 12, at(1, 0, 0))};
    q.addEvents(batch, {});
    EXPECT_EQ(q.takeDue(tickAt(12)).size(), 1u);
}

TEST(ReplayRoundQueueTest, SecondFireWithTheSameIdReplacesTheFirst) {
    ReplayRoundQueue q;
    std::vector<PlayerState> const agents{agent(3, 2)};
    std::vector<NetGameEvent> const batch{fire(7, 10, at(1, 1, 1)), fire(7, 11, at(50, 60, 70)),
                                          end(7, 12, at(400, 5, 6))};
    q.addEvents(batch, agents);
    auto const due = q.takeDue(tickAt(12));
    ASSERT_EQ(due.size(), 1u);
    expectRound(due[0], 7, at(50, 60, 70), 11, at(400, 5, 6), 12, 3, 2);
}

constexpr std::int64_t k_retention_ticks = k_trail_history_retention_ns / k_physics_tick_ns;

WorldState worldHoldingAt(std::uint64_t id, std::int64_t tick) {
    WorldState w = worldHolding(id);
    w.tick = tickAt(tick);
    return w;
}

TEST(ReplayRoundQueueTest, ASeenIdIsForgottenOnceItWasLastSeenLongerThanTheRetentionAgo) {
    ReplayRoundQueue q;
    q.noteWorld(worldHoldingAt(7, 10));
    std::int64_t const later = 10 + k_retention_ticks + 1;
    EXPECT_TRUE(q.takeDue(tickAt(later)).empty());
    std::vector<NetGameEvent> const batch{fire(7, later, at(0, 0, 0)),
                                          end(7, later + 2, at(1, 0, 0))};
    q.addEvents(batch, {});
    EXPECT_EQ(q.takeDue(tickAt(later + 2)).size(), 1u);
}

TEST(ReplayRoundQueueTest, ASeenIdWithinTheRetentionStillDropsItsRound) {
    ReplayRoundQueue q;
    q.noteWorld(worldHoldingAt(7, 10));
    std::int64_t const later = 10 + k_retention_ticks;
    EXPECT_TRUE(q.takeDue(tickAt(later)).empty());
    std::vector<NetGameEvent> const batch{fire(7, 9, at(0, 0, 0)), end(7, later, at(1, 0, 0))};
    q.addEvents(batch, {});
    EXPECT_TRUE(q.takeDue(tickAt(later)).empty());
}

TEST(ReplayRoundQueueTest, RenotingAnIdRefreshesItsLastSeenTick) {
    ReplayRoundQueue q;
    q.noteWorld(worldHoldingAt(7, 10));
    q.noteWorld(worldHoldingAt(7, 10 + k_retention_ticks));
    std::int64_t const later = 10 + k_retention_ticks + 1;
    EXPECT_TRUE(q.takeDue(tickAt(later)).empty());
    std::vector<NetGameEvent> const batch{fire(7, 9, at(0, 0, 0)), end(7, later, at(1, 0, 0))};
    q.addEvents(batch, {});
    EXPECT_TRUE(q.takeDue(tickAt(later)).empty());
}

TEST(ReplayRoundQueueTest, ASeenIdIsKeptWhileAQueuedRoundHasIt) {
    ReplayRoundQueue q;
    std::int64_t const end_tick = 10 + (3 * k_retention_ticks);
    std::vector<NetGameEvent> const batch{fire(7, 10, at(0, 0, 0)), end(7, end_tick, at(1, 0, 0))};
    q.addEvents(batch, {});
    q.noteWorld(worldHoldingAt(7, 10));
    EXPECT_TRUE(q.takeDue(tickAt(10 + (2 * k_retention_ticks))).empty());
    EXPECT_TRUE(q.takeDue(tickAt(end_tick)).empty()) << "the ledger already observed this round";
}

TEST(ReplayRoundQueueTest, AFireWhoseEndNeverCameIsForgottenAfterTheRetention) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const fires{fire(7, 10, at(0, 0, 0))};
    q.addEvents(fires, {});
    std::int64_t const later = 10 + k_retention_ticks + 1;
    EXPECT_TRUE(q.takeDue(tickAt(later)).empty());
    std::vector<NetGameEvent> const ends{end(7, later, at(1, 0, 0))};
    q.addEvents(ends, {});
    EXPECT_TRUE(q.takeDue(tickAt(later)).empty());
}

TEST(ReplayRoundQueueTest, AFireWithinTheRetentionStillMatchesItsEnd) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const fires{fire(7, 10, at(0, 0, 0))};
    q.addEvents(fires, {});
    std::int64_t const later = 10 + k_retention_ticks;
    EXPECT_TRUE(q.takeDue(tickAt(later)).empty());
    std::vector<NetGameEvent> const ends{end(7, later, at(1, 0, 0))};
    q.addEvents(ends, {});
    EXPECT_EQ(q.takeDue(tickAt(later)).size(), 1u);
}

// --- A beam's end read before its fire ----------------------------------------------------------

TEST(ReplayRoundQueueTest, EndThenFireGivesTheRoundOfFireThenEnd) {
    std::vector<PlayerState> const agents{agent(3, 2)};
    for (NetEventKind const kind : {NetEventKind::k_despawn, NetEventKind::k_explosion}) {
        std::vector<NetGameEvent> const swapped{end(7, 12, at(400, 5, 6), kind),
                                                fire(7, 10, at(1, 2, 3))};
        ReplayRoundQueue one_call;
        one_call.addEvents(swapped, agents);
        ReplayRoundQueue two_calls;
        two_calls.addEvents({swapped.data(), 1}, agents);
        two_calls.addEvents({swapped.data() + 1, 1}, agents);
        for (ReplayRoundQueue* q : {&one_call, &two_calls}) {
            EXPECT_TRUE(q->takeDue(tickAt(11)).empty());
            auto const due = q->takeDue(tickAt(12));
            ASSERT_EQ(due.size(), 1u);
            expectRound(due[0], 7, at(1, 2, 3), 10, at(400, 5, 6), 12, 3, 2);
            EXPECT_TRUE(q->takeDue(tickAt(100)).empty());
        }
    }
}

TEST(ReplayRoundQueueTest, AKeptEndOfTheFiresTickCountsAndAnOlderOneIsDropped) {
    ReplayRoundQueue equal;
    std::vector<NetGameEvent> const same_tick{end(7, 10, at(400, 5, 6)), fire(7, 10, at(1, 2, 3))};
    equal.addEvents(same_tick, {});
    EXPECT_EQ(equal.takeDue(tickAt(10)).size(), 1u);

    ReplayRoundQueue older;
    std::vector<NetGameEvent> const batch{end(7, 9, at(400, 5, 6)), fire(7, 10, at(1, 2, 3))};
    older.addEvents(batch, {});
    EXPECT_TRUE(older.takeDue(tickAt(11)).empty());
    std::vector<NetGameEvent> const real_end{end(7, 12, at(70, 80, 90))};
    older.addEvents(real_end, {});
    auto const due = older.takeDue(tickAt(12));
    ASSERT_EQ(due.size(), 1u);
    expectRound(due[0], 7, at(1, 2, 3), 10, at(70, 80, 90), 12, 3, 0);
}

TEST(ReplayRoundQueueTest, TheFirstOfTwoKeptEndsCounts) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{end(7, 14, at(400, 5, 6)), end(7, 12, at(70, 80, 90)),
                                          fire(7, 10, at(1, 2, 3))};
    q.addEvents(batch, {});
    auto const due = q.takeDue(tickAt(20));
    ASSERT_EQ(due.size(), 1u);
    expectRound(due[0], 7, at(1, 2, 3), 10, at(400, 5, 6), 14, 3, 0);
}

TEST(ReplayRoundQueueTest, AKeptEndIsForgottenOnceItLiesLongerThanTheRetentionBack) {
    for (std::int64_t const extra : {0, 1}) {
        ReplayRoundQueue q;
        std::vector<NetGameEvent> const ends{end(7, 10, at(1, 0, 0))};
        q.addEvents(ends, {});
        EXPECT_TRUE(q.takeDue(tickAt(10 + k_retention_ticks + extra)).empty());
        std::vector<NetGameEvent> const fires{fire(7, 9, at(0, 0, 0))};
        q.addEvents(fires, {});
        EXPECT_EQ(q.takeDue(tickAt(10 + k_retention_ticks + extra)).size(), extra == 0 ? 1u : 0u);
    }
}

TEST(ReplayRoundQueueTest, ResetForgetsKeptEnds) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const ends{end(7, 12, at(1, 0, 0))};
    q.addEvents(ends, {});
    q.reset();
    std::vector<NetGameEvent> const fires{fire(7, 10, at(0, 0, 0))};
    q.addEvents(fires, {});
    EXPECT_TRUE(q.takeDue(tickAt(20)).empty());
}

// --- Ends relative to their round's launch ------------------------------------------------------

TEST(ReplayRoundQueueTest, ABeamsEndRelativeToItsLaunchGivesTheSameRound) {
    std::vector<PlayerState> const agents{agent(3, 2)};
    NetGameEvent const fired = fire(7, 10, at(1, 2, 3));
    NetGameEvent const ended = testing::relativeToLaunch(end(7, 12, at(400, 5, 6)), fired);
    for (std::vector<NetGameEvent> const& batch :
         {std::vector<NetGameEvent>{fired, ended}, {ended, fired}}) {
        ReplayRoundQueue q;
        q.addEvents(batch, agents);
        auto const due = q.takeDue(tickAt(12));
        ASSERT_EQ(due.size(), 1u);
        expectRound(due[0], 7, at(1, 2, 3), 10, at(400, 5, 6), 12, 3, 2);
    }
}

TEST(ReplayRoundQueueTest, ABeamsEndWithoutAPlaceIsIgnoredAndALaterOneCounts) {
    NetGameEvent const fired = fire(7, 10, at(1, 2, 3));
    NetGameEvent const lost = testing::withoutPlace(end(7, 11, at(9, 9, 9)));
    for (std::vector<NetGameEvent> const& batch :
         {std::vector<NetGameEvent>{fired, lost}, {lost, fired}}) {
        ReplayRoundQueue q;
        q.addEvents(batch, {});
        EXPECT_TRUE(q.takeDue(tickAt(11)).empty());
        std::vector<NetGameEvent> const later{end(7, 12, at(400, 5, 6))};
        q.addEvents(later, {});
        auto const due = q.takeDue(tickAt(12));
        ASSERT_EQ(due.size(), 1u);
        expectRound(due[0], 7, at(1, 2, 3), 10, at(400, 5, 6), 12, 3, 0);
    }
}

// --- Non-beam rounds: applyGhosts ---------------------------------------------------------------

constexpr weapon::WeaponType k_round_weapon = weapon::WeaponType::k_disc_launcher_m;
constexpr std::int64_t k_fire_tick = 10;
constexpr std::int64_t k_end_tick = 14;

/// The first weapon whose round body is `type`, or k_none.
weapon::WeaponType weaponFiring(weapon::ProjectileType type) {
    for (auto i = 1; i < static_cast<int>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::projectile(w) == type) return w;
    }
    return weapon::WeaponType::k_none;
}

NetGameEvent roundFire(std::uint64_t id, std::int64_t tick, Vec3Point<ExactLength> pos,
                       std::uint64_t owner = 3, weapon::WeaponType w = k_round_weapon) {
    return fire(id, tick, pos, owner, w);
}

NetGameEvent roundEnd(std::uint64_t id, std::int64_t tick, Vec3Point<ExactLength> pos,
                      NetEventKind kind = NetEventKind::k_despawn) {
    return end(id, tick, pos, kind, 3, k_round_weapon);
}

WorldState emptyWorldAt(TickPoint tick) {
    WorldState w;
    w.tick = tick;
    return w;
}

WorldState emptyWorldAtTick(std::int64_t tick) { return emptyWorldAt(tickAt(tick)); }

std::vector<ProjectileState const*> withId(WorldState const& w, std::uint64_t id) {
    std::vector<ProjectileState const*> out;
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) out.push_back(&p);
    }
    return out;
}

/// A queue that knows disc round 7 fired by agent 3 (team 2) at tick 10 from the origin and,
/// unless `with_end` is false, despawned at tick 14 at (4000, 0, 0).
ReplayRoundQueue roundQueue(bool with_end = true) {
    ReplayRoundQueue q;
    std::vector<PlayerState> const agents{agent(3, 2)};
    std::vector<NetGameEvent> batch{roundFire(7, k_fire_tick, at(0, 0, 0))};
    if (with_end) batch.push_back(roundEnd(7, k_end_tick, at(4000, 0, 0)));
    q.addEvents(batch, agents);
    return q;
}

/// A RoundSightings that sighted round `id` (spawned at `spawn_tick`) at `tick`, at `pos`.
replay::RoundSightings sightedAt(std::uint64_t id, std::int64_t spawn_tick, std::int64_t tick,
                                 Vec3Point<ExactLength> pos) {
    replay::RoundSightings s;
    WorldState w = emptyWorldAtTick(tick);
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.spawn_timestamp = tickAt(spawn_tick);
    p.live.position = pos;
    w.projectiles.push_back(p);
    s.observe(w);
    return s;
}

TEST(ReplayRoundQueueGhostTest, AFireWithoutAnyAnchorChangesNothing) {
    ReplayRoundQueue q = roundQueue(/*with_end=*/false);
    replay::RoundSightings const unrelated = sightedAt(8, k_fire_tick, 12, at(5, 5, 5));
    for (replay::RoundSightings const* s :
         {static_cast<replay::RoundSightings const*>(nullptr), &unrelated}) {
        WorldState w = worldHoldingAt(99, 12);
        q.applyGhosts(&w, s);
        ASSERT_EQ(w.projectiles.size(), 1u);
        EXPECT_EQ(w.projectiles[0].spawn.id, 99u);
    }
}

TEST(ReplayRoundQueueGhostTest, BeforeItsFireTheWorldIsUnchanged) {
    ReplayRoundQueue q = roundQueue();
    WorldState w = emptyWorldAtTick(k_fire_tick - 1);
    q.applyGhosts(&w, nullptr);
    EXPECT_TRUE(w.projectiles.empty());
}

TEST(ReplayRoundQueueGhostTest, AtItsFireTickOneCopySitsAtTheMuzzle) {
    ReplayRoundQueue q = roundQueue();
    WorldState w = emptyWorldAtTick(k_fire_tick);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    EXPECT_EQ(w.projectiles[0].spawn.id, 7u);
    expectSamePoint(at(0, 0, 0), w.projectiles[0].live.position);
    EXPECT_FALSE(w.projectiles[0].live.should_despawn);
}

TEST(ReplayRoundQueueGhostTest, InFlightTheCopyIsOnTheChordWithTheFiresIdentity) {
    ReplayRoundQueue q = roundQueue();
    WorldState w = emptyWorldAtTick(12);  // halfway from tick 10 to tick 14
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    ProjectileState const& p = w.projectiles[0];
    EXPECT_EQ(p.spawn.id, 7u);
    EXPECT_EQ(p.spawn.owner, 3u);
    EXPECT_EQ(p.spawn.owner_team, 2);
    EXPECT_EQ(p.spawn.weapon, k_round_weapon);
    EXPECT_EQ(p.spawn.spawn_timestamp, tickAt(k_fire_tick));
    expectSamePoint(at(0, 0, 0), p.spawn.origin);
    expectSamePoint(at(2000, 0, 0), p.live.position);
    expectSamePoint(p.live.position, p.live.prev_position);
    // (4000 mm - 0) over 4 ticks.
    ExactSpeed const vx = ExactSpeed{(4000 * 1'000'000'000LL) / (4 * k_physics_tick_ns) * (mm / s)};
    EXPECT_QUANTITY_EQ(vx, p.live.velocity.x);
    EXPECT_QUANTITY_EQ(ExactSpeed{0 * (mm / s)}, p.live.velocity.y);
    EXPECT_QUANTITY_EQ(ExactSpeed{0 * (mm / s)}, p.live.velocity.z);
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_free);
    EXPECT_FALSE(p.live.should_despawn);
}

TEST(ReplayRoundQueueGhostTest, AtItsEndADespawningCopyAtTheEndIsAppendedOnce) {
    ReplayRoundQueue q = roundQueue();
    WorldState w = emptyWorldAtTick(k_end_tick);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    EXPECT_EQ(w.projectiles[0].spawn.id, 7u);
    expectSamePoint(at(4000, 0, 0), w.projectiles[0].live.position);
    expectSamePoint(at(4000, 0, 0), w.projectiles[0].live.prev_position);
    expectSamePoint(at(0, 0, 0), w.projectiles[0].spawn.origin);
    EXPECT_TRUE(w.projectiles[0].live.should_despawn);

    WorldState again = emptyWorldAtTick(k_end_tick);
    q.applyGhosts(&again, nullptr);
    EXPECT_TRUE(again.projectiles.empty()) << "the same tick again";
    WorldState later = emptyWorldAt(
        tickFromNanos((k_end_tick * k_physics_tick_ns) + k_replay_round_end_window_ns - 1));
    q.applyGhosts(&later, nullptr);
    EXPECT_TRUE(later.projectiles.empty()) << "later within the window";
}

TEST(ReplayRoundQueueGhostTest, AFirstFrameAtOrPastTheEndWindowShowsNothing) {
    ReplayRoundQueue q = roundQueue();
    WorldState w = emptyWorldAt(
        tickFromNanos((k_end_tick * k_physics_tick_ns) + k_replay_round_end_window_ns));
    q.applyGhosts(&w, nullptr);
    EXPECT_TRUE(w.projectiles.empty());
}

TEST(ReplayRoundQueueGhostTest, InFlightUnderAnEndAnchorAWorldHoldingTheRoundIsLeftAlone) {
    ReplayRoundQueue q = roundQueue();
    for (std::int64_t x : {k_fire_tick, std::int64_t{12}, k_end_tick - 1}) {
        WorldState w = worldHoldingAt(7, x);
        w.projectiles[0].live.position = at(55, 66, 77);
        q.applyGhosts(&w, nullptr);
        ASSERT_EQ(w.projectiles.size(), 1u) << x;
        expectSamePoint(at(55, 66, 77), w.projectiles[0].live.position);
    }
}

TEST(ReplayRoundQueueGhostTest, WithinTheEndWindowAWorldHoldingTheRoundIsLeftAlone) {
    ReplayRoundQueue q = roundQueue();
    WorldState w = worldHoldingAt(7, k_end_tick);
    w.projectiles[0].live.position = at(3900, 0, 0);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    expectSamePoint(at(3900, 0, 0), w.projectiles[0].live.position);
    EXPECT_FALSE(w.projectiles[0].live.should_despawn);
}

TEST(ReplayRoundQueueGhostTest, AnEndNotAfterItsFireIsNoAnchor) {
    for (std::int64_t const te : {k_fire_tick, k_fire_tick - 1}) {
        ReplayRoundQueue q;
        std::vector<NetGameEvent> const batch{roundFire(7, k_fire_tick, at(0, 0, 0)),
                                              roundEnd(7, te, at(4000, 0, 0))};
        q.addEvents(batch, {});
        for (std::int64_t x : {k_fire_tick, k_fire_tick + 1}) {
            WorldState w = emptyWorldAtTick(x);
            q.applyGhosts(&w, nullptr);
            EXPECT_TRUE(w.projectiles.empty()) << "end " << te << " frame " << x;
        }
    }
}

TEST(ReplayRoundQueueGhostTest, AnEndBeforeItsFireLeavesTheRoundOpenForALaterEnd) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{roundFire(7, k_fire_tick, at(0, 0, 0)),
                                          roundEnd(7, k_fire_tick - 2, at(-50, 0, 0)),
                                          roundEnd(7, k_end_tick, at(4000, 0, 0))};
    q.addEvents(batch, {});
    WorldState w = emptyWorldAtTick(12);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    expectSamePoint(at(2000, 0, 0), w.projectiles[0].live.position);
}

TEST(ReplayRoundQueueGhostTest, AnExplosionEndsARoundLikeADespawn) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{
        roundFire(7, k_fire_tick, at(0, 0, 0)),
        roundEnd(7, k_end_tick, at(4000, 0, 0), NetEventKind::k_explosion)};
    q.addEvents(batch, {});
    WorldState w = emptyWorldAtTick(12);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    expectSamePoint(at(2000, 0, 0), w.projectiles[0].live.position);
}

TEST(ReplayRoundQueueGhostTest, ASightingAnchorPutsOneCopyOnTheChordToTheSighting) {
    ReplayRoundQueue q = roundQueue(/*with_end=*/false);
    replay::RoundSightings const s = sightedAt(7, k_fire_tick, 13, at(3000, 300, -600));
    WorldState w = worldHoldingAt(7, 11);  // a copy the world already holds is replaced
    w.projectiles.push_back(w.projectiles[0]);
    w.projectiles[0].live.position = at(77, 77, 77);
    q.applyGhosts(&w, &s);
    std::vector<ProjectileState const*> const r = withId(w, 7);
    ASSERT_EQ(r.size(), 1u);
    expectSamePoint(at(1000, 100, -200), r[0]->live.position);
    EXPECT_EQ(r[0]->spawn.spawn_timestamp, tickAt(k_fire_tick));
    expectSamePoint(at(0, 0, 0), r[0]->spawn.origin);
}

TEST(ReplayRoundQueueGhostTest, FromTheSightingOnTheWorldIsUnchangedEvenWithAnEnd) {
    ReplayRoundQueue q = roundQueue();
    replay::RoundSightings const s = sightedAt(7, k_fire_tick, 12, at(2000, 0, 0));
    for (std::int64_t x : {std::int64_t{12}, k_end_tick}) {
        WorldState w = emptyWorldAtTick(x);
        q.applyGhosts(&w, &s);
        EXPECT_TRUE(w.projectiles.empty()) << x;
    }
}

TEST(ReplayRoundQueueGhostTest, TheSightingWinsOverTheEnd) {
    ReplayRoundQueue q = roundQueue();
    replay::RoundSightings const s = sightedAt(7, k_fire_tick, 12, at(0, 800, 0));
    WorldState w = emptyWorldAtTick(11);
    q.applyGhosts(&w, &s);
    ASSERT_EQ(w.projectiles.size(), 1u);
    expectSamePoint(at(0, 400, 0), w.projectiles[0].live.position);
}

TEST(ReplayRoundQueueGhostTest, ASightingNotAfterTheFireFallsBackToTheEnd) {
    ReplayRoundQueue q = roundQueue();
    // A world spawn stamp earlier than the fire: the sighting's tick is the fire tick.
    replay::RoundSightings const s = sightedAt(7, k_fire_tick - 3, k_fire_tick, at(0, 800, 0));
    ASSERT_TRUE(s.find(7).has_value());
    WorldState w = emptyWorldAtTick(12);
    q.applyGhosts(&w, &s);
    ASSERT_EQ(w.projectiles.size(), 1u);
    expectSamePoint(at(2000, 0, 0), w.projectiles[0].live.position);
}

TEST(ReplayRoundQueueGhostTest, AnAnchorOneSpanAfterTheFireFillsAndOneNanosecondMoreDoesNot) {
    std::int64_t const t0_ns = k_fire_tick * k_physics_tick_ns;
    std::int64_t const span_ns = replay::k_backfill_max_span_ticks * k_physics_tick_ns;
    for (std::int64_t const extra : {std::int64_t{0}, std::int64_t{1}}) {
        ReplayRoundQueue q;
        NetGameEvent e = roundEnd(7, 0, at(4000, 0, 0));
        e.tick = tickFromNanos(t0_ns + span_ns + extra);
        std::vector<NetGameEvent> const batch{roundFire(7, k_fire_tick, at(0, 0, 0)), e};
        q.addEvents(batch, {});
        WorldState w = emptyWorldAtTick(k_fire_tick + 1);
        q.applyGhosts(&w, nullptr);
        EXPECT_EQ(w.projectiles.size(), extra == 0 ? 1u : 0u) << extra;
    }
}

TEST(ReplayRoundQueueGhostTest, BeamNoneAndFlagFiresAreNeverGhosted) {
    weapon::WeaponType const flag = weaponFiring(weapon::ProjectileType::k_flag);
    ASSERT_NE(flag, weapon::WeaponType::k_none) << "no weapon throws a flag";
    for (weapon::WeaponType const w : {beamWeapon(), weapon::WeaponType::k_none, flag}) {
        ReplayRoundQueue q;
        std::vector<NetGameEvent> const batch{
            fire(7, k_fire_tick, at(0, 0, 0), 3, w),
            end(7, k_end_tick, at(4000, 0, 0), NetEventKind::k_despawn, 3, w)};
        q.addEvents(batch, {});
        for (std::int64_t x : {k_fire_tick, std::int64_t{12}, k_end_tick}) {
            WorldState world = emptyWorldAtTick(x);
            q.applyGhosts(&world, nullptr);
            EXPECT_TRUE(world.projectiles.empty()) << static_cast<int>(w) << " at " << x;
        }
    }
}

TEST(ReplayRoundQueueGhostTest, ABeamFireStillFollowsTheBeamRule) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{fire(7, k_fire_tick, at(0, 0, 0)),
                                          end(7, k_end_tick, at(4000, 0, 0))};
    q.addEvents(batch, {});
    WorldState w = emptyWorldAtTick(12);
    q.applyGhosts(&w, nullptr);
    EXPECT_TRUE(w.projectiles.empty());
    EXPECT_EQ(q.takeDue(tickAt(k_end_tick)).size(), 1u);
}

TEST(ReplayRoundQueueGhostTest, ASecondFireWithTheSameIdDoesNotMoveTheFirst) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{roundFire(7, k_fire_tick, at(0, 0, 0)),
                                          roundFire(7, k_fire_tick + 1, at(900, 900, 900)),
                                          roundEnd(7, k_end_tick, at(4000, 0, 0))};
    q.addEvents(batch, {});
    WorldState w = emptyWorldAtTick(k_fire_tick);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    expectSamePoint(at(0, 0, 0), w.projectiles[0].spawn.origin);
    expectSamePoint(at(0, 0, 0), w.projectiles[0].live.position);
}

TEST(ReplayRoundQueueGhostTest, AnEndReadBeforeItsFireEndsTheRound) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const ends{roundEnd(7, k_end_tick, at(4000, 0, 0))};
    std::vector<NetGameEvent> const fires{roundFire(7, k_fire_tick, at(0, 0, 0))};
    q.addEvents(ends, {});
    q.addEvents(fires, {});
    WorldState w = emptyWorldAtTick(12);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    expectSamePoint(at(2000, 0, 0), w.projectiles[0].live.position);
}

TEST(ReplayRoundQueueGhostTest, EndThenFireGivesTheGhostsOfFireThenEnd) {
    std::vector<PlayerState> const agents{agent(3, 2)};
    for (NetEventKind const kind : {NetEventKind::k_despawn, NetEventKind::k_explosion}) {
        std::vector<NetGameEvent> const swapped{roundEnd(7, k_end_tick, at(4000, 0, 0), kind),
                                                roundFire(7, k_fire_tick, at(0, 0, 0))};
        ReplayRoundQueue one_call;
        one_call.addEvents(swapped, agents);
        ReplayRoundQueue two_calls;
        two_calls.addEvents({swapped.data(), 1}, agents);
        two_calls.addEvents({swapped.data() + 1, 1}, agents);
        for (ReplayRoundQueue* q : {&one_call, &two_calls}) {
            ReplayRoundQueue in_order = roundQueue();
            for (std::int64_t x = k_fire_tick - 1; x <= k_end_tick + 1; ++x) {
                SCOPED_TRACE(x);
                WorldState expected = emptyWorldAtTick(x);
                in_order.applyGhosts(&expected, nullptr);
                WorldState got = emptyWorldAtTick(x);
                q->applyGhosts(&got, nullptr);
                ASSERT_EQ(got.projectiles.size(), expected.projectiles.size());
                if (expected.projectiles.empty()) continue;
                ProjectileState const& a = got.projectiles[0];
                ProjectileState const& b = expected.projectiles[0];
                EXPECT_EQ(a.spawn.id, b.spawn.id);
                EXPECT_EQ(a.spawn.owner_team, b.spawn.owner_team);
                EXPECT_EQ(a.live.should_despawn, b.live.should_despawn);
                expectSamePoint(b.live.position, a.live.position);
            }
        }
    }
}

TEST(ReplayRoundQueueGhostTest, AnEndRelativeToItsLaunchGivesTheGhostsOfTheAbsoluteEnd) {
    std::vector<PlayerState> const agents{agent(3, 2)};
    NetGameEvent const fired = roundFire(7, k_fire_tick, at(0, 0, 0));
    NetGameEvent const ended =
        testing::relativeToLaunch(roundEnd(7, k_end_tick, at(4000, 0, 0)), fired);
    for (std::vector<NetGameEvent> const& batch :
         {std::vector<NetGameEvent>{fired, ended}, {ended, fired}}) {
        ReplayRoundQueue q;
        q.addEvents(batch, agents);
        ReplayRoundQueue absolute = roundQueue();
        for (std::int64_t x = k_fire_tick - 1; x <= k_end_tick + 1; ++x) {
            SCOPED_TRACE(x);
            WorldState expected = emptyWorldAtTick(x);
            absolute.applyGhosts(&expected, nullptr);
            WorldState got = emptyWorldAtTick(x);
            q.applyGhosts(&got, nullptr);
            ASSERT_EQ(got.projectiles.size(), expected.projectiles.size());
            if (expected.projectiles.empty()) continue;
            ProjectileLive const& a = got.projectiles[0].live;
            ProjectileLive const& b = expected.projectiles[0].live;
            EXPECT_EQ(a.should_despawn, b.should_despawn);
            expectSamePoint(b.position, a.position);
            EXPECT_QUANTITY_EQ(b.velocity.x, a.velocity.x);
        }
    }
}

TEST(ReplayRoundQueueGhostTest, AnEndWithoutAPlaceIsIgnoredAndALaterOneCounts) {
    NetGameEvent const fired = roundFire(7, k_fire_tick, at(0, 0, 0));
    NetGameEvent const lost = testing::withoutPlace(roundEnd(7, k_end_tick - 1, at(9, 9, 9)));
    for (std::vector<NetGameEvent> const& batch :
         {std::vector<NetGameEvent>{fired, lost}, {lost, fired}}) {
        ReplayRoundQueue q;
        q.addEvents(batch, {});
        WorldState open = emptyWorldAtTick(12);
        q.applyGhosts(&open, nullptr);
        EXPECT_TRUE(open.projectiles.empty()) << "no anchor yet";
        std::vector<NetGameEvent> const later{roundEnd(7, k_end_tick, at(4000, 0, 0))};
        q.addEvents(later, {});
        WorldState w = emptyWorldAtTick(12);
        q.applyGhosts(&w, nullptr);
        ASSERT_EQ(w.projectiles.size(), 1u);
        expectSamePoint(at(2000, 0, 0), w.projectiles[0].live.position);
    }
}

TEST(ReplayRoundQueueGhostTest, AKeptEndOlderThanItsFireLeavesTheRoundOpen) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const early{roundEnd(7, k_fire_tick - 1, at(-50, 0, 0)),
                                          roundFire(7, k_fire_tick, at(0, 0, 0))};
    q.addEvents(early, {});
    WorldState open = emptyWorldAtTick(12);
    q.applyGhosts(&open, nullptr);
    EXPECT_TRUE(open.projectiles.empty()) << "no anchor yet";

    std::vector<NetGameEvent> const later{roundEnd(7, k_end_tick, at(4000, 0, 0))};
    q.addEvents(later, {});
    WorldState w = emptyWorldAtTick(12);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    expectSamePoint(at(2000, 0, 0), w.projectiles[0].live.position);
}

TEST(ReplayRoundQueueGhostTest, OnlyTheFirstOfTwoEndsAroundTheFireCounts) {
    NetGameEvent const first = roundEnd(7, k_end_tick, at(4000, 0, 0), NetEventKind::k_explosion);
    NetGameEvent const second = roundEnd(7, k_end_tick + 4, at(0, 9000, 0));
    NetGameEvent const fired = roundFire(7, k_fire_tick, at(0, 0, 0));
    for (std::vector<NetGameEvent> const& batch :
         {std::vector<NetGameEvent>{first, second, fired}, {first, fired, second}}) {
        ReplayRoundQueue q;
        q.addEvents(batch, {});
        WorldState w = emptyWorldAtTick(12);
        q.applyGhosts(&w, nullptr);
        ASSERT_EQ(w.projectiles.size(), 1u);
        expectSamePoint(at(2000, 0, 0), w.projectiles[0].live.position);
    }
}

TEST(ReplayRoundQueueGhostTest, ASecondEndIsIgnored) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{roundFire(7, k_fire_tick, at(0, 0, 0)),
                                          roundEnd(7, k_end_tick, at(4000, 0, 0)),
                                          roundEnd(7, k_end_tick + 4, at(0, 9000, 0))};
    q.addEvents(batch, {});
    WorldState w = emptyWorldAtTick(12);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 1u);
    expectSamePoint(at(2000, 0, 0), w.projectiles[0].live.position);
}

TEST(ReplayRoundQueueGhostTest, TheOwnerTeamComesFromTheAgentsOrIsZero) {
    std::vector<PlayerState> const with_owner{agent(1, 1), agent(3, 2)};
    std::vector<PlayerState> const without_owner{agent(1, 1)};
    for (bool const present : {true, false}) {
        ReplayRoundQueue q;
        std::vector<NetGameEvent> const batch{roundFire(7, k_fire_tick, at(0, 0, 0), 3),
                                              roundEnd(7, k_end_tick, at(4000, 0, 0))};
        q.addEvents(batch, present ? with_owner : without_owner);
        WorldState w = emptyWorldAtTick(12);
        q.applyGhosts(&w, nullptr);
        ASSERT_EQ(w.projectiles.size(), 1u);
        EXPECT_EQ(w.projectiles[0].spawn.owner, 3u);
        EXPECT_EQ(w.projectiles[0].spawn.owner_team, present ? 2 : 0);
    }
}

TEST(ReplayRoundQueueGhostTest, SeveralGhostsFollowTheWorldsProjectilesInAscendingId) {
    ReplayRoundQueue q;
    std::vector<NetGameEvent> const batch{
        roundFire(9, k_fire_tick, at(0, 0, 0)), roundFire(4, k_fire_tick, at(0, 0, 0)),
        roundEnd(9, k_end_tick, at(4000, 0, 0)), roundEnd(4, k_end_tick, at(0, 4000, 0))};
    q.addEvents(batch, {});
    WorldState w = worldHoldingAt(100, 12);
    q.applyGhosts(&w, nullptr);
    ASSERT_EQ(w.projectiles.size(), 3u);
    EXPECT_EQ(w.projectiles[0].spawn.id, 100u);
    EXPECT_EQ(w.projectiles[1].spawn.id, 4u);
    EXPECT_EQ(w.projectiles[2].spawn.id, 9u);
}

TEST(ReplayRoundQueueGhostTest, AfterResetNothingIsGhostedUntilNewEvents) {
    ReplayRoundQueue q = roundQueue();
    q.reset();
    WorldState w = emptyWorldAtTick(12);
    q.applyGhosts(&w, nullptr);
    EXPECT_TRUE(w.projectiles.empty());

    std::vector<NetGameEvent> const batch{roundFire(7, k_fire_tick, at(0, 0, 0)),
                                          roundEnd(7, k_end_tick, at(4000, 0, 0))};
    q.addEvents(batch, {});
    WorldState again = emptyWorldAtTick(12);
    q.applyGhosts(&again, nullptr);
    EXPECT_EQ(again.projectiles.size(), 1u);
}

TEST(ReplayRoundQueueGhostTest, NothingElseInTheWorldChanges) {
    ReplayRoundQueue q = roundQueue();
    WorldState w = worldHoldingAt(100, 12);
    w.agents = {agent(3, 2)};
    q.applyGhosts(&w, nullptr);
    EXPECT_EQ(w.tick, tickAt(12));
    ASSERT_EQ(w.agents.size(), 1u);
    EXPECT_EQ(w.agents[0].spawn.agent_id, 3u);
    ASSERT_EQ(w.projectiles.size(), 2u);
    EXPECT_EQ(w.projectiles[0].spawn.id, 100u);
}

}  // namespace
}  // namespace unbound
