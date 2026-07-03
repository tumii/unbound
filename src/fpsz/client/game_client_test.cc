#include "src/fpsz/client/game_client.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/server/game_server.hpp"
#include "src/fpsz/sync/serialization.hpp"
#include "src/fpsz/world/map_data.hpp"

// The client predicts locally and reconciles against server snapshots. Two
// properties: (1) after reconciling to a *current* snapshot it is
// authoritative-identical to the server (its mispredicted view of a
// server-driven bot is corrected), exercising both serialized channels; and
// (2) reconciling to a *lagging* snapshot rolls back to it and replays the
// client's logged inputs forward -- exactly the rollback the netcode needs.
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

PlayerInputState egoInput(int t) {
    PlayerInputState in;
    in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
    in.move_right = (t / 12) % 2 == 0;
    in.jet_modifier_held = (t % 3) != 0;
    in.fire_held = (t % 6) < 2;
    in.desired_weapon = WeaponType::k_chaingun;
    in.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
    in.dash_double_tap_window = 250'000'000 * ns;
    return in;
}

// The bot actually moves, so the client's no-input prediction of it diverges --
// which is what the server snapshot has to correct.
PlayerInputState botInput(int t) {
    PlayerInputState in;
    in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
    in.move_left = (t / 8) % 2 == 0;
    in.jet_modifier_held = (t % 2) == 0;
    in.dash_double_tap_window = 250'000'000 * ns;
    return in;
}

std::vector<std::int64_t> worldSignature(WorldState const& w) {
    std::vector<std::int64_t> sig;
    sig.push_back(toNanos(w.tick));
    sig.push_back(static_cast<std::int64_t>(w.agents.size()));
    for (PlayerState const& a : w.agents) {
        sig.push_back(static_cast<std::int64_t>(a.agent_id));
        sig.push_back(toMillimeters(a.position.x));
        sig.push_back(toMillimeters(a.position.z));
        sig.push_back(a.velocity.x.numerical_value_in(mm / s));
        sig.push_back(a.velocity.z.numerical_value_in(mm / s));
        sig.push_back(a.armor);
        sig.push_back(a.shield);
    }
    sig.push_back(static_cast<std::int64_t>(w.projectiles.size()));
    for (ProjectileState const& p : w.projectiles) {
        sig.push_back(static_cast<std::int64_t>(p.id));
        sig.push_back(toMillimeters(p.position.x));
        sig.push_back(toMillimeters(p.position.z));
    }
    return sig;
}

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
