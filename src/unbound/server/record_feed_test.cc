/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/record_feed.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/launch_offset.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The shared record-feed builders: scoreboard rows and one tick's game-event datagrams.
namespace unbound {
namespace {

GameServer serverWith(std::vector<PlayerState> agents) {
    WorldState initial;
    initial.agents = std::move(agents);
    return GameServer(makeFlatMap(), std::move(initial), k_server_history_capacity);
}

// --- scoreEntries -------------------------------------------------------------------------

TEST(ScoreEntriesTest, AServerWithoutStatsRowsGivesNoRows) {
    GameServer const server = serverWith({});
    ASSERT_TRUE(server.stats().empty());
    EXPECT_TRUE(scoreEntries(server).empty());
}

TEST(ScoreEntriesTest, OneRowPerStatsEntryInItsOrderWithTheServersColumns) {
    GameServer server =
        serverWith({makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(3000.0, 0.0, 7)});
    server.setAgentName(7, "seven");
    for (int i = 0; i < 5; ++i) server.tick();
    ASSERT_FALSE(server.stats().empty()) << "test setup: the ticks made no stats rows";

    std::vector<ScoreEntryData> const rows = scoreEntries(server);

    ASSERT_EQ(rows.size(), server.stats().size());
    std::size_t i = 0;
    for (auto const& [id, stats] : server.stats()) {
        ScoreEntryData const& row = rows[i++];
        EXPECT_EQ(row.agent_id, id);
        EXPECT_EQ(row.score, server.scoreboardScore(id));
        EXPECT_EQ(row.team_id, server.teamOf(id));
        EXPECT_EQ(row.role, server.agentRole(id).value_or(PlayerRole::k_flex));
        EXPECT_EQ(row.name, server.nameOf(id));
        EXPECT_EQ(row.present, server.isPresent(id));
    }
}

TEST(ScoreEntriesTest, ADepartedPlayersRowIsNotPresent) {
    GameServer server =
        serverWith({makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(3000.0, 0.0, 7)});
    for (int i = 0; i < 3; ++i) server.tick();
    server.removeAgent(7);
    ASSERT_FALSE(server.isPresent(7)) << "test setup: the removed row must wait as departed";

    bool found = false;
    for (ScoreEntryData const& row : scoreEntries(server)) {
        if (row.agent_id != 7) continue;
        found = true;
        EXPECT_FALSE(row.present);
    }
    EXPECT_TRUE(found) << "the departed row must stay on the scoreboard";
}

TEST(ScoreEntriesTest, AnOverlongNameIsCutToTheWireMaximum) {
    GameServer server =
        serverWith({makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(3000.0, 0.0, 7)});
    std::string const long_name(k_max_player_name_bytes + 9, 'n');
    server.setAgentName(7, long_name);
    for (int i = 0; i < 3; ++i) server.tick();

    bool found = false;
    for (ScoreEntryData const& row : scoreEntries(server)) {
        if (row.agent_id != 7) continue;
        found = true;
        EXPECT_EQ(row.name, long_name.substr(0, k_max_player_name_bytes));
    }
    ASSERT_TRUE(found) << "test setup: agent 7 has no stats row";
}

TEST(ScoreEntriesTest, ANameAtTheWireMaximumIsKeptWhole) {
    GameServer server =
        serverWith({makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(3000.0, 0.0, 7)});
    std::string const name(k_max_player_name_bytes, 'm');
    server.setAgentName(7, name);
    for (int i = 0; i < 3; ++i) server.tick();

    for (ScoreEntryData const& row : scoreEntries(server)) {
        if (row.agent_id == 7) EXPECT_EQ(row.name, name);
    }
}

// --- recordedGameEventDatagrams ---------------------------------------------------------

FireEvent fire(std::uint64_t n) {
    FireEvent e;
    e.tick = tickFromNanos(100'000'000);
    e.owner = 3;
    e.projectile_id = n;
    return e;
}

BounceEvent bounce(std::uint64_t n) {
    BounceEvent e;
    e.tick = tickFromNanos(100'000'000);
    e.owner = 4;
    e.projectile_id = n;
    return e;
}

std::vector<NetGameEvent> decodedAll(std::vector<std::vector<std::byte>> const& datagrams) {
    std::vector<NetGameEvent> out;
    for (std::vector<std::byte> const& dg : datagrams) {
        std::vector<NetGameEvent> const batch = decodeGameEvents(dg);
        out.insert(out.end(), batch.begin(), batch.end());
    }
    return out;
}

TEST(RecordedGameEventDatagramsTest, NoEventsAndNoBouncesGiveNothing) {
    EXPECT_TRUE(recordedGameEventDatagrams(WorldStepEvents{}, 3).empty());
}

TEST(RecordedGameEventDatagramsTest, BouncesAloneGiveAMessage) {
    WorldStepEvents events;
    events.bounces = {bounce(1), bounce(2)};

    std::vector<std::vector<std::byte>> const datagrams = recordedGameEventDatagrams(events, 5);

    ASSERT_EQ(datagrams.size(), 1u);
    EXPECT_EQ(messageType(datagrams[0]), MessageType::k_game_events);
    std::vector<NetGameEvent> const decoded = decodeGameEvents(datagrams[0]);
    ASSERT_EQ(decoded.size(), 2u);
    EXPECT_EQ(decoded[0].kind, NetEventKind::k_bounce);
    EXPECT_EQ(decoded[0].projectile_id, 1u);
    EXPECT_EQ(decoded[1].projectile_id, 2u);
    EXPECT_EQ(decodeGameEventsMapGeneration(datagrams[0]), 5u);
}

TEST(RecordedGameEventDatagramsTest, AtTheMaximumOneMessageOneMoreGivesTwo) {
    WorldStepEvents events;
    for (std::uint64_t i = 0; i < k_max_game_events_per_message; ++i) {
        events.fires.push_back(fire(i + 1));
    }
    EXPECT_EQ(recordedGameEventDatagrams(events, 0).size(), 1u);

    events.fires.push_back(fire(k_max_game_events_per_message + 1));
    std::vector<std::vector<std::byte>> const datagrams = recordedGameEventDatagrams(events, 0);

    ASSERT_EQ(datagrams.size(), 2u);
    for (std::vector<std::byte> const& dg : datagrams) {
        std::size_t const n = decodeGameEvents(dg).size();
        EXPECT_GT(n, 0u);
        EXPECT_LE(n, k_max_game_events_per_message);
    }
    EXPECT_EQ(decodedAll(datagrams).size(), k_max_game_events_per_message + 1);
}

TEST(RecordedGameEventDatagramsTest, DecodingYieldsTheEventsThenTheBouncesAndTheGeneration) {
    WorldStepEvents events;
    events.fires = {fire(10), fire(11)};
    events.bounces = {bounce(20)};
    std::uint32_t const generation = 42;

    std::vector<std::vector<std::byte>> const datagrams =
        recordedGameEventDatagrams(events, generation);

    std::vector<NetGameEvent> expected = toNetEvents(events);
    std::vector<NetGameEvent> const bounces = bounceNetEvents(events.bounces);
    expected.insert(expected.end(), bounces.begin(), bounces.end());
    std::vector<NetGameEvent> const decoded = decodedAll(datagrams);
    ASSERT_EQ(decoded.size(), expected.size());
    for (std::size_t i = 0; i < decoded.size(); ++i) {
        EXPECT_EQ(decoded[i].kind, expected[i].kind) << i;
        EXPECT_EQ(decoded[i].owner, expected[i].owner) << i;
        EXPECT_EQ(decoded[i].projectile_id, expected[i].projectile_id) << i;
    }
    ASSERT_FALSE(datagrams.empty());
    for (std::vector<std::byte> const& dg : datagrams) {
        EXPECT_EQ(decodeGameEventsMapGeneration(dg), generation);
    }
}

// A round far out that ends on its launch line, which the live stream would send relative to it.
TEST(RecordedGameEventDatagramsTest, ARoundsEndIsAbsolute) {
    WorldStepEvents events;
    events.fires = {fire(10)};
    events.fires[0].position = Vec3Point<ExactLength>{200'000 * mm, 300'000 * mm, 400'000 * mm};
    events.fires[0].velocity.x = 500'000 * (mm / s);
    DespawnEvent end;
    end.tick = events.fires[0].tick;
    end.owner = events.fires[0].owner;
    end.projectile_id = 10;
    end.position = Vec3Point<ExactLength>{205'000 * mm, 300'000 * mm, 400'000 * mm};
    events.despawns = {end};
    std::vector<NetGameEvent> const net = toNetEvents(events);
    ASSERT_EQ(net.size(), 2u);
    ASSERT_TRUE(launchOffset(net[1], net[0]).has_value()) << "test setup";

    std::vector<NetGameEvent> const decoded = decodedAll(recordedGameEventDatagrams(events, 1));
    ASSERT_EQ(decoded.size(), 2u);
    EXPECT_FALSE(decoded[1].from_launch.has_value());
    EXPECT_QUANTITY_EQ(decoded[1].position.x, end.position.x);
    EXPECT_QUANTITY_EQ(decoded[1].position.y, end.position.y);
    EXPECT_QUANTITY_EQ(decoded[1].position.z, end.position.z);
}

}  // namespace
}  // namespace unbound
