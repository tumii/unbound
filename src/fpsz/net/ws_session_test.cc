#include <chrono>
#include <cstdint>
#include <exception>
#include <optional>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/client/game_client.hpp"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/net/messages.hpp"
#include "src/fpsz/net/websocket_channel.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/server/game_host.hpp"
#include "src/fpsz/testing/net_test_util.hpp"
#include "src/fpsz/world/map_data.hpp"

// THE drop-in proof for the WebSocket transport: the exact join/spawn/step/
// snapshot flow the UDP session test runs, driven over WebSocketChannels
// instead -- GameHost and GameClient are byte-for-byte transport-agnostic, so
// the browser-client leg only needs this Channel, not new netcode. Guarded
// with GTEST_SKIP where loopback TCP isn't available.
namespace fpsz {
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
        [](SuitType suit, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);  // id assigned server-side
            p.suit_type = suit;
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
        for (std::vector<std::byte> const& dg : client_link->receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                if (!spawn_requested) {
                    client_link->send(
                        encodeSpawnRequest(SpawnRequestData{SuitType::k_light, 3000, 0}));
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
    ASSERT_TRUE(host.clientId().has_value());
    EXPECT_EQ(*host.clientId(), my_id);
    EXPECT_TRUE(hasAgent(client->state(), my_id));
    EXPECT_TRUE(hasAgent(client->state(), k_ego_agent_id));

    // Session: predict + tick-tagged inputs up, snapshots down.
    int snapshots_applied = 0;
    std::int64_t last_applied_ns = -1;
    for (int t = 1; t <= 200; ++t) {
        for (std::vector<std::byte> const& dg : client_link->receive()) {
            if (messageType(dg) != MessageType::k_snapshot) continue;
            WorldState snap = decodeSnapshot(dg);
            std::int64_t const snap_ns = toNanos(snap.tick);
            if (snap_ns > last_applied_ns) {
                client->applySnapshot(snap);
                last_applied_ns = snap_ns;
                ++snapshots_applied;
            }
        }
        PlayerInputState in;
        in.move_left = (t / 10) % 2 == 0;
        in.jet_modifier_held = (t % 2) == 0;
        in.dash_double_tap_window = 250'000'000 * ns;
        PlayerInputState const stamped = client->predict(in);
        client_link->send(encodeInputs({stamped}));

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

}  // namespace
}  // namespace fpsz
