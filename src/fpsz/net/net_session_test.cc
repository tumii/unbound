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

        // (2) Predict locally and ship the stamped input upstream.
        PlayerInputState const stamped = client.predict(egoInput(t));
        link.client().send(serializePlayerInput(stamped));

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

// Diagnostic for the two-machine "client projectiles don't render" report: with
// a delayed link, does the client's world actually hold projectiles while its
// agent is firing? (The render just draws client.state().projectiles.)
TEST(NetSessionTest, ClientHoldsProjectilesWhileFiring) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    std::uint64_t const bot = server.addAgent(makeAgent(6000.0, 5000.0));
    GameClient client(map, ego, server.state(), 512);
    LinkConditions cond;
    cond.latency_ticks = 4;
    cond.seed = 7;
    LoopbackLink link(cond);

    int max_client_projectiles = 0;
    int max_server_projectiles = 0;
    std::int64_t last_applied = -1;
    for (int t = 1; t <= 300; ++t) {
        link.advance();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            WorldState snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState const stamped = client.predict(egoInput(t));
        link.client().send(serializePlayerInput(stamped));
        for (std::vector<std::byte> const& dg : link.server().receive()) {
            server.setInput(ego, deserializePlayerInput(dg));
        }
        server.setInput(bot, botInput(t));
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
        max_client_projectiles =
            std::max(max_client_projectiles, static_cast<int>(client.state().projectiles.size()));
        max_server_projectiles =
            std::max(max_server_projectiles, static_cast<int>(server.state().projectiles.size()));
    }
    EXPECT_GT(max_server_projectiles, 0) << "server never had projectiles (test setup)";
    EXPECT_GT(max_client_projectiles, 0) << "client never held a projectile to render";
}

// The important case for "host projectiles/explosions don't show on the client":
// a projectile fired by an agent the client does NOT control (so it can't
// predict it -- it must come from snapshots). The bot fires; the ego (client's
// agent) doesn't. Does the client's world end up holding the bot's projectile?
TEST(NetSessionTest, ClientSeesProjectilesFromAnUnpredictedAgent) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    std::uint64_t const bot = server.addAgent(makeAgent(6000.0, 5000.0));
    GameClient client(map, ego, server.state(), 512);
    LinkConditions cond;
    cond.latency_ticks = 4;
    cond.seed = 11;
    LoopbackLink link(cond);

    auto bot_fires = [](int t) {
        PlayerInputState in;
        in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        in.fire_held = true;
        in.desired_weapon = WeaponType::k_chaingun;
        in.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};  // toward the ego
        in.dash_double_tap_window = 250'000'000 * ns;
        return in;
    };

    int max_client_bot_projectiles = 0;
    std::int64_t last_applied = -1;
    for (int t = 1; t <= 300; ++t) {
        link.advance();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            WorldState snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState idle;  // the ego (client's agent) does NOT fire
        idle.dash_double_tap_window = 250'000'000 * ns;
        PlayerInputState const stamped = client.predict(idle);
        link.client().send(serializePlayerInput(stamped));
        for (std::vector<std::byte> const& dg : link.server().receive()) {
            server.setInput(ego, deserializePlayerInput(dg));
        }
        server.setInput(bot, bot_fires(t));
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
        // Count only projectiles owned by the bot in the client's world.
        int bot_projectiles = 0;
        for (ProjectileState const& p : client.state().projectiles)
            if (p.owner == bot) ++bot_projectiles;
        max_client_bot_projectiles = std::max(max_client_bot_projectiles, bot_projectiles);
    }
    EXPECT_GT(max_client_bot_projectiles, 0)
        << "client never saw the bot's (server-authoritative) projectiles";
}

// Faithful to the app's --connect client: it JOINS mid-game, so (a) its world
// starts at the host's current (high) tick, and (b) its own agent is NOT the
// front of the vector (the host ego + bots precede it). Reproduce that and check
// its fired projectiles survive to be rendered.
TEST(NetSessionTest, JoinerHoldsProjectilesMidGame) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const host_ego = server.addAgent(makeAgent(0.0, 5000.0));
    server.addAgent(makeAgent(2000.0, 5000.0));  // a bot
    // The host has already been running for a while when the joiner connects.
    for (int t = 1; t <= 400; ++t) {
        server.setInput(host_ego, PlayerInputState{});
        server.tick();
    }
    std::uint64_t const joiner = server.addAgent(makeAgent(6000.0, 5000.0));  // last in the vector
    GameClient client(map, joiner, server.state(), 512);  // starts at the host's high tick
    LinkConditions cond;
    cond.latency_ticks = 4;
    cond.seed = 3;
    LoopbackLink link(cond);

    auto joiner_fires = [&](int t) {
        PlayerInputState in = egoInput(t);  // has fire_held + chaingun
        in.timestamp =
            tickFromNanos(toNanos(server.state().tick) + t * k_tick_ns);  // high, wall-ish
        return in;
    };

    int max_joiner_projectiles = 0;
    int client_ticks_with_proj = 0;
    int server_ticks_with_proj = 0;
    std::int64_t last_applied = -1;
    for (int t = 1; t <= 300; ++t) {
        link.advance();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            WorldState snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState const stamped = client.predict(joiner_fires(t));
        link.client().send(serializePlayerInput(stamped));
        for (std::vector<std::byte> const& dg : link.server().receive()) {
            server.setInput(joiner, deserializePlayerInput(dg));
        }
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
        int joiner_projectiles = 0;
        for (ProjectileState const& p : client.state().projectiles)
            if (p.owner == joiner) ++joiner_projectiles;
        max_joiner_projectiles = std::max(max_joiner_projectiles, joiner_projectiles);
        if (joiner_projectiles > 0) ++client_ticks_with_proj;
        int server_joiner_projectiles = 0;
        for (ProjectileState const& p : server.state().projectiles)
            if (p.owner == joiner) ++server_joiner_projectiles;
        if (server_joiner_projectiles > 0) ++server_ticks_with_proj;
    }
    EXPECT_GT(max_joiner_projectiles, 0) << "mid-game joiner's own projectiles never appear";
    // The client should hold its own projectiles on at least as many ticks as
    // the server does (it predicts them immediately, so typically MORE) -- i.e.
    // no flicker/gap that would make them invisible. (Measured ~40 vs 33.)
    EXPECT_GE(client_ticks_with_proj, server_ticks_with_proj)
        << "client " << client_ticks_with_proj << " vs server " << server_ticks_with_proj;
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

// THE convergence property of tick-tagged input + client lead (the fix for the
// ego rubber-band, netcode_fix_plan.md F1): with a passive world (no agent the
// client can't predict), a lossless latency-only link, and the client leading
// by latency+1 so every tagged input reaches the server before its tick,
// prediction is exact -- so every snapshot reconciliation must leave the
// client's world bit-identical (a no-op). Before the fix this failed on every
// snapshot: the server applied inputs at arrival ticks, not their predicted
// ticks, so even a perfect client lost ~latency of input per correction.
TEST(NetSessionTest, CorrectionsAreNoOpsWhenPredictionIsPerfect) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    server.addAgent(makeAgent(6000.0, 5000.0));  // passive bot: never any input
    GameClient client(map, ego, server.state(), 512);
    constexpr int k_latency = 3;
    constexpr int k_lead = k_latency + 1;
    LinkConditions cond;
    cond.latency_ticks = k_latency;
    LoopbackLink link(cond);

    int corrections_checked = 0;
    std::int64_t last_applied = -1;
    for (int t = 1; t <= 300; ++t) {
        link.advance();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) <= last_applied) continue;
            last_applied = toNanos(snap.tick);
            std::vector<std::int64_t> const before = worldSignature(client.state());
            client.applySnapshot(snap);
            EXPECT_EQ(before, worldSignature(client.state()))
                << "reconciliation was not a no-op at loop " << t;
            ++corrections_checked;
        }
        // Pace the client k_lead ticks ahead of the server. During the ramp-up
        // the pipeline isn't primed (those tags arrive late, drop, and the
        // server coasts its default input), so predict with the same default;
        // the real input pattern starts once every tag can arrive on time.
        std::int64_t const target = (static_cast<std::int64_t>(t) + k_lead) * k_tick_ns;
        while (toNanos(client.tick()) < target) {
            PlayerInputState const raw = t <= k_lead + k_latency ? PlayerInputState{} : egoInput(t);
            PlayerInputState const stamped = client.predict(raw);
            link.client().send(serializePlayerInput(stamped));
        }
        for (std::vector<std::byte> const& dg : link.server().receive()) {
            server.queueInput(ego, deserializePlayerInput(dg));
        }
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
    }
    EXPECT_GT(corrections_checked, 40);  // the property was actually exercised
    // Only the unprimed ramp-up tags may drop as late; steady state loses none.
    EXPECT_LE(server.lateInputsDropped(), k_lead + k_latency);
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
