/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"

// GameServer::resetAgent keeps an agent's round ids unique across its bodies: the stored body's
// projectiles_spawned is at least what every earlier body of that id reached.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_w2 = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

PlayerState discAgent(double x_mm, std::uint64_t spawned = 0) {
    PlayerState p = makeAgent(x_mm, 0.0);
    p.live.body.grounded = true;
    p.spawn.loadout.weapons[k_w2] = WeaponType::k_disc_launcher_s;
    p.live.slots.current = k_w2;
    p.live.projectiles_spawned = spawned;
    return p;
}

PlayerInputState fireInput() {
    PlayerInputState in;
    in.intents.fire_pressed = true;
    in.controls.fire_held = true;
    in.controls.aim_target = Vec3Point<ExactLength>{500 * mm, 0 * mm, 8000 * mm};
    return in;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

std::uint64_t counterOf(GameServer const& server, std::uint64_t id) {
    PlayerState const* a = findAgent(server.state(), id);
    EXPECT_NE(a, nullptr) << "agent " << id << " has no body";
    return a == nullptr ? 0 : a->live.projectiles_spawned;
}

std::uint64_t lowHalf(std::uint64_t projectile_id) { return projectile_id & 0xFFFF'FFFFULL; }

std::vector<std::uint64_t> firesOf(GameServer const& server, std::uint64_t id) {
    std::vector<std::uint64_t> ids;
    for (FireEvent const& f : server.events().fires) {
        if (f.owner == id) ids.push_back(f.projectile_id);
    }
    return ids;
}

// Holds fire for up to `max_ticks` ticks until `id` spawns a round; returns every round id it
// spawned on the way, then releases the trigger.
std::vector<std::uint64_t> fireUntilARound(GameServer& server, std::uint64_t id,
                                           int max_ticks = 50) {
    std::vector<std::uint64_t> ids;
    for (int t = 0; t < max_ticks && ids.empty(); ++t) {
        server.setInput(id, fireInput());
        server.tick();
        ids = firesOf(server, id);
    }
    server.setInput(id, PlayerInputState{});
    return ids;
}

// Suicide through the server's ordinary path; the next tick prunes the body.
void killAndPrune(GameServer& server, std::uint64_t id) {
    ASSERT_TRUE(server.killAgent(id));
    server.tick();
    ASSERT_EQ(findAgent(server.state(), id), nullptr) << "the body survived its suicide";
}

TEST(RoundIdsTest, ARespawnStartsAtLeastAtTheCounterTheDeadBodyHeld) {
    GameServer server(flatFloor(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(discAgent(0.0, 7));
    server.tick();
    killAndPrune(server, id);

    server.resetAgent(id, discAgent(0.0, 0));
    EXPECT_GE(counterOf(server, id), 7U);
}

TEST(RoundIdsTest, ARespawnIsPastEveryRoundTheEarlierBodyFiredAndFiresAFreshId) {
    GameServer server(flatFloor(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(discAgent(0.0));
    std::vector<std::uint64_t> const first = fireUntilARound(server, id);
    ASSERT_FALSE(first.empty()) << "test setup: the first body never fired";
    killAndPrune(server, id);

    server.resetAgent(id, discAgent(0.0, 0));
    std::uint64_t const counter = counterOf(server, id);
    for (std::uint64_t const r : first) EXPECT_GT(counter, lowHalf(r));

    std::vector<std::uint64_t> const second = fireUntilARound(server, id);
    ASSERT_FALSE(second.empty()) << "test setup: the second body never fired";
    for (std::uint64_t const r : second) {
        for (std::uint64_t const earlier : first) EXPECT_NE(r, earlier);
    }
}

TEST(RoundIdsTest, ARoundFiredOnTheTickItsBodyDiedIsCovered) {
    GameServer server(flatFloor(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(discAgent(0.0));
    std::vector<std::uint64_t> last_fires;
    // Fire and suicide on the same step; repeat a few times in case the weapon is not ready on
    // the first tick (a fresh body) -- every body after a death must still be past every round.
    for (int attempt = 0; attempt < 20 && last_fires.empty(); ++attempt) {
        if (findAgent(server.state(), id) == nullptr) server.resetAgent(id, discAgent(0.0, 0));
        server.tick();  // let the fresh body settle a tick
        server.setInput(id, fireInput());
        ASSERT_TRUE(server.killAgent(id));
        server.tick();
        if (findAgent(server.state(), id) == nullptr) last_fires = firesOf(server, id);
        server.setInput(id, PlayerInputState{});
    }
    ASSERT_FALSE(last_fires.empty()) << "test setup: no round spawned on a death tick";

    server.resetAgent(id, discAgent(0.0, 0));
    std::uint64_t const counter = counterOf(server, id);
    for (std::uint64_t const r : last_fires) EXPECT_GT(counter, lowHalf(r));
}

TEST(RoundIdsTest, ReplacingALivingBodyKeepsItsCounter) {
    GameServer server(flatFloor(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(discAgent(0.0, 11));
    server.resetAgent(id, discAgent(500.0, 0));
    EXPECT_GE(counterOf(server, id), 11U);
}

TEST(RoundIdsTest, AGivenCounterAboveTheMemoryIsKept) {
    GameServer server(flatFloor(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(discAgent(0.0, 3));
    server.tick();
    killAndPrune(server, id);

    server.resetAgent(id, discAgent(0.0, 50));
    EXPECT_EQ(counterOf(server, id), 50U);
}

TEST(RoundIdsTest, AnIdTheServerNeverSteppedKeepsTheGivenCounter) {
    GameServer server(flatFloor(), Slice{}, 64);
    server.resetAgent(40, discAgent(0.0, 0));
    EXPECT_EQ(counterOf(server, 40), 0U);
    server.resetAgent(41, discAgent(1000.0, 5));
    EXPECT_EQ(counterOf(server, 41), 5U);
}

TEST(RoundIdsTest, ResetWorldForgetsEveryCounter) {
    GameServer server(flatFloor(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(discAgent(0.0, 9));
    server.tick();
    killAndPrune(server, id);

    server.resetWorld(flatFloor(), WorldState{});
    server.resetAgent(id, discAgent(0.0, 0));
    EXPECT_EQ(counterOf(server, id), 0U);
}

TEST(RoundIdsTest, RemoveAgentForgetsThatAgentsCounter) {
    GameServer server(flatFloor(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(discAgent(0.0, 9));
    server.tick();
    server.removeAgent(id);

    server.resetAgent(id, discAgent(0.0, 0));
    EXPECT_EQ(counterOf(server, id), 0U);
}

TEST(RoundIdsTest, ABodyRemovedBySpectatingIsStillRemembered) {
    GameServer server(flatFloor(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(discAgent(0.0, 9));
    server.tick();
    server.assignSpectator(id);
    ASSERT_EQ(findAgent(server.state(), id), nullptr);
    ASSERT_TRUE(server.assignTeam(id, 0));

    server.resetAgent(id, discAgent(0.0, 0));
    EXPECT_GE(counterOf(server, id), 9U);
}

TEST(RoundIdsTest, OneAgentsMemoryNeverChangesAnothersCounter) {
    GameServer server(flatFloor(), Slice{}, 64);
    std::uint64_t const a = server.addAgent(discAgent(-1000.0, 9));
    std::uint64_t const b = server.addAgent(discAgent(1000.0, 0));
    server.tick();
    killAndPrune(server, a);
    killAndPrune(server, b);

    server.resetAgent(b, discAgent(1000.0, 0));
    EXPECT_EQ(counterOf(server, b), 0U);
    server.resetAgent(a, discAgent(-1000.0, 0));
    EXPECT_GE(counterOf(server, a), 9U);
    EXPECT_EQ(counterOf(server, b), 0U);
}

}  // namespace
}  // namespace unbound
