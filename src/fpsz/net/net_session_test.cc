#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/client/game_client.hpp"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/net/loopback_link.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/server/game_server.hpp"
#include "src/fpsz/sync/serialization.hpp"
#include "src/fpsz/world/map_data.hpp"

// End-to-end netcode over the transport seam: a headless GameServer and
// GameClient exchanging *serialized* snapshots and inputs across a LoopbackLink
// with latency, jitter, and loss. This is the loopback stage of the transport
// plan -- once a real UDP/WebSocket socket implements Channel, this same loop
// drives it unchanged. Everything is deterministic (fixed sim + seeded link), so
// a whole lossy session is bit-for-bit reproducible.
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

struct SessionResult {
    std::vector<std::int64_t> client_final;
    int snapshots_sent = 0;
    int snapshots_applied = 0;
    std::int64_t last_applied_tick = -1;
    bool applications_monotonic = true;  // each applied snapshot strictly newer
};

// Drives one full session and reports the client's final state plus transport
// counters. The client applies only snapshots newer than the last one applied,
// so a reordered/stale snapshot never rolls it backwards.
SessionResult runSession(LinkConditions cond, int ticks, int snapshot_cadence) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    std::uint64_t const bot = server.addAgent(makeAgent(6000.0, 5000.0));
    GameClient client(map, ego, server.state(), 512);
    LoopbackLink link(cond);

    SessionResult r;
    for (int t = 1; t <= ticks; ++t) {
        link.advance();

        // (1) Pull snapshots off the wire and reconcile to the newest.
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            std::int64_t const snap_ns = toNanos(snap.tick);
            if (snap_ns > r.last_applied_tick) {
                client.applySnapshot(snap);
                r.last_applied_tick = snap_ns;
                ++r.snapshots_applied;
            } else if (snap_ns == r.last_applied_tick && r.snapshots_applied > 0) {
                r.applications_monotonic = false;  // (should never happen)
            }
            // snap_ns < last_applied_tick: a stale, reordered snapshot -- ignored.
        }

        // (2) Predict locally and ship the input upstream.
        PlayerInputState const ego_in = egoInput(t);
        client.predict(ego_in);
        link.client().send(serializePlayerInput(ego_in));

        // (3) Server ingests whatever inputs arrived, steps, emits snapshots.
        for (std::vector<std::byte> const& dg : link.server().receive()) {
            server.setInput(ego, deserializePlayerInput(dg));
        }
        server.setInput(bot, botInput(t));
        server.tick();
        if (t % snapshot_cadence == 0) {
            link.server().send(server.snapshot());
            ++r.snapshots_sent;
        }
    }
    r.client_final = worldSignature(client.state());
    return r;
}

// A perfect wire loses nothing: every snapshot is applied except at most the
// final one still in flight when the loop ends.
TEST(NetSessionTest, PerfectLinkAppliesEverySnapshot) {
    SessionResult const r = runSession(LinkConditions{}, 300, 5);
    EXPECT_GT(r.snapshots_sent, 0);
    EXPECT_LE(r.snapshots_sent - r.snapshots_applied, 1);
    EXPECT_TRUE(r.applications_monotonic);
    // The client kept predicting all the way to the final tick.
    EXPECT_EQ(r.client_final.front(), static_cast<std::int64_t>(300) * k_tick_ns);
}

// With real latency, jitter, and loss the client still survives 600 ticks: it
// keeps predicting, applies the snapshots that do arrive (in strictly
// increasing order), and demonstrably loses some to the drop rate.
TEST(NetSessionTest, ClientSurvivesLossyJitteryLink) {
    LinkConditions cond;
    cond.latency_ticks = 3;
    cond.jitter_ticks = 5;
    cond.drop_probability = 0.25;
    cond.seed = 0xC0FFEE;
    SessionResult const r = runSession(cond, 600, 5);

    EXPECT_GT(r.snapshots_applied, 0);                 // some got through
    EXPECT_LT(r.snapshots_applied, r.snapshots_sent);  // and some were lost
    EXPECT_TRUE(r.applications_monotonic);             // reordered stale ones ignored
    EXPECT_GE(r.last_applied_tick, 0);
    EXPECT_EQ(r.client_final.front(), static_cast<std::int64_t>(600) * k_tick_ns);
}

// The entire networked session -- deterministic sim + seeded link -- reproduces
// exactly. Same conditions run twice yield an identical client end state and
// identical transport counters.
TEST(NetSessionTest, WholeSessionIsReproducible) {
    LinkConditions cond;
    cond.latency_ticks = 2;
    cond.jitter_ticks = 6;
    cond.drop_probability = 0.2;
    cond.seed = 424242;
    SessionResult const a = runSession(cond, 400, 7);
    SessionResult const b = runSession(cond, 400, 7);

    EXPECT_EQ(a.client_final, b.client_final);
    EXPECT_EQ(a.snapshots_applied, b.snapshots_applied);
    EXPECT_EQ(a.last_applied_tick, b.last_applied_tick);
}

}  // namespace
}  // namespace fpsz
