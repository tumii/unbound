/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

// Smoke test: a local-play-shaped session where a respawn's loadout reaches the client before
// the full snapshots captured while the agent was dead, which ride a latency-bearing
// LoopbackLink. The predicted ego must carry the respawn loadout once it reappears.
namespace unbound {
namespace {

using weapon::WeaponType;

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

TEST(LoadoutRaceSmoke, ARespawnLoadoutAheadOfOlderSnapshotsStaysOnThePredictedEgo) {
    GameMap const map = flatFloor();
    GameServer server(map, Slice{}, 256);
    PlayerState first = makeAgent(0.0, 0.0);
    first.live.body.grounded = true;
    std::uint64_t const id = server.addAgent(first);
    GameClient client(map, id, server.state(), 256);

    LinkConditions cond;
    cond.latency_ticks = 10;
    LoopbackLink link(cond);

    PlayerState respawned = first;
    respawned.spawn.agent_id = id;
    respawned.spawn.loadout.weapons[1] = WeaponType::k_shotgun;
    respawned.spawn.loadout.weapons[2] = WeaponType::k_mortar;

    ASSERT_TRUE(server.killAgent(id));
    bool saw_absent = false;
    bool applied_absent_after_respawn = false;
    bool respawned_yet = false;
    for (int t = 1; t <= 80; ++t) {
        link.advance();
        for (auto& [from, dg] : link.client().receive()) {
            // A snapshot never carries loadouts: strip them as the snapshot channel does.
            WorldState const s = deserializeWorldState(dg);
            applied_absent_after_respawn |= respawned_yet && findAgent(s, id) == nullptr;
            client.applySnapshot(
                deserializeWorldState(serializeWorldState(s, SnapshotSections::k_full)), true);
        }
        (void)client.predict(PlayerInputState{});

        if (!respawned_yet && t >= 20 && findAgent(server.state(), id) == nullptr) {
            server.resetAgent(id, respawned);
            // The respawn's loadout arrives at once, ahead of the snapshots still in flight.
            client.setAgentLoadout(id, respawned.spawn.loadout);
            respawned_yet = true;
        }
        server.tick();
        saw_absent |= findAgent(server.state(), id) == nullptr;
        link.server().send(server.snapshot());
    }
    ASSERT_TRUE(saw_absent) << "test setup: the body never left the world";
    ASSERT_TRUE(applied_absent_after_respawn)
        << "test setup: no older snapshot without the agent arrived after the respawn";
    PlayerState const* ego = findAgent(client.state(), id);
    ASSERT_NE(ego, nullptr);
    EXPECT_EQ(ego->spawn.loadout.weapons, respawned.spawn.loadout.weapons);
}

}  // namespace
}  // namespace unbound
