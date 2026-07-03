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
#include "src/fpsz/world/map_data.hpp"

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

}  // namespace
}  // namespace fpsz
