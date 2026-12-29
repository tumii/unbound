/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/stats.hpp"
#include "unbound/state/world.hpp"

// On which ticks GameHost repeats each convergent kind to a live joiner and to the record feed
// (k_roster_rebroadcast_ticks and its two offsets), over the loopback link. What a delayed joiner
// gets is in game_host_delay_stream_test.cc.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Ticks = std::vector<std::uint64_t>;

constexpr std::uint64_t k_period = k_roster_rebroadcast_ticks;
constexpr int k_snapshot_period = 5;

// The ticks in (from, to] whose count is `offset` past a multiple of the period.
Ticks ticksAt(std::uint64_t offset, std::uint64_t from, std::uint64_t to) {
    Ticks out;
    for (std::uint64_t t = from + 1; t <= to; ++t) {
        if (t % k_period == offset) out.push_back(t);
    }
    return out;
}

// A live match of the ego and one joiner in which nobody moves. `ticks` is the host's count since
// construction.
struct Rig {
    LoopbackLink link;
    GameHost host;
    ReliableStream stream;
    std::uint64_t joiner_id = k_unspawned_agent_id;
    std::uint64_t ticks = 0;
    // Per kind, the tick of every datagram the joiner got and of every one the record feed got.
    std::map<MessageType, Ticks> got;
    std::map<MessageType, Ticks> fed;

    Rig()
        : host(
              makeFlatMap(), egoWorld(), &link.server(),
              [](Loadout const& loadout, double x, double y) {
                  return makeAgent(x, y, 0, loadout.suit);
              },
              256, k_snapshot_period) {
        host.setLocalIdentity(AgentIdentity{.name = "hosty"});
        ModeRules rules = rulesFor(ModeKind::k_tdm);
        rules.warmup_s = 1;
        host.setModeRules(rules);
        EXPECT_TRUE(host.requestLocalTeam(1)) << "setup";
        host.respawnLocal(makeAgent(0.0, 0.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
        link.client().send(encodeHello());
        run(3);
        link.client().send(encodePlayerInfo(AgentIdentity{.name = "joiny"}));
        stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
        run(3);
        link.client().send(
            encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 9000, 0}));
        run(3);
        EXPECT_NE(joiner_id, k_unspawned_agent_id) << "setup: the joiner never spawned";
        for (int t = 0; t < 1000 && host.match().phase != MatchPhase::k_live; ++t) {
            if (!host.match().ready_forced) host.forceReady(k_ego_agent_id);
            step();
        }
        EXPECT_EQ(host.match().phase, MatchPhase::k_live) << "setup: the match never went live";
        run(20);
        host.setRecordFeed(true);
        clear();
    }

    static WorldState egoWorld() {
        WorldState w;
        w.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
        return w;
    }

    void clear() {
        got.clear();
        fed.clear();
        (void)host.takeRecordFeed();
    }

    // One host tick. The joiner pings, so it is not released as silent.
    void step() {
        for (Bytes& out : stream.drainOutgoing(static_cast<std::int64_t>(ticks) + 1)) {
            link.client().send(std::move(out));
        }
        link.client().send(encodePing(static_cast<std::int64_t>(ticks)));
        link.advance();
        host.poll();
        host.tick();
        ++ticks;
        link.advance();
        std::vector<Bytes> messages;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &messages);
        for (Bytes const& m : messages) {
            got[messageType(m)].push_back(ticks);
            if (messageType(m) == MessageType::k_welcome) joiner_id = decodeWelcomeAgentId(m);
        }
        for (Bytes const& m : host.takeRecordFeed()) fed[messageType(m)].push_back(ticks);
    }
    void run(std::uint64_t count) {
        for (std::uint64_t t = 0; t < count; ++t) step();
    }
    // Steps until the next tick's count is `offset` past a multiple of the period.
    void alignNextTick(std::uint64_t offset) {
        while ((ticks + 1) % k_period != offset) step();
    }
};

// The kinds that go out on the multiples of the period, as the joiner gets them.
constexpr std::pair<MessageType, MessageType> k_common_kinds[] = {
    // {to a peer, to the record feed}
    {MessageType::k_spectators, MessageType::k_spectators},
    {MessageType::k_spawn_markers_batch, MessageType::k_spawn_markers},
    {MessageType::k_session_info, MessageType::k_session_info},
    {MessageType::k_match_state, MessageType::k_match_state},
    {MessageType::k_sim_rules, MessageType::k_sim_rules}};

// Two rows of the stats and of the roster fit one datagram, so a send is one datagram.
TEST(GameHostBroadcastTicksTest, WithNothingChangingEveryKindComesOnItsOwnTicksAlone) {
    Rig rig;
    std::uint64_t const from = rig.ticks;
    rig.run(3 * k_period);
    std::uint64_t const to = rig.ticks;

    Ticks const stats = ticksAt(k_stats_broadcast_offset_ticks, from, to);
    Ticks const roster = ticksAt(k_roster_broadcast_offset_ticks, from, to);
    EXPECT_EQ(rig.got[MessageType::k_stats_batch], stats);
    EXPECT_EQ(rig.fed[MessageType::k_stats], stats);
    EXPECT_EQ(rig.got[MessageType::k_roster_batch], roster);
    EXPECT_EQ(rig.fed[MessageType::k_roster], roster);
    for (auto const& [to_peer, to_feed] : k_common_kinds) {
        SCOPED_TRACE(static_cast<int>(to_peer));
        EXPECT_EQ(rig.got[to_peer], ticksAt(0, from, to));
        EXPECT_EQ(rig.fed[to_feed], ticksAt(0, from, to));
    }
}

// The offsets count from construction, so the first period already has them.
TEST(GameHostBroadcastTicksTest, TheFirstRepeatsComeOnTheTicksWithThoseCounts) {
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), Rig::egoWorld(), &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256,
        k_snapshot_period);
    host.tick();  // what the first tick finds changed goes out with it
    host.setRecordFeed(true);
    (void)host.takeRecordFeed();
    std::map<MessageType, Ticks> fed;
    for (std::uint64_t t = 2; t <= k_period; ++t) {
        host.tick();
        for (Bytes const& m : host.takeRecordFeed()) fed[messageType(m)].push_back(t);
    }
    EXPECT_EQ(fed[MessageType::k_stats], (Ticks{k_stats_broadcast_offset_ticks}));
    EXPECT_EQ(fed[MessageType::k_roster], (Ticks{k_roster_broadcast_offset_ticks}));
    EXPECT_EQ(fed[MessageType::k_session_info], (Ticks{k_period}));
}

TEST(GameHostBroadcastTicksTest, NoSnapshotLeavesOnATickThatRepeatsTheStatsOrTheRoster) {
    Rig rig;
    rig.run(2 * k_period);
    Ticks const& snapshots = rig.got[MessageType::k_snapshot_part];
    ASSERT_FALSE(snapshots.empty());
    for (std::uint64_t const t : snapshots) {
        EXPECT_NE(t % k_period, k_stats_broadcast_offset_ticks) << "tick " << t;
        EXPECT_NE(t % k_period, k_roster_broadcast_offset_ticks) << "tick " << t;
    }
}

// The ticks a change may fall on: each kind's own and one that repeats nothing.
constexpr std::uint64_t k_change_offsets[] = {0, 1, k_stats_broadcast_offset_ticks,
                                              k_roster_broadcast_offset_ticks};

// `change`, then every tick of the period that starts with the one after it: `kind` goes out on
// that tick and on its own repeat tick, one send each.
template <typename Change>
void expectSentAtOnceAndOnItsTick(std::uint64_t repeat_offset, MessageType to_peer,
                                  MessageType to_feed, Change const& change) {
    static_assert(1 != k_stats_broadcast_offset_ticks && 1 != k_roster_broadcast_offset_ticks);
    for (std::uint64_t const offset : k_change_offsets) {
        SCOPED_TRACE(offset);
        Rig rig;
        rig.alignNextTick(offset);
        rig.clear();
        std::uint64_t const before = rig.ticks;
        change(rig);
        rig.run(k_period);
        std::set<std::uint64_t> expected = {before + 1};
        for (std::uint64_t const t : ticksAt(repeat_offset, before, rig.ticks)) expected.insert(t);
        EXPECT_EQ(rig.got[to_peer], Ticks(expected.begin(), expected.end()));
        EXPECT_EQ(rig.fed[to_feed], Ticks(expected.begin(), expected.end()));
    }
}

TEST(GameHostBroadcastTicksTest, AChangedRosterGoesOutOnTheNextTickAndOnItsOwn) {
    expectSentAtOnceAndOnItsTick(
        k_roster_broadcast_offset_ticks, MessageType::k_roster_batch, MessageType::k_roster,
        [](Rig& rig) { rig.host.setLocalIdentity(AgentIdentity{.name = "renamed"}); });
}

TEST(GameHostBroadcastTicksTest, StagedStatsGoOutOnTheNextTickAndOnTheirOwn) {
    expectSentAtOnceAndOnItsTick(
        k_stats_broadcast_offset_ticks, MessageType::k_stats_batch, MessageType::k_stats,
        [](Rig& rig) {
            PlayerStats stats;
            stats.kills = 3;
            ASSERT_TRUE(rig.host.stageAgentStats(rig.joiner_id, stats, std::nullopt));
        });
}

}  // namespace
}  // namespace unbound
