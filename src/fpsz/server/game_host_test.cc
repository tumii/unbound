#include "src/fpsz/server/game_host.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/net/loopback_link.hpp"
#include "src/fpsz/net/messages.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/testing/net_test_util.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {
namespace {

// Fixtures (flat map, agents) come from testing/net_test_util.hpp, shared
// across the netcode suites.

std::uint64_t handshake(GameHost& host, LoopbackLink& link) {
    link.client().send(encodeHello());
    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                link.client().send(encodeSpawnRequest(SpawnRequestData{SuitType::k_light, 0, 0}));
            } else {
                my_id = id;
            }
        }
    }
    return my_id;
}

// The core of the reported disc bug: a single-tick fire "click" (one input with
// fire_held, among held-false inputs) must still produce a shot. With the old
// latest-wins input handling it was routinely collapsed away; the ordered jitter
// buffer applies every buffered input, so the rising edge is seen. Sent as a
// redundant batch, exactly like the client does.
TEST(GameHostTest, SingleTickFireClickInABatchProducesAShot) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;  // lossless, zero latency
    GameHost host(
        map, initial, &link.server(),
        [](SuitType suit, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.suit_type = suit;
            return p;
        },
        256, 5);

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    std::int64_t const base = toNanos(host.state().tick);
    auto input_at = [&](int k, bool fire) {
        PlayerInputState s;
        s.timestamp = tickFromNanos(base + static_cast<std::int64_t>(k + 1) * 10'000'000);
        s.desired_weapon = WeaponType::k_chaingun;
        s.fire_held = fire;
        s.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        s.dash_double_tap_window = 250'000'000 * ns;
        return s;
    };
    // A lone click at k=1, surrounded by held-false -- and delivered as a batch.
    link.client().send(encodeInputs({input_at(0, false), input_at(1, true), input_at(2, false)}));

    int max_owned_projectiles = 0;
    for (int t = 0; t < 30; ++t) {
        link.advance();
        host.poll();
        host.tick();
        int owned = 0;
        for (ProjectileState const& p : host.state().projectiles)
            if (p.owner == my_id) ++owned;
        max_owned_projectiles = std::max(max_owned_projectiles, owned);
    }
    EXPECT_GE(max_owned_projectiles, 1) << "the single-tick fire click never produced a shot";
}

// Regression for the respawn desync (netcode_fix_plan.md F2): respawnLocal
// injects a spawn state whose timestamp is a fresh epoch (makeSpawnState leaves
// it at 0) at the FRONT of the agents vector -- and stepWorld used to derive
// the world tick from that agent, so the world clock jumped backwards and the
// joiner's monotonic snapshot guard rejected every later snapshot forever.
TEST(GameHostTest, HostRespawnKeepsTheWorldClockMonotonic) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    for (int t = 0; t < 50; ++t) host.tick();
    std::int64_t const before_ns = toNanos(host.state().tick);
    ASSERT_EQ(before_ns, 50LL * 10'000'000);

    host.respawnLocal(makeAgent(1000.0, 5000.0, k_ego_agent_id));  // timestamp = 0 state
    host.tick();

    EXPECT_EQ(toNanos(host.state().tick), before_ns + 10'000'000)
        << "respawn dragged the world clock (snapshots would be rejected as stale)";
    // The respawned ego runs on the world clock, not its own spawn epoch.
    ASSERT_FALSE(host.state().agents.empty());
    EXPECT_EQ(toNanos(host.state().agents.front().timestamp), toNanos(host.state().tick));
}

// The latency probe the adaptive prediction lead is built on: the host echoes
// a ping's opaque stamp straight back as a pong.
TEST(GameHostTest, EchoesPingAsPong) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    link.client().send(encodePing(987654321));
    link.advance();
    host.poll();
    host.tick();

    bool pong_seen = false;
    for (std::vector<std::byte> const& dg : link.client().receive()) {
        if (messageType(dg) != MessageType::k_pong) continue;  // snapshots interleave
        EXPECT_EQ(decodePong(dg), 987654321);
        pong_seen = true;
    }
    EXPECT_TRUE(pong_seen) << "the host never echoed the ping";
}

// Anyone can send UDP to the host's port: a garbage datagram must be dropped,
// not unwind the host's thread (messageType/decode throw on malformed input).
TEST(GameHostTest, MalformedDatagramIsIgnored) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    link.client().send({std::byte{0xFF}});               // unknown type byte
    link.client().send({});                              // empty datagram
    link.client().send({static_cast<std::byte>(0x02)});  // truncated welcome-typed
    link.advance();
    EXPECT_NO_THROW({
        host.poll();
        host.tick();
    });
}

}  // namespace
}  // namespace fpsz
