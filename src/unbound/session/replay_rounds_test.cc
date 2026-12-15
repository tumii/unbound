/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/replay_rounds.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/net/game_events.hpp"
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

}  // namespace
}  // namespace unbound
