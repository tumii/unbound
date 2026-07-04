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
#include "src/fpsz/testing/net_test_util.hpp"
#include "src/fpsz/world/map_data.hpp"

// The headless GameServer must (a) run the same deterministic kernel -- two
// servers fed identical inputs produce byte-identical snapshots every tick;
// (b) assign stable ids and route each agent's buffered input to it; and
// (c) emit snapshots that decode back to the authoritative state.
namespace fpsz {
namespace {

// Fixtures (flat map, agents) come from testing/net_test_util.hpp, shared
// across the netcode suites.
constexpr std::int64_t k_tick_ns = k_test_tick_ns;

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

// Regression for "the host's dead ego lingers as a corpse": stepWorld used to
// retain the k_ego_agent_id agent through death (the app once detected death
// via the retained body's armor). Death is signaled by absence now, so the ego
// is pruned like everyone else -- and respawn re-adds it under the same id.
TEST(GameServerTest, DeadEgoIsPrunedAndRespawnsById) {
    WorldState initial;
    PlayerState ego = makeAgent(0.0, 5000.0, k_ego_agent_id);
    ego.armor = 0;  // already dead: the next tick's prune must remove it
    initial.agents = {ego};
    GameServer server(makeFlatMap(), initial, 64);

    server.tick();
    EXPECT_TRUE(server.state().agents.empty()) << "dead ego was retained as a corpse";

    server.resetAgent(k_ego_agent_id, makeAgent(1000.0, 5000.0, k_ego_agent_id));
    ASSERT_EQ(server.state().agents.size(), 1u);
    EXPECT_EQ(server.state().agents.front().agent_id, k_ego_agent_id);
    // Respawned on the server clock (see the netcode clock discipline).
    EXPECT_EQ(toNanos(server.state().agents.front().timestamp), toNanos(server.state().tick));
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
