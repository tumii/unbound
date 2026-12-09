/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// GameHost's record feed (setRecordFeed / takeRecordFeed) and
// lastAppliedInput, over the loopback link.
namespace unbound {
namespace {

using Datagrams = std::vector<std::vector<std::byte>>;

// One test-side joiner: its endpoint and reliable sub-stream.
struct Peer {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
};

struct Rig {
    LoopbackLink link;
    GameHost host;
    std::vector<MatchEventData> match_events;

    explicit Rig(WorldState initial)
        : host(
              makeFlatMap(), std::move(initial), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {}

    void receive(Peer& peer) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : peer.link->receive()) {
            try {
                peer.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id != k_unspawned_agent_id) {
                peer.agent_id = id;
            } else if (peer.agent_id == k_unspawned_agent_id) {
                peer.link->send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            }
        }
    }

    // One host tick; `after` sees the host right after it.
    template <typename After>
    void pump(Peer& peer, int ticks, After&& after) {
        for (int t = 0; t < ticks; ++t) {
            for (std::vector<std::byte>& out : peer.stream.drainOutgoing(++peer.now_ticks)) {
                peer.link->send(std::move(out));
            }
            link.advance();
            host.poll();
            host.tick();
            match_events.insert(match_events.end(), host.matchEvents().begin(),
                                host.matchEvents().end());
            after();
            link.advance();
            receive(peer);
        }
    }
    void pump(Peer& peer, int ticks = 1) {
        pump(peer, ticks, [] {});
    }

    void join(Peer& peer) {
        peer.link->send(encodeHello());
        for (int t = 0; t < 200 && peer.agent_id == k_unspawned_agent_id; ++t) pump(peer);
        pump(peer, 6);
    }
};

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

std::vector<MessageType> typesOf(Datagrams const& feed) {
    std::vector<MessageType> out;
    for (std::vector<std::byte> const& dg : feed) out.push_back(messageType(dg));
    return out;
}

std::size_t countOf(Datagrams const& feed, MessageType type) {
    std::vector<MessageType> const types = typesOf(feed);
    return static_cast<std::size_t>(std::count(types.begin(), types.end(), type));
}

std::vector<MessageType> const k_convergent_order = {
    MessageType::k_roster,       MessageType::k_spawn_markers, MessageType::k_stats,
    MessageType::k_session_info, MessageType::k_match_state,   MessageType::k_sim_rules};

std::vector<ChatLine> chatLinesOf(Datagrams const& feed) {
    std::vector<ChatLine> out;
    for (std::vector<std::byte> const& dg : feed) {
        if (messageType(dg) == MessageType::k_chat_line) out.push_back(decodeChatLine(dg));
    }
    return out;
}

TEST(GameHostRecordFeedTest, IsOffByDefault) {
    Rig rig(egoWorld());
    Peer peer{&rig.link.client()};
    rig.join(peer);
    ASSERT_NE(peer.agent_id, k_unspawned_agent_id);
    rig.pump(peer, 10);
    EXPECT_TRUE(rig.host.takeRecordFeed().empty());
}

TEST(GameHostRecordFeedTest, EnablingQueuesTheSixConvergentTypesOnceWithoutAJoiner) {
    Rig rig(egoWorld());
    rig.host.setRecordFeed(true);
    EXPECT_EQ(typesOf(rig.host.takeRecordFeed()), k_convergent_order);
    EXPECT_TRUE(rig.host.takeRecordFeed().empty()) << "take empties the queue";
    rig.host.setRecordFeed(true);  // no state change: nothing queued
    EXPECT_TRUE(rig.host.takeRecordFeed().empty());
}

TEST(GameHostRecordFeedTest, DisablingDiscardsTheQueue) {
    Rig rig(egoWorld());
    rig.host.setRecordFeed(true);
    rig.host.setRecordFeed(false);
    EXPECT_TRUE(rig.host.takeRecordFeed().empty());
    rig.host.setRecordFeed(true);
    EXPECT_EQ(typesOf(rig.host.takeRecordFeed()), k_convergent_order);
}

TEST(GameHostRecordFeedTest, TicksFeedMatchEventsGameEventsLoadoutsAndCadenceBroadcasts) {
    Rig rig(egoWorld());
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    Peer peer{&rig.link.client()};

    std::size_t match_event_messages = 0;
    std::size_t loadout_messages = 0;
    std::size_t ticks_with_events = 0;
    std::vector<MessageType> seen;
    int t = 0;
    auto const check_tick = [&] {
        Datagrams const feed = rig.host.takeRecordFeed();
        std::vector<MessageType> const types = typesOf(feed);
        seen.insert(seen.end(), types.begin(), types.end());
        EXPECT_EQ(countOf(feed, MessageType::k_match_event), rig.host.matchEvents().size());
        match_event_messages += countOf(feed, MessageType::k_match_event);
        loadout_messages += countOf(feed, MessageType::k_agent_loadouts);

        std::size_t const expected_events = toNetEvents(rig.host.events()).size();
        std::size_t fed_events = 0;
        for (std::vector<std::byte> const& dg : feed) {
            if (messageType(dg) != MessageType::k_game_events) continue;
            EXPECT_EQ(decodeGameEventsMapGeneration(dg), rig.host.mapGeneration());
            std::size_t const n = decodeGameEvents(dg).size();
            EXPECT_GT(n, 0u);
            EXPECT_LE(n, k_max_game_events_per_message);
            fed_events += n;
        }
        EXPECT_EQ(fed_events, expected_events) << "tick " << t;
        if (expected_events > 0) ++ticks_with_events;

        // Within one tick: loadouts, then match events, then game events.
        auto const first = [&](MessageType type) {
            return std::find(types.begin(), types.end(), type) - types.begin();
        };
        auto const last = [&](MessageType type) {
            auto const it = std::find(types.rbegin(), types.rend(), type);
            return it == types.rend() ? -1 : (types.rend() - it) - 1;
        };
        if (last(MessageType::k_agent_loadouts) >= 0 && last(MessageType::k_match_event) >= 0) {
            EXPECT_LT(last(MessageType::k_agent_loadouts), first(MessageType::k_match_event));
        }
        if (last(MessageType::k_match_event) >= 0 && last(MessageType::k_game_events) >= 0) {
            EXPECT_LT(last(MessageType::k_match_event), first(MessageType::k_game_events));
        }
        ++t;
    };

    peer.link->send(encodeHello());
    for (int i = 0; i < 200 && peer.agent_id == k_unspawned_agent_id; ++i) {
        rig.pump(peer, 1, check_tick);
    }
    ASSERT_NE(peer.agent_id, k_unspawned_agent_id);
    peer.link->send(
        encodePlayerInfo(AgentIdentity{.name = "joiner", .body_color = {1, 2, 3, 255}}));
    peer.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    // One full re-broadcast window: every convergent type goes out at least once in it.
    for (int i = 0; i < static_cast<int>(k_roster_rebroadcast_ticks); ++i) {
        rig.host.setLocalInput(egoInput(i));
        rig.pump(peer, 1, check_tick);
    }

    EXPECT_GT(match_event_messages, 0u) << "the joiner's team join is a match event";
    EXPECT_EQ(match_event_messages, rig.match_events.size());
    EXPECT_GT(loadout_messages, 0u) << "the joiner's new body is a loadout change";
    EXPECT_GT(ticks_with_events, 0u) << "the firing ego produced no events; the test is vacuous";
    for (MessageType type : k_convergent_order) {
        EXPECT_NE(std::find(seen.begin(), seen.end(), type), seen.end())
            << "no cadence broadcast of type " << static_cast<int>(type);
    }
}

TEST(GameHostRecordFeedTest, EveryConvergentTypeIsFedWithinOneRebroadcastWindowWithoutAJoiner) {
    Rig rig(egoWorld());
    rig.host.setRecordFeed(true);
    for (int i = 0; i < 37; ++i) rig.host.tick();  // an arbitrary window start
    (void)rig.host.takeRecordFeed();
    std::vector<MessageType> seen;
    for (std::uint64_t i = 0; i < k_roster_rebroadcast_ticks; ++i) {
        rig.host.tick();
        std::vector<MessageType> const types = typesOf(rig.host.takeRecordFeed());
        seen.insert(seen.end(), types.begin(), types.end());
    }
    for (MessageType type : k_convergent_order) {
        EXPECT_NE(std::find(seen.begin(), seen.end(), type), seen.end())
            << "no broadcast of type " << static_cast<int>(type) << " within the window";
    }
}

TEST(GameHostRecordFeedTest, MapGenerationStartsAtZeroAndRisesByOnePerChangeMap) {
    Rig rig(egoWorld());
    EXPECT_EQ(rig.host.mapGeneration(), 0u);
    rig.host.tick();
    EXPECT_EQ(rig.host.mapGeneration(), 0u) << "a tick is not a map change";
    rig.host.changeMap("flat2", makeFlatMap(), egoWorld());
    EXPECT_EQ(rig.host.mapGeneration(), 1u);
    rig.host.changeMap("flat3", makeFlatMap(), egoWorld());
    EXPECT_EQ(rig.host.mapGeneration(), 2u);
}

TEST(GameHostRecordFeedTest, GameEventsAfterAMapChangeCarryTheNewGeneration) {
    Rig rig(egoWorld());
    rig.host.changeMap("flat2", makeFlatMap(), egoWorld());
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    std::size_t batches = 0;
    for (int i = 0; i < 300; ++i) {
        rig.host.setLocalInput(egoInput(i));
        rig.host.tick();
        for (std::vector<std::byte> const& dg : rig.host.takeRecordFeed()) {
            if (messageType(dg) != MessageType::k_game_events) continue;
            ++batches;
            EXPECT_EQ(decodeGameEventsMapGeneration(dg), rig.host.mapGeneration());
        }
    }
    EXPECT_GT(batches, 0u) << "the firing ego produced no events; the test is vacuous";
}

TEST(GameHostRecordFeedTest, PlayerJoinedWaitsForBothSpawnAndIdentityAndComesOnce) {
    Rig rig(egoWorld());
    Peer peer{&rig.link.client()};
    rig.join(peer);
    ASSERT_NE(peer.agent_id, k_unspawned_agent_id);
    auto const joined = [&] {
        return std::count_if(rig.match_events.begin(), rig.match_events.end(),
                             [&](MatchEventData const& e) {
                                 return e.kind == MatchEventKind::k_player_joined &&
                                        e.subject_agent == peer.agent_id;
                             });
    };
    EXPECT_EQ(joined(), 0) << "an agent id without an identity is not a join";
    peer.link->send(
        encodePlayerInfo(AgentIdentity{.name = "joiner", .body_color = {1, 2, 3, 255}}));
    rig.pump(peer, 10);
    EXPECT_EQ(joined(), 1);
    peer.link->send(
        encodePlayerInfo(AgentIdentity{.name = "renamed", .body_color = {1, 2, 3, 255}}));
    rig.pump(peer, 10);
    EXPECT_EQ(joined(), 1) << "never twice for one connection";
}

TEST(GameHostRecordFeedTest, PlayerLeftComesWhenASpawnedJoinerTimesOut) {
    Rig rig(egoWorld());
    Peer peer{&rig.link.client()};
    rig.join(peer);
    ASSERT_NE(peer.agent_id, k_unspawned_agent_id);
    peer.link->send(
        encodePlayerInfo(AgentIdentity{.name = "joiner", .body_color = {1, 2, 3, 255}}));
    rig.pump(peer, 10);
    std::size_t left = 0;
    for (int i = 0; i < k_client_timeout_ticks + 50; ++i) {  // the joiner falls silent
        rig.link.advance();
        rig.host.poll();
        rig.host.tick();
        for (MatchEventData const& e : rig.host.matchEvents()) {
            if (e.kind == MatchEventKind::k_player_left && e.subject_agent == peer.agent_id) ++left;
        }
    }
    EXPECT_EQ(left, 1u);
}

TEST(GameHostRecordFeedTest, EveryChatLineAppearsOnceWhateverItsScope) {
    Rig rig(egoWorld());
    Peer peer{&rig.link.client()};
    rig.join(peer);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    rig.host.postLocalChat(ChatScope::k_all, "hello all");
    rig.host.postLocalChat(ChatScope::k_team, "hello team");
    rig.pump(peer, 3);
    std::vector<ChatLine> const lines = chatLinesOf(rig.host.takeRecordFeed());
    auto const count = [&](std::string const& text) {
        return std::count_if(lines.begin(), lines.end(),
                             [&](ChatLine const& l) { return l.text == text; });
    };
    EXPECT_EQ(count("hello all"), 1);
    EXPECT_EQ(count("hello team"), 1);
}

TEST(GameHostRecordFeedTest, ACommandsPrivateReplyNeverAppears) {
    Rig rig(egoWorld());
    Peer peer{&rig.link.client()};
    rig.join(peer);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    rig.host.postLocalChat(ChatScope::k_all, "/force restart");
    rig.pump(peer, 3);
    std::vector<ChatLine> const lines = chatLinesOf(rig.host.takeRecordFeed());
    for (ChatLine const& l : lines) {
        EXPECT_NE(l.from_agent, k_server_chat_agent_id) << l.text;
        EXPECT_NE(l.text, "/force restart");
    }
    std::vector<std::string> const private_lines{"a private line"};
    rig.host.deliverPrivateChat(k_ego_agent_id, private_lines);
    rig.host.deliverPrivateChat(peer.agent_id, private_lines);
    rig.pump(peer, 3);
    EXPECT_TRUE(chatLinesOf(rig.host.takeRecordFeed()).empty());
}

TEST(GameHostRecordFeedTest, ChangeMapFeedsTheConvergentGroupForTheNewMap) {
    Rig rig(egoWorld());
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    rig.host.changeMap("flat2", makeFlatMap(), egoWorld());
    std::vector<std::vector<std::byte>> const feed = rig.host.takeRecordFeed();
    for (MessageType const type :
         {MessageType::k_roster, MessageType::k_spawn_markers, MessageType::k_stats,
          MessageType::k_session_info, MessageType::k_match_state, MessageType::k_sim_rules}) {
        EXPECT_EQ(countOf(feed, type), 1u) << static_cast<int>(type);
    }
    for (std::vector<std::byte> const& datagram : feed) {
        if (messageType(datagram) != MessageType::k_session_info) continue;
        EXPECT_EQ(decodeSessionInfo(datagram).map_name, "maps/flat2.map.ubd");
    }
    // Queued last, in the documented group order.
    std::vector<MessageType> const types = typesOf(feed);
    ASSERT_GE(types.size(), k_convergent_order.size());
    EXPECT_EQ(
        std::vector<MessageType>(
            types.end() - static_cast<std::ptrdiff_t>(k_convergent_order.size()), types.end()),
        k_convergent_order);
}

// A grenade dropped onto the flat ground beside a spawned joiner: each tick's record feed carries
// toNetEvents(events()) followed by bounceNetEvents(events().bounces) in k_game_events batches,
// and the joiner's own stream never carries a k_bounce.
TEST(GameHostRecordFeedTest, BouncesFollowTheTicksOtherEventsInTheFeedAndNeverReachAJoiner) {
    WorldState initial = egoWorld();
    ProjectileState grenade;
    grenade.spawn.owner = k_ego_agent_id;
    grenade.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    grenade.live.position = Vec3Point<ExactLength>{10000 * mm, 0 * mm, 300 * mm};
    grenade.live.prev_position = grenade.live.position;
    grenade.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -20'000 * mm / s};
    initial.projectiles = {grenade};
    Rig rig(std::move(initial));
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();

    Peer peer{&rig.link.client()};
    peer.link->send(encodeHello());
    rig.link.advance();
    rig.host.poll();
    peer.link->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    rig.link.advance();
    rig.host.poll();
    ASSERT_EQ(rig.host.clientIds().size(), 1u);

    std::size_t ticks_with_bounces = 0;
    std::size_t joiner_game_event_batches = 0;
    for (int t = 0; t < 300; ++t) {
        rig.host.tick();
        rig.link.advance();

        std::vector<NetGameEvent> expected = toNetEvents(rig.host.events());
        std::vector<NetGameEvent> const bounces = bounceNetEvents(rig.host.events().bounces);
        expected.insert(expected.end(), bounces.begin(), bounces.end());
        if (!bounces.empty()) ++ticks_with_bounces;

        std::vector<NetGameEvent> fed;
        for (std::vector<std::byte> const& dg : rig.host.takeRecordFeed()) {
            if (messageType(dg) != MessageType::k_game_events) continue;
            EXPECT_EQ(decodeGameEventsMapGeneration(dg), rig.host.mapGeneration());
            std::vector<NetGameEvent> const batch = decodeGameEvents(dg);
            EXPECT_GT(batch.size(), 0u);
            EXPECT_LE(batch.size(), k_max_game_events_per_message);
            fed.insert(fed.end(), batch.begin(), batch.end());
        }
        ASSERT_EQ(fed.size(), expected.size()) << "tick " << t;
        for (std::size_t i = 0; i < fed.size(); ++i) {
            EXPECT_EQ(fed[i].kind, expected[i].kind) << "tick " << t << " event " << i;
            EXPECT_EQ(fed[i].projectile_id, expected[i].projectile_id);
            EXPECT_EQ(fed[i].owner, expected[i].owner);
        }

        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : peer.link->receive()) {
            try {
                peer.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte>& out : peer.stream.drainOutgoing(++peer.now_ticks)) {
            peer.link->send(std::move(out));
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_game_events) continue;
            ++joiner_game_event_batches;
            for (NetGameEvent const& e : decodeGameEvents(dg)) {
                EXPECT_NE(e.kind, NetEventKind::k_bounce) << "tick " << t;
            }
        }
    }
    EXPECT_GT(ticks_with_bounces, 0u) << "the grenade never bounced; the test is vacuous";
    EXPECT_GT(joiner_game_event_batches, 0u) << "the joiner saw no game events; vacuous";
}

TEST(GameHostRecordFeedTest, LastAppliedInputIsNullBeforeTheFirstTick) {
    Rig rig(egoWorld());
    EXPECT_EQ(rig.host.lastAppliedInput(), nullptr);
}

std::optional<AgentInput> egoAppliedInput(GameHost const& host) {
    WorldInput const* applied = host.lastAppliedInput();
    if (applied == nullptr) return std::nullopt;
    for (std::size_t i = 0; i < host.state().agents.size(); ++i) {
        if (host.state().agents[i].spawn.agent_id != k_ego_agent_id) continue;
        if (i >= applied->agent_inputs.size()) return AgentInput{};
        return applied->agent_inputs[i];
    }
    return std::nullopt;
}

TEST(GameHostRecordFeedTest, LastAppliedInputCarriesTheEgosInput) {
    Rig rig(egoWorld());
    Peer peer{&rig.link.client()};
    rig.join(peer);
    // egoInput(0) holds no jet, egoInput(1) holds it; move_right is held in both.
    rig.host.setLocalInput(egoInput(0));
    rig.pump(peer);
    std::optional<AgentInput> const idle = egoAppliedInput(rig.host);
    ASSERT_TRUE(idle.has_value());
    EXPECT_FALSE(idle->controls.jet_held);
    EXPECT_TRUE(idle->controls.move_right);

    rig.host.setLocalInput(egoInput(1));
    rig.pump(peer);
    std::optional<AgentInput> const jetting = egoAppliedInput(rig.host);
    ASSERT_TRUE(jetting.has_value());
    EXPECT_TRUE(jetting->controls.jet_held);
    EXPECT_TRUE(jetting->controls.move_right);
}

TEST(GameHostRecordFeedTest, LastAppliedInputIsEmptyAfterAMapChange) {
    Rig rig(egoWorld());
    Peer peer{&rig.link.client()};
    rig.join(peer);
    ASSERT_NE(rig.host.lastAppliedInput(), nullptr);
    rig.host.changeMap("flat2", makeFlatMap(), egoWorld());
    WorldInput const* applied = rig.host.lastAppliedInput();
    ASSERT_NE(applied, nullptr);
    EXPECT_TRUE(applied->agent_inputs.empty());
}

}  // namespace
}  // namespace unbound
