/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/round_launches.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/launch_offset.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// RoundLaunches: which despawns go out relative to their round's fire, and how long a fire is
// remembered.
namespace unbound {
namespace {

constexpr std::uint64_t k_round = 7;
constexpr std::uint64_t k_other = 8;

// Far from the origin, so that a round's end on its line is shorter relative to its launch.
Vec3Point<ExactLength> muzzle() {
    return Vec3Point<ExactLength>{200'000 * mm, 300'000 * mm, 400'000 * mm};
}

NetGameEvent eventOf(NetEventKind kind, std::uint64_t id, std::int64_t tick,
                     Vec3Point<ExactLength> const& position) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickFromNanos(tick * k_physics_tick_ns);
    e.owner = 3;
    e.projectile_id = id;
    e.weapon = weapon::WeaponType::k_pistol;
    e.position = position;
    return e;
}

// A round fired along x at 500 m/s, 5 m a tick.
NetGameEvent fireOf(std::uint64_t id, std::int64_t tick) {
    NetGameEvent e = eventOf(NetEventKind::k_fire, id, tick, muzzle());
    e.velocity.x = 500'000 * (mm / s);
    return e;
}

// The place on the line of a round `ticks` steps after its launch.
Vec3Point<ExactLength> onTheLine(std::int64_t ticks) {
    return muzzle() + Vec3<ExactLength>{5'000 * ticks * mm, 0 * mm, 0 * mm};
}

std::vector<ProjectileState> roundsWith(std::vector<std::uint64_t> const& ids) {
    std::vector<ProjectileState> rounds;
    for (std::uint64_t const id : ids) {
        ProjectileState p;
        p.spawn.id = id;
        rounds.push_back(p);
    }
    return rounds;
}

void expectSamePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

// `sent` is `end` relative to `fire`: its position is zeroed and endPosition gives it back.
void expectRelative(NetGameEvent const& sent, NetGameEvent const& end, NetGameEvent const& fire) {
    ASSERT_TRUE(sent.from_launch.has_value());
    expectSamePoint(sent.position, Vec3Point<ExactLength>{});
    std::optional<Vec3Point<ExactLength>> const place = endPosition(sent, fire);
    ASSERT_TRUE(place.has_value());
    expectSamePoint(*place, end.position);
    EXPECT_EQ(sent.kind, end.kind);
    EXPECT_EQ(sent.tick, end.tick);
    EXPECT_EQ(sent.owner, end.owner);
    EXPECT_EQ(sent.projectile_id, end.projectile_id);
    EXPECT_EQ(sent.weapon, end.weapon);
}

void expectUnchanged(NetGameEvent const& sent, NetGameEvent const& event) {
    EXPECT_FALSE(sent.from_launch.has_value());
    EXPECT_EQ(sent.kind, event.kind);
    EXPECT_EQ(sent.tick, event.tick);
    EXPECT_EQ(sent.projectile_id, event.projectile_id);
    expectSamePoint(sent.position, event.position);
    EXPECT_QUANTITY_EQ(sent.velocity.x, event.velocity.x);
}

TEST(RoundLaunchesTest, AFireAndItsEndInOneCallGiveARelativeEnd) {
    RoundLaunches launches;
    NetGameEvent const fire = fireOf(k_round, 10);
    NetGameEvent const end = eventOf(NetEventKind::k_despawn, k_round, 10, onTheLine(1));
    std::vector<NetGameEvent> const sent = launches.withLaunchOffsets({fire, end}, {});
    ASSERT_EQ(sent.size(), 2U);
    expectUnchanged(sent[0], fire);
    expectRelative(sent[1], end, fire);
    EXPECT_EQ(launches.size(), 0U) << "the round is no longer in the world";
}

TEST(RoundLaunchesTest, AnEndCallsAfterItsFireIsRelative) {
    RoundLaunches launches;
    NetGameEvent const fire = fireOf(k_round, 10);
    (void)launches.withLaunchOffsets({fire}, roundsWith({k_round}));
    EXPECT_TRUE(launches.withLaunchOffsets({}, roundsWith({k_round})).empty());
    NetGameEvent const end = eventOf(NetEventKind::k_despawn, k_round, 12, onTheLine(3));
    std::vector<NetGameEvent> const sent = launches.withLaunchOffsets({end}, {});
    ASSERT_EQ(sent.size(), 1U);
    expectRelative(sent[0], end, fire);
}

TEST(RoundLaunchesTest, AnEndWithoutARememberedFireStaysAbsolute) {
    RoundLaunches launches;
    (void)launches.withLaunchOffsets({fireOf(k_other, 10)}, roundsWith({k_other}));
    NetGameEvent const end = eventOf(NetEventKind::k_despawn, k_round, 12, onTheLine(3));
    std::vector<NetGameEvent> const sent = launches.withLaunchOffsets({end}, roundsWith({k_other}));
    ASSERT_EQ(sent.size(), 1U);
    expectUnchanged(sent[0], end);
}

// The call of tick 11, with the fire of k_other, is left out; k_other flies on in the world.
TEST(RoundLaunchesTest, AFireOfATickLeftOutIsNotRememberedAndItsEndStaysAbsolute) {
    RoundLaunches launches;
    NetGameEvent const fire = fireOf(k_round, 10);
    (void)launches.withLaunchOffsets({fire}, roundsWith({k_round}));
    (void)launches.withLaunchOffsets({}, roundsWith({k_round, k_other}));
    EXPECT_EQ(launches.size(), 1U);
    NetGameEvent const end = eventOf(NetEventKind::k_despawn, k_round, 13, onTheLine(4));
    NetGameEvent const other_end = eventOf(NetEventKind::k_despawn, k_other, 13, onTheLine(3));
    std::vector<NetGameEvent> const sent = launches.withLaunchOffsets({end, other_end}, {});
    ASSERT_EQ(sent.size(), 2U);
    expectRelative(sent[0], end, fire);
    expectUnchanged(sent[1], other_end);
}

TEST(RoundLaunchesTest, AnEndNoOffsetCanShortenStaysAbsolute) {
    RoundLaunches launches;
    NetGameEvent const end =
        eventOf(NetEventKind::k_despawn, k_round, 10, Vec3Point<ExactLength>{});
    ASSERT_FALSE(launchOffset(end, fireOf(k_round, 10)).has_value()) << "test setup";
    std::vector<NetGameEvent> const sent =
        launches.withLaunchOffsets({fireOf(k_round, 10), end}, {});
    ASSERT_EQ(sent.size(), 2U);
    expectUnchanged(sent[1], end);
}

TEST(RoundLaunchesTest, ADespawnBehindItsOwnExplosionStaysAbsolute) {
    RoundLaunches launches;
    NetGameEvent const fire = fireOf(k_round, 10);
    NetGameEvent const other_fire = fireOf(k_other, 10);
    (void)launches.withLaunchOffsets({fire, other_fire}, roundsWith({k_round, k_other}));
    NetGameEvent const blast = eventOf(NetEventKind::k_explosion, k_round, 11, onTheLine(2));
    NetGameEvent const end = eventOf(NetEventKind::k_despawn, k_round, 11, onTheLine(2));
    NetGameEvent const mine_blast = eventOf(NetEventKind::k_explosion, 99, 11, onTheLine(2));
    NetGameEvent const other_end = eventOf(NetEventKind::k_despawn, k_other, 11, onTheLine(2));
    std::vector<NetGameEvent> const sent =
        launches.withLaunchOffsets({blast, end, mine_blast, other_end}, {});
    ASSERT_EQ(sent.size(), 4U);
    expectUnchanged(sent[0], blast);
    expectUnchanged(sent[1], end);
    expectUnchanged(sent[2], mine_blast);
    expectRelative(sent[3], other_end, other_fire);
}

TEST(RoundLaunchesTest, ALaterFireOfTheSameIdReplacesTheEarlier) {
    RoundLaunches launches;
    (void)launches.withLaunchOffsets({fireOf(k_round, 10)}, roundsWith({k_round}));
    NetGameEvent const later = fireOf(k_round, 20);
    (void)launches.withLaunchOffsets({later}, roundsWith({k_round}));
    EXPECT_EQ(launches.size(), 1U);
    NetGameEvent const end = eventOf(NetEventKind::k_despawn, k_round, 21, onTheLine(2));
    std::vector<NetGameEvent> const sent = launches.withLaunchOffsets({end}, {});
    ASSERT_EQ(sent.size(), 1U);
    expectRelative(sent[0], end, later);
}

TEST(RoundLaunchesTest, AFireIsRememberedWhileItsRoundIsInTheWorld) {
    RoundLaunches launches;
    EXPECT_EQ(launches.size(), 0U);
    (void)launches.withLaunchOffsets({fireOf(1, 10), fireOf(2, 10), fireOf(3, 10)},
                                     roundsWith({1, 2, 3, 50}));
    EXPECT_EQ(launches.size(), 3U) << "a round without a fire adds nothing";
    (void)launches.withLaunchOffsets({}, roundsWith({1, 3}));
    EXPECT_EQ(launches.size(), 2U);

    // Round 2 expired without an end event; one that names it later has no launch any more.
    NetGameEvent const end = eventOf(NetEventKind::k_despawn, 2, 12, onTheLine(3));
    std::vector<NetGameEvent> const sent = launches.withLaunchOffsets({end}, roundsWith({1, 3}));
    ASSERT_EQ(sent.size(), 1U);
    expectUnchanged(sent[0], end);
}

TEST(RoundLaunchesTest, ClearForgetsEveryLaunch) {
    RoundLaunches launches;
    (void)launches.withLaunchOffsets({fireOf(k_round, 10), fireOf(k_other, 10)},
                                     roundsWith({k_round, k_other}));
    ASSERT_EQ(launches.size(), 2U);
    launches.clear();
    EXPECT_EQ(launches.size(), 0U);
    NetGameEvent const end = eventOf(NetEventKind::k_despawn, k_round, 12, onTheLine(3));
    std::vector<NetGameEvent> const sent = launches.withLaunchOffsets({end}, {});
    ASSERT_EQ(sent.size(), 1U);
    expectUnchanged(sent[0], end);
}

TEST(RoundLaunchesTest, EveryOtherEventAndTheOrderAreUnchanged) {
    RoundLaunches launches;
    std::vector<NetGameEvent> events{fireOf(k_round, 10)};
    for (NetEventKind const kind : {NetEventKind::k_attach, NetEventKind::k_explosion,
                                    NetEventKind::k_bounce, NetEventKind::k_melee_swing}) {
        events.push_back(eventOf(kind, k_round, 10, onTheLine(1)));
    }
    std::vector<NetGameEvent> const sent =
        launches.withLaunchOffsets(events, roundsWith({k_round}));
    ASSERT_EQ(sent.size(), events.size());
    for (std::size_t i = 0; i < events.size(); ++i) expectUnchanged(sent[i], events[i]);
}

}  // namespace
}  // namespace unbound
