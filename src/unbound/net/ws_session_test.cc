/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <optional>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/websocket_channel.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

// THE drop-in proof for the WebSocket transport: the exact join/spawn/step/
// snapshot flow the UDP session test runs, driven over WebSocketChannels
// instead -- GameHost and GameClient are byte-for-byte transport-agnostic, so
// the browser-client leg only needs this Channel, not new netcode. Guarded
// with GTEST_SKIP where loopback TCP isn't available.
namespace unbound {
namespace {

TEST(WsSessionTest, JoinerHandshakesAndConvergesOverWebSocket) {
    std::optional<WebSocketChannel> host_link;
    std::optional<WebSocketChannel> client_link;
    try {
        host_link.emplace(0);
        client_link.emplace();
        client_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id),  // host ego
                      makeAgent(6000.0, 5000.0, 1)};           // one bot
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);  // id assigned server-side
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        512, 5);

    // Handshake: Hello -> Welcome(unspawned) -> SpawnRequest -> Welcome(spawned).
    // Sends before the WebSocket opens are dropped no-ops, so the retry loop
    // needs no transport-specific handling -- exactly like the UDP client.
    std::optional<GameClient> client;
    std::uint64_t my_id = k_unspawned_agent_id;
    bool spawn_requested = false;
    for (int t = 0; t < 600 && !client; ++t) {
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client_link->receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                if (!spawn_requested) {
                    client_link->send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 3000, 0}));
                    spawn_requested = true;
                }
            } else {
                my_id = id;
                client.emplace(map, id, decodeWelcomeWorld(dg), 512);
            }
        }
        if (!spawn_requested) client_link->send(encodeHello());
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(client.has_value()) << "client never spawned over WebSocket";
    EXPECT_GT(my_id, 1U);
    ASSERT_EQ(host.clientIds().size(), 1U);
    EXPECT_EQ(host.clientIds().front(), my_id);
    EXPECT_TRUE(hasAgent(client->state(), my_id));

    // Session: predict + tick-tagged inputs up, snapshots down.
    int snapshots_applied = 0;
    std::int64_t last_applied_ns = -1;
    TestSnapshotReceiver snapshots;
    for (int t = 1; t <= 200; ++t) {
        for (auto const& [from, dg] : client_link->receive()) {
            std::optional<ReceivedSnapshot> const received = snapshots.receive(dg);
            if (!received) continue;
            WorldState const& snap = received->world;
            std::int64_t const snap_ns = toNanos(snap.tick);
            if (snap_ns > last_applied_ns) {
                client->applySnapshot(snap);
                last_applied_ns = snap_ns;
                ++snapshots_applied;
            }
        }
        PlayerInputState in;
        in.controls.move_left = (t / 10) % 2 == 0;
        in.controls.jet_held = (t % 2) == 0;
        PredictedTick const predicted = client->predict(in);
        client_link->send(encodeInputs({predicted.controls}));
        if (!predicted.actions.empty()) client_link->send(encodeActions(predicted.actions));

        host.setLocalInput(PlayerInputState{});  // host stands still
        host.poll();
        host.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    EXPECT_GT(snapshots_applied, 0) << "no snapshots arrived over the WebSocket";
    EXPECT_TRUE(hasAgent(host.state(), my_id));
    EXPECT_TRUE(hasAgent(client->state(), my_id));
    EXPECT_TRUE(hasAgent(client->state(), k_ego_agent_id));
}

// The reliable sub-stream is transport-neutral: the same envelopes carry the
// joiner's identity and spawn request over a WebSocket, which never loses or
// reorders -- so each payload goes out exactly once and the ack retires it,
// with no resend traffic at all.
TEST(WsSessionTest, ReliableSubStreamCarriesJoinMessagesOverWebSocket) {
    std::optional<WebSocketChannel> host_link;
    std::optional<WebSocketChannel> client_link;
    try {
        host_link.emplace(0);
        client_link.emplace();
        client_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        512, 5);

    AgentIdentity info;
    info.name = "ws-reliable-joiner";

    ReliableStream client_stream;
    bool connected = false;
    bool queued = false;
    bool spawned = false;
    bool named_in_roster = false;
    std::int64_t now_ticks = 0;
    for (int t = 0; t < 800; ++t) {
        if (!connected) client_link->send(encodeHello());
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, raw] : client_link->receive()) {
            client_stream.unwrap(std::move(raw), &datagrams);
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            switch (messageType(dg)) {
                case MessageType::k_welcome:
                    connected = true;
                    if (decodeWelcomeAgentId(dg) != k_unspawned_agent_id) spawned = true;
                    break;
                case MessageType::k_roster:
                    for (AgentIdentity const& entry : decodeRoster(dg)) {
                        if (entry.name == info.name) named_in_roster = true;
                    }
                    break;
                default:
                    break;
            }
        }
        if (connected && !queued) {
            client_stream.send(encodePlayerInfo(info));
            client_stream.send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), 2000, 0}));
            queued = true;
        }
        for (std::vector<std::byte>& out : client_stream.drainOutgoing(now_ticks++)) {
            client_link->send(std::move(out));
        }
        if (spawned && named_in_roster && client_stream.unackedCount() == 0) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    EXPECT_TRUE(spawned) << "the reliably-sent spawn request never reached the host";
    EXPECT_TRUE(named_in_roster) << "the reliably-sent identity never reached the roster";
    EXPECT_EQ(client_stream.unackedCount(), 0U) << "the host never acked the reliable payloads";
    ASSERT_EQ(host.clientIds().size(), 1U);
    EXPECT_TRUE(hasAgent(host.state(), host.clientIds().front()));
}

// Multi-joiner over real WebSockets: the server channel now holds N accepted
// connections, so three browsers-in-C++ join one host, each with its own agent
// id and its own snapshot stream. Same assertions as the UDP multi-client test
// -- the netcode above the transport is identical.
TEST(WsSessionTest, ThreeClientsOverWebSocketsGetDistinctIdsAndOwnStreams) {
    std::optional<WebSocketChannel> host_link;
    std::vector<WebSocketChannel> client_links;
    try {
        host_link.emplace(0);
        for (int i = 0; i < 3; ++i) {
            client_links.emplace_back();
            client_links.back().connectTo("127.0.0.1", host_link->localPort());
        }
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        512, 5);

    std::vector<std::uint64_t> ids(client_links.size(), k_unspawned_agent_id);
    std::vector<bool> spawn_requested(client_links.size(), false);
    std::vector<int> snapshots(client_links.size(), 0);
    auto const all_spawned = [&] {
        return std::all_of(ids.begin(), ids.end(),
                           [](std::uint64_t id) { return id != k_unspawned_agent_id; });
    };
    for (int t = 0; t < 1500 && !all_spawned(); ++t) {
        for (std::size_t i = 0; i < client_links.size(); ++i) {
            if (!spawn_requested[i]) client_links[i].send(encodeHello());
        }
        host.poll();
        host.tick();
        for (std::size_t i = 0; i < client_links.size(); ++i) {
            for (auto const& [from, dg] : client_links[i].receive()) {
                if (messageType(dg) != MessageType::k_welcome) continue;
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (id == k_unspawned_agent_id) {
                    if (spawn_requested[i]) continue;
                    client_links[i].send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light),
                                         1000 * static_cast<std::int64_t>(i), 0}));
                    spawn_requested[i] = true;
                } else {
                    ids[i] = id;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(all_spawned()) << "not every WebSocket client spawned";
    EXPECT_EQ(host_link->peerCount(), 3U);
    EXPECT_EQ(host.joinerCount(), 3U);
    std::vector<std::uint64_t> sorted = ids;
    std::sort(sorted.begin(), sorted.end());
    EXPECT_EQ(std::unique(sorted.begin(), sorted.end()), sorted.end()) << "clients shared an id";
    for (std::uint64_t const id : ids) EXPECT_TRUE(hasAgent(host.state(), id));

    for (int t = 0; t < 200; ++t) {
        host.poll();
        host.tick();
        for (std::size_t i = 0; i < client_links.size(); ++i) {
            for (auto const& [from, dg] : client_links[i].receive()) {
                MessageType const type = messageType(dg);
                if (type == MessageType::k_snapshot_part) {
                    ++snapshots[i];
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    for (std::size_t i = 0; i < snapshots.size(); ++i) {
        EXPECT_GT(snapshots[i], 0) << "WebSocket client " << i << " was starved of snapshots";
    }
}

}  // namespace
}  // namespace unbound
