#include "src/fpsz/client/game_client.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/server/game_server.hpp"
#include "src/fpsz/sync/serialization.hpp"
#include "src/fpsz/testing/net_test_util.hpp"
#include "src/fpsz/world/map_data.hpp"

// The client predicts locally and reconciles against server snapshots. Two
// properties: (1) after reconciling to a *current* snapshot it is
// authoritative-identical to the server (its mispredicted view of a
// server-driven bot is corrected), exercising both serialized channels; and
// (2) reconciling to a *lagging* snapshot rolls back to it and replays the
// client's logged inputs forward -- exactly the rollback the netcode needs.
namespace fpsz {
namespace {

// Fixtures (flat map, agents, input patterns, worldSignature) come from
// testing/net_test_util.hpp, shared across the netcode suites.
constexpr std::int64_t k_tick_ns = k_test_tick_ns;

TEST(GameClientTest, ReconcileToCurrentSnapshotStaysConsistentWithServer) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    std::uint64_t const bot = server.addAgent(makeAgent(6000.0, 5000.0));
    GameClient client(makeFlatMap(), ego, server.state(), 512);

    int const ticks = 150;
    int const snapshot_cadence = 10;
    for (int t = 1; t <= ticks; ++t) {
        // predict() stamps the input with the tick it produces; the stamped
        // input is what crosses the wire.
        PlayerInputState const stamped = client.predict(egoInput(t));
        // Input channel over the wire: client serializes its input, server decodes.
        server.setInput(ego, deserializePlayerInput(serializePlayerInput(stamped)));
        server.setInput(bot, botInput(t));
        server.tick();

        if (t % snapshot_cadence == 0) {
            // Snapshot channel over the wire: server serializes, client decodes.
            client.applySnapshot(deserializeWorldState(server.snapshot()));
            EXPECT_EQ(worldSignature(client.state()), worldSignature(server.state()))
                << "client not authoritative-equal to server after reconcile at tick " << t;
        }
    }
}

TEST(GameClientTest, ReconcileWithLaggingSnapshotRollsBackAndReplays) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    std::uint64_t const bot = server.addAgent(makeAgent(6000.0, 5000.0));
    GameClient client(map, ego, server.state(), 512);

    int const now = 120;           // client predicts this far ahead
    int const snapshot_tick = 80;  // server has only processed this far

    for (int t = 1; t <= now; ++t) (void)client.predict(egoInput(t));
    WorldState const predicted = client.state();

    for (int t = 1; t <= snapshot_tick; ++t) {
        server.setInput(ego, egoInput(t));
        server.setInput(bot, botInput(t));
        server.tick();
    }
    WorldState const snapshot = server.state();

    // Independent expectation: from the authoritative snapshot, replay the
    // client's own inputs (ego real, every other agent no-input) forward to now.
    WorldState expected = snapshot;
    for (int t = snapshot_tick + 1; t <= now; ++t) {
        WorldInput wi;
        wi.agent_inputs = {egoInput(t), PlayerInputState{}};
        expected = stepWorld(expected, wi, map);
    }

    client.applySnapshot(snapshot);

    EXPECT_EQ(worldSignature(client.state()), worldSignature(expected));
    EXPECT_EQ(toNanos(client.tick()), static_cast<std::int64_t>(now) * k_tick_ns);
    // Reconciliation actually corrected the mispredicted bot (and whatever the
    // ego's shots did to it), so the state changed from the raw prediction.
    EXPECT_NE(worldSignature(client.state()), worldSignature(predicted));
}

}  // namespace
}  // namespace fpsz
