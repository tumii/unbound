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
#include "src/fpsz/net/udp_channel.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/server/game_host.hpp"
#include "src/fpsz/world/map_data.hpp"

// The full two-endpoint path on real sockets, in one process: a GameHost and a
// joining GameClient handshake over loopback UDP, then exchange inputs/snapshots.
// This is the same code two machines run; here both ends are pumped by one test
// loop. Guarded with GTEST_SKIP where loopback UDP isn't available.
namespace fpsz {
namespace {

GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

PlayerState makeAgent(double x_mm, double z_mm, std::uint64_t id) {
    PlayerState p;
    p.agent_id = id;
    p.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                        exactLengthFromMm(std::llround(z_mm))};
    p.prev_position = p.position;
    p.suit_type = SuitType::k_light;
    return p;
}

bool hasAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents)
        if (a.agent_id == id) return true;
    return false;
}

TEST(UdpSessionTest, JoinerHandshakesAndConverges) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> client_link;
    try {
        host_link.emplace(0);
        client_link.emplace(0);
        client_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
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
    // The host is pumped each iteration so it can reply.
    client_link->send(encodeHello());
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
                if (!spawn_requested) {  // connected -> ask to spawn
                    client_link->send(
                        encodeSpawnRequest(SpawnRequestData{SuitType::k_light, 3000, 0}));
                    spawn_requested = true;
                }
            } else {  // spawned
                my_id = id;
                client.emplace(map, id, decodeWelcomeWorld(dg), 512);
            }
        }
        if (!spawn_requested) client_link->send(encodeHello());  // retry until first Welcome
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(client.has_value()) << "client never spawned";

    EXPECT_GT(my_id, 1U);  // server-assigned, past the host ego (0) + bot (1)
    ASSERT_TRUE(host.clientId().has_value());
    EXPECT_EQ(*host.clientId(), my_id);
    // The Welcome world already contains the joiner and the host.
    EXPECT_TRUE(hasAgent(client->state(), my_id));
    EXPECT_TRUE(hasAgent(client->state(), k_ego_agent_id));

    // Session: joiner predicts + sends input, host serves, both advance.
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
        // predict() stamps the input with its tick-tag; the stamped input is
        // what goes on the wire.
        PlayerInputState const stamped = client->predict(in);
        client_link->send(encodeInputs({stamped}));

        host.setLocalInput(PlayerInputState{});  // host stands still
        host.poll();
        host.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    EXPECT_GT(snapshots_applied, 0) << "no snapshots arrived over the link";
    // The joiner's own agent persists on both ends, and it still sees the host.
    EXPECT_TRUE(hasAgent(host.state(), my_id));
    EXPECT_TRUE(hasAgent(client->state(), my_id));
    EXPECT_TRUE(hasAgent(client->state(), k_ego_agent_id));
}

// Regression: a client that reconnects on a FRESH ephemeral port must be heard
// by the host. The old connect()ed host socket silently dropped datagrams from
// any address but the first; the recvfrom/re-latch design accepts the new peer.
TEST(UdpSessionTest, HostReAcceptsAReconnectingClientOnANewPort) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> first_link;
    try {
        host_link.emplace(0);
        first_link.emplace(0);
        first_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link, [](SuitType, double x, double y) { return makeAgent(x, y, 0); },
        512, 5);

    // First client latches onto the host.
    auto pump_until_welcome = [&](UdpChannel& link) {
        for (int t = 0; t < 400; ++t) {
            link.send(encodeHello());
            host.poll();
            host.tick();
            for (std::vector<std::byte> const& dg : link.receive()) {
                if (messageType(dg) == MessageType::k_welcome) return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    ASSERT_TRUE(pump_until_welcome(*first_link)) << "first client never got a Welcome";

    // The first client "disappears"; a new one binds a fresh port and connects.
    std::optional<UdpChannel> second_link;
    try {
        second_link.emplace(0);
        second_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    EXPECT_NE(first_link->localPort(), second_link->localPort());
    EXPECT_TRUE(pump_until_welcome(*second_link))
        << "host did not re-accept the reconnecting client";
}

}  // namespace
}  // namespace fpsz
