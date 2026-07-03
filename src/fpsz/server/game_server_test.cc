#include "src/fpsz/server/game_server.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/sync/serialization.hpp"
#include "src/fpsz/world/map_data.hpp"

// The headless GameServer must (a) run the same deterministic kernel -- two
// servers fed identical inputs produce byte-identical snapshots every tick;
// (b) assign stable ids and route each agent's buffered input to it; and
// (c) emit snapshots that decode back to the authoritative state.
namespace fpsz {
namespace {

constexpr std::int64_t k_tick_ns = 10'000'000;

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

PlayerState makeAgent(double x_mm, double z_mm) {
    PlayerState p;
    p.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                        exactLengthFromMm(std::llround(z_mm))};
    p.prev_position = p.position;
    p.suit_type = SuitType::k_light;
    return p;
}

// A firing, moving input for the shooter aimed down the slice toward the target.
PlayerInputState shooterInput(int t) {
    PlayerInputState in;
    in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
    in.move_right = (t / 10) % 2 == 0;
    in.jet_modifier_held = (t % 3) != 0;
    in.fire_held = (t % 5) < 2;
    in.desired_weapon = WeaponType::k_chaingun;
    in.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
    in.dash_double_tap_window = 250'000'000 * ns;
    return in;
}

TEST(GameServerTest, TwoServersWithIdenticalInputsProduceIdenticalSnapshots) {
    GameServer a(makeFlatMap(), Slice{}, 512);
    GameServer b(makeFlatMap(), Slice{}, 512);
    // Same join order -> same ids on both.
    std::uint64_t const shooter_a = a.addAgent(makeAgent(0.0, 5000.0));
    a.addAgent(makeAgent(6000.0, 5000.0));
    std::uint64_t const shooter_b = b.addAgent(makeAgent(0.0, 5000.0));
    b.addAgent(makeAgent(6000.0, 5000.0));
    ASSERT_EQ(shooter_a, shooter_b);

    for (int t = 1; t <= 200; ++t) {
        a.setInput(shooter_a, shooterInput(t));
        b.setInput(shooter_b, shooterInput(t));
        a.tick();
        b.tick();
        ASSERT_EQ(a.snapshot(), b.snapshot()) << "server snapshots diverged at tick " << t;
    }
}

TEST(GameServerTest, AssignsStableIdsFromOneAndRoutesInputByAgent) {
    GameServer server(makeFlatMap(), Slice{}, 128);
    std::uint64_t const shooter = server.addAgent(makeAgent(0.0, 3000.0));
    std::uint64_t const bystander = server.addAgent(makeAgent(6000.0, 3000.0));
    EXPECT_EQ(shooter, 1u);  // server ids start at 1 (0 is the client-local ego)
    EXPECT_EQ(bystander, 2u);

    // Only the shooter fires; run past the owner self-collision grace so its
    // rounds exist as real projectiles owned by its id.
    for (int t = 1; t <= 40; ++t) {
        server.setInput(shooter, shooterInput(t));
        server.tick();
    }
    WorldState const& world = server.state();
    ASSERT_FALSE(world.projectiles.empty());
    for (ProjectileState const& p : world.projectiles) {
        EXPECT_EQ(p.owner, shooter);  // every shot is owned by the firer's stable id
    }
}

// The tick-tag contract (netcode_fix_plan.md F1): a queued input applies at
// EXACTLY the tick its timestamp names -- not on arrival, not in arrival order
// -- and a tag at/before the current tick is dropped as late, never misapplied.
TEST(GameServerTest, TickTaggedInputAppliesExactlyAtItsTaggedTick) {
    GameServer server(makeFlatMap(), Slice{}, 128);
    std::uint64_t const shooter = server.addAgent(makeAgent(0.0, 3000.0));

    auto tagged = [](int t, bool fire) {
        PlayerInputState in;
        in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        in.desired_weapon = WeaponType::k_chaingun;
        in.fire_held = fire;
        in.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
        in.dash_double_tap_window = 250'000'000 * ns;
        return in;
    };
    // The whole burst is queued up-front (the client leads the server), with a
    // lone fire click tagged for tick 3.
    server.queueInput(shooter, tagged(1, false));
    server.queueInput(shooter, tagged(2, false));
    server.queueInput(shooter, tagged(3, true));
    server.queueInput(shooter, tagged(4, false));

    server.tick();  // -> tick 1 (weapon switch requested)
    EXPECT_TRUE(server.state().projectiles.empty());
    server.tick();  // -> tick 2
    EXPECT_TRUE(server.state().projectiles.empty());
    server.tick();  // -> tick 3: the tagged fire edge lands here and only here
    EXPECT_EQ(server.state().projectiles.size(), 1u);
    EXPECT_EQ(server.lateInputsDropped(), 0);

    // A tag for an already-produced tick is late: dropped and counted.
    server.queueInput(shooter, tagged(2, true));
    EXPECT_EQ(server.lateInputsDropped(), 1);
    server.tick();  // -> tick 4: the held-false tag applies; no second shot
    EXPECT_EQ(server.state().projectiles.size(), 1u);
}

TEST(GameServerTest, SnapshotDecodesToAuthoritativeState) {
    GameServer server(makeFlatMap(), Slice{}, 128);
    std::uint64_t const shooter = server.addAgent(makeAgent(0.0, 4000.0));
    server.addAgent(makeAgent(6000.0, 4000.0));
    for (int t = 1; t <= 60; ++t) {
        server.setInput(shooter, shooterInput(t));
        server.tick();
    }

    WorldState const decoded = deserializeWorldState(server.snapshot());
    WorldState const& authoritative = server.state();
    EXPECT_EQ(toNanos(decoded.tick), toNanos(authoritative.tick));
    ASSERT_EQ(decoded.agents.size(), authoritative.agents.size());
    for (std::size_t i = 0; i < decoded.agents.size(); ++i) {
        EXPECT_EQ(decoded.agents[i].agent_id, authoritative.agents[i].agent_id);
        EXPECT_EQ(toMillimeters(decoded.agents[i].position.x),
                  toMillimeters(authoritative.agents[i].position.x));
        EXPECT_EQ(toMillimeters(decoded.agents[i].position.z),
                  toMillimeters(authoritative.agents[i].position.z));
        EXPECT_EQ(decoded.agents[i].armor, authoritative.agents[i].armor);
    }
    EXPECT_EQ(decoded.projectiles.size(), authoritative.projectiles.size());
}

}  // namespace
}  // namespace fpsz
