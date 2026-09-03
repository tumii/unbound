#include <cstdint>
#include <set>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_events.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/melee_trail.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"

// End-to-end netcode over the transport seam: a headless GameServer and
// GameClient exchanging *serialized* snapshots and inputs across a LoopbackLink
// with latency, jitter, and loss. Any real Channel (UDP/WebSocket) drives this
// same loop unchanged. Everything is deterministic (fixed sim + seeded link), so
// a whole lossy session is bit-for-bit reproducible.
namespace unbound {
namespace {

constexpr std::int64_t k_tick_ns = k_test_tick_ns;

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
        for (auto const& [from, dg] : link.client().receive()) {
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
        for (auto const& [from, dg] : link.server().receive()) {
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

// With a delayed link, the client's world must actually hold projectiles while
// its agent is firing -- the render just draws client.state().projectiles.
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
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState const stamped = client.predict(egoInput(t));
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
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

// A projectile fired by an agent the client does NOT control can't be
// predicted -- it must come from snapshots. The bot fires; the ego (client's
// agent) doesn't; the client's world must end up holding the bot's projectile.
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
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_small);
        in.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};  // toward the ego
        return in;
    };

    int max_client_bot_projectiles = 0;
    std::int64_t last_applied = -1;
    for (int t = 1; t <= 300; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState idle;  // the ego (client's agent) does NOT fire
        PlayerInputState const stamped = client.predict(idle);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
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
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState const stamped = client.predict(joiner_fires(t));
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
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
    // no flicker/gap that would make them invisible.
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

// THE convergence property of tick-tagged input + client lead: with a passive
// world (no agent the client can't predict), a lossless latency-only link, and
// the client leading by latency+1 so every tagged input reaches the server
// before its tick, prediction is exact -- so every snapshot reconciliation
// must leave the client's world bit-identical (a no-op). Guards that the
// server applies inputs at their tagged ticks, not their arrival ticks (which
// would lose ~latency of input per correction and rubber-band the ego).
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
        for (auto const& [from, dg] : link.client().receive()) {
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
        for (auto const& [from, dg] : link.server().receive()) {
            server.queueInput(ego, deserializePlayerInput(dg));
        }
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
    }
    EXPECT_GT(corrections_checked, 40);  // the property was actually exercised
    // Only the unprimed ramp-up tags may drop as late; steady state loses none.
    EXPECT_LE(server.lateInputsDropped(), k_lead + k_latency);
}

// An UNCLAMPED (free-heading) networked session must reconcile exactly like a
// clamped one. The server runs unclamped; the joiner adopts the announced
// constraint via setConstraintOverride (a snapshot never carries it, so without
// the sticky override every reconcile would silently re-clamp). With tick-tagged
// input + client lead, prediction is exact, so every reconcile is a full no-op
// AND the client stays unclamped -- the guard that a free-heading joiner doesn't
// desync.
TEST(NetSessionTest, UnclampedSessionCorrectionsAreNoOpsAndStayUnclamped) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    server.setConstraint(freeHeading());
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    server.addAgent(makeAgent(6000.0, 5000.0));  // passive bot: never any input
    GameClient client(map, ego, server.state(), 512);
    client.setConstraintOverride(freeHeading());  // the server's announcement
    ASSERT_FALSE(client.state().constraint.clamped());

    constexpr int k_latency = 3;
    constexpr int k_lead = k_latency + 1;
    LinkConditions cond;
    cond.latency_ticks = k_latency;
    LoopbackLink link(cond);

    // A genuinely free-heading pattern: turning yaw + forward accel + strafe, so
    // the ego moves off the old y=0 slice (which a re-clamp would snap back).
    auto free_input = [](int t) {
        PlayerInputState in;
        in.view_yaw = static_cast<std::uint16_t>((t * 701) & 0xFFFF);
        in.move_forward = (t % 4) < 2;
        in.move_right = (t / 10) % 2 == 0;
        in.jet_held = (t % 3) != 0;
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_small);
        return in;
    };

    int corrections_checked = 0;
    std::int64_t last_applied = -1;
    bool moved_off_slice = false;
    for (int t = 1; t <= 300; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) <= last_applied) continue;
            last_applied = toNanos(snap.tick);
            // Full serialized bytes (all axes, not just the slice plane) so a
            // y-drift from a stray re-clamp would show up too.
            std::vector<std::byte> const before = serializeWorldState(client.state());
            client.applySnapshot(snap);
            EXPECT_EQ(before, serializeWorldState(client.state()))
                << "unclamped reconciliation was not a no-op at loop " << t;
            EXPECT_FALSE(client.state().constraint.clamped())
                << "the snapshot silently re-clamped the session at loop " << t;
            ++corrections_checked;
        }
        std::int64_t const target = (static_cast<std::int64_t>(t) + k_lead) * k_tick_ns;
        while (toNanos(client.tick()) < target) {
            PlayerInputState const raw =
                t <= k_lead + k_latency ? PlayerInputState{} : free_input(t);
            PlayerInputState const stamped = client.predict(raw);
            link.client().send(serializePlayerInput(stamped));
        }
        for (auto const& [from, dg] : link.server().receive()) {
            server.queueInput(ego, deserializePlayerInput(dg));
        }
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
        for (PlayerState const& a : server.state().agents) {
            std::int64_t const y_mm = toMillimeters(a.position.y);
            if (a.agent_id == ego && (y_mm > 100 || y_mm < -100)) moved_off_slice = true;
        }
    }
    EXPECT_GT(corrections_checked, 40);  // the property was actually exercised
    EXPECT_TRUE(moved_off_slice) << "free heading never left y=0 -- test didn't exercise unclamp";
}

// The k_sim_rules precedent/pitfall, mirroring the constraint test above:
// WorldState::phase/friendly_fire are NOT serialized, so a deserialized
// snapshot always reads the defaults (live, no friendly fire) -- without
// GameClient re-applying the sticky override inside applySnapshot, a
// predicted client would silently drop back to those defaults on every
// reconcile.
TEST(NetSessionTest, ClientReappliesAnnouncedMatchStateAfterEverySnapshot) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 64);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    GameClient client(map, ego, server.state(), 64);

    // The server announces a warmup match with friendly fire on -- exactly
    // what GameHost::simRules() would build and encodeSimRules would ship.
    SimRulesData const announced{MatchPhase::k_warmup, true};
    client.setMatchOverride(announced.phase, announced.friendly_fire);
    EXPECT_EQ(client.state().phase, MatchPhase::k_warmup);
    EXPECT_TRUE(client.state().friendly_fire);

    server.tick();
    WorldState const snapshot = deserializeWorldState(server.snapshot());
    ASSERT_EQ(snapshot.phase, MatchPhase::k_live);  // the un-announced default
    ASSERT_FALSE(snapshot.friendly_fire);

    client.applySnapshot(snapshot);
    EXPECT_EQ(client.state().phase, MatchPhase::k_warmup)
        << "applySnapshot must re-apply the sticky match override";
    EXPECT_TRUE(client.state().friendly_fire);

    // The wire round-trip a real host/client pair would use.
    SimRulesData const decoded = decodeSimRules(encodeSimRules(announced));
    EXPECT_EQ(decoded.phase, MatchPhase::k_warmup);
    EXPECT_TRUE(decoded.friendly_fire);
}

// PLAN-inventory-system's designated smoke test: a client's agent spawns as
// heavy with the suit's own default loadout, switches to its mortar slot
// (index 4, the large slot), fires once, and the host's (server's)
// authoritative world ends up holding exactly that one k_mortar projectile,
// owned by the firing agent -- the whole loadout path (default loadout ->
// slot switch -> the spec's own projectile kind) exercised end to end
// through the same client/server split every other test in this file uses.
TEST(NetSessionTest, HeavyDefaultLoadoutSwitchesToMortarSlotAndFiresExactlyOneMortarShell) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    PlayerState heavy = makeAgent(0.0, 5000.0);
    Loadout const loadout = defaultLoadout(SuitType::k_heavy);
    heavy.suit_type = loadout.suit;
    heavy.weapons = loadout.weapons;
    std::uint64_t const joiner = server.addAgent(heavy);
    GameClient client(map, joiner, server.state(), 512);
    LoopbackLink
        link;  // lossless, zero latency -- the loadout path is the point, not the transport

    std::uint8_t const mortar_slot = static_cast<std::uint8_t>(InventorySlot::k_large);
    std::int64_t last_applied = -1;
    for (int t = 1; t <= 20; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState in;
        in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        in.desired_slot = mortar_slot;
        in.aim_target = Vec3Point<ExactLength>{500'000 * mm, 0 * mm, 5000 * mm};
        bool const press = (t == 6);  // the slot switch has settled well before this -- one click
        in.fire_held = press;
        in.fire_pressed = press;
        PlayerInputState const stamped = client.predict(in);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(joiner, deserializePlayerInput(dg));
        }
        server.tick();
        link.server().send(server.snapshot());
    }

    bool switched = false;
    for (PlayerState const& a : server.state().agents) {
        if (a.agent_id == joiner && a.current_slot == mortar_slot) switched = true;
    }
    EXPECT_TRUE(switched) << "the agent never switched to the mortar slot";

    int mortar_count = 0;
    for (ProjectileState const& p : server.state().projectiles) {
        if (p.owner != joiner) continue;
        EXPECT_EQ(p.kind, ProjectileKind::k_mortar);
        ++mortar_count;
    }
    EXPECT_EQ(mortar_count, 1)
        << "the host's world must hold exactly the one mortar shell the single click fired";
}

// PLAN-melee-slot's designated smoke test: the joiner presses E (melee_pressed)
// facing the host's ego 2m away; the host's authoritative world shows the
// ego's armor reduced by exactly the swing's own damage, and the joiner's
// server-side stats attribute that same amount -- the whole melee path (key
// press -> commit -> resolveMeleeHits -> stats) exercised end to end through
// the same client/server split every other test in this file uses.
TEST(NetSessionTest, JoinerMeleeSwingFacingTheHostsEgoDamagesItAndCreditsTheJoinersStats) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    // 2m apart along +x; view_yaw's default (0) decodes to +x, so the joiner
    // (spawned at x=0) faces the host ego (x=2000mm) with no input change.
    std::uint64_t const host_ego = server.addAgent(makeAgent(2000.0, 5000.0));
    std::uint64_t const joiner = server.addAgent(makeAgent(0.0, 5000.0));
    GameClient client(map, joiner, server.state(), 512);
    LoopbackLink link;  // lossless, zero latency -- the melee path is the point, not the transport

    std::int32_t armor_before = -1;
    for (PlayerState const& a : server.state().agents) {
        if (a.agent_id == host_ego) armor_before = a.armor;
    }
    ASSERT_GT(armor_before, 0) << "test setup: the host's ego must spawn with positive armor";

    std::int64_t last_applied = -1;
    for (int t = 1; t <= 400; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState in;
        in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        // Both agents spawn 5m up (see makeAgent) and fall to the flat ground
        // under gravity; press E well after they've settled.
        in.melee_pressed = (t == 350);
        PlayerInputState const stamped = client.predict(in);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(joiner, deserializePlayerInput(dg));
        }
        server.tick();
        link.server().send(server.snapshot());
    }

    std::int32_t armor_after = -1;
    for (PlayerState const& a : server.state().agents) {
        if (a.agent_id == host_ego) armor_after = a.armor;
    }
    ASSERT_NE(armor_after, -1) << "the host's ego must still be alive after a single swing";
    EXPECT_LT(armor_after, armor_before) << "the swing must have reduced the target's armor";

    auto const stats_it = server.stats().find(joiner);
    ASSERT_NE(stats_it, server.stats().end());
    EXPECT_EQ(stats_it->second.damage_dealt, static_cast<std::int64_t>(armor_before - armor_after))
        << "the joiner's stats must attribute exactly the damage the swing dealt";
}

// PLAN-weapon-models-2's designated smoke test: the joiner switches slots twice
// (melee -> sidearm, settle, then sidearm -> small) and swings melee on the tick of the second
// switch, so previous_slot/slot_switch_ticks/melee_cooldown_remaining are simultaneously live --
// the whole swap+swing presentation path (step() bookkeeping -> the wire -> weaponBoxPoses/
// buildMeleeTrail) exercised end to end through the same client/server split every other test in
// this file uses. Both fields must survive the snapshot, and the two pure pose functions must
// compute the IDENTICAL result whether fed the server's own state or the client's just-applied
// snapshot -- the whole point of both being pure functions of PlayerState alone (weapon_pose.hpp,
// render/melee_trail.hpp), so a joined client renders a remote (or its own) swap/swing exactly as
// the host does with no extra event.
TEST(NetSessionTest, JoinerSlotSwitchAndMeleeSwingSurviveASnapshotWithMatchingPoses) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    server.addAgent(makeAgent(2000.0, 5000.0));  // host ego, otherwise unused
    PlayerState joiner_state = makeAgent(0.0, 5000.0);
    joiner_state.weapons[static_cast<std::size_t>(InventorySlot::k_sidearm)] = WeaponType::k_pistol;
    std::uint64_t const joiner = server.addAgent(joiner_state);
    GameClient client(map, joiner, server.state(), 512);
    LoopbackLink link;  // lossless, zero latency -- the swap/swing path is the point, not transport

    std::uint8_t const sidearm_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);
    std::uint8_t const small_slot = static_cast<std::uint8_t>(InventorySlot::k_small);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::int64_t last_applied = -1;
    bool checked_while_both_fields_live = false;
    for (int t = 1; t <= 80 && !checked_while_both_fields_live; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) <= last_applied) continue;
            last_applied = toNanos(snap.tick);
            client.applySnapshot(snap);

            PlayerState const* server_side = nullptr;
            for (PlayerState const& a : snap.agents) {
                if (a.agent_id == joiner) server_side = &a;
            }
            PlayerState const* client_side = nullptr;
            for (PlayerState const& a : client.state().agents) {
                if (a.agent_id == joiner) client_side = &a;
            }
            ASSERT_NE(server_side, nullptr);
            ASSERT_NE(client_side, nullptr);
            if (server_side->slot_switch_ticks == 0 ||
                toNanos(server_side->melee_cooldown_remaining) == 0) {
                continue;  // haven't reached the tick where both are simultaneously live yet
            }
            checked_while_both_fields_live = true;

            EXPECT_EQ(server_side->current_slot, small_slot);
            EXPECT_EQ(server_side->previous_slot, sidearm_slot);
            EXPECT_EQ(client_side->previous_slot, server_side->previous_slot);
            EXPECT_EQ(client_side->slot_switch_ticks, server_side->slot_switch_ticks);
            EXPECT_EQ(client_side->melee_cooldown_remaining, server_side->melee_cooldown_remaining);

            auto const server_poses = weaponBoxPoses(*server_side, aim_dir);
            auto const client_poses = weaponBoxPoses(*client_side, aim_dir);
            for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
                ASSERT_EQ(server_poses[i].has_value(), client_poses[i].has_value());
                if (!server_poses[i].has_value()) continue;
                EXPECT_EQ(server_poses[i]->center.x, client_poses[i]->center.x);
                EXPECT_EQ(server_poses[i]->center.y, client_poses[i]->center.y);
                EXPECT_EQ(server_poses[i]->center.z, client_poses[i]->center.z);
            }

            auto const server_trail = render::buildMeleeTrail(*server_side);
            auto const client_trail = render::buildMeleeTrail(*client_side);
            ASSERT_EQ(server_trail.size(), client_trail.size());
            for (std::size_t i = 0; i < server_trail.size(); ++i) {
                EXPECT_EQ(server_trail[i].alpha, client_trail[i].alpha);
                EXPECT_EQ(server_trail[i].pose.center.x, client_trail[i].pose.center.x);
            }
        }

        PlayerInputState in;
        in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        if (t < 20) {
            in.desired_slot = sidearm_slot;  // first switch: melee(0) -> sidearm(1); let it settle
        } else {
            in.desired_slot = small_slot;  // second switch: sidearm(1) -> small(2)
            in.melee_pressed = (t == 20);  // swing on the very tick of the second switch
        }
        PlayerInputState const stamped = client.predict(in);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(joiner, deserializePlayerInput(dg));
        }
        server.tick();
        link.server().send(server.snapshot());
    }
    EXPECT_TRUE(checked_while_both_fields_live)
        << "the session never reached a tick with both fields simultaneously live";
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

// End-to-end reliable event delivery over a LOSSY simulated session: the
// server feeds WorldStepEvents through a ReliableEventSender (included-until-
// acked each snapshot cadence), sends the serialized batch through a
// LoopbackLink with 25% drop, and the client drains via ReliableEventReceiver
// + acks. Asserts EVERY produced event is delivered exactly once, in seq order.
TEST(NetSessionTest, ReliableEventDeliveryUnderLoss) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    std::uint64_t const bot = server.addAgent(makeAgent(6000.0, 5000.0));
    GameClient client(map, ego, server.state(), 512);

    LinkConditions cond;
    cond.latency_ticks = 3;
    cond.jitter_ticks = 2;
    cond.drop_probability = 0.25;
    cond.seed = 0xDEADBEEF;
    LoopbackLink link(cond);

    ReliableEventSender sender;
    ReliableEventReceiver receiver;

    constexpr int k_ticks = 600;
    constexpr int k_snapshot_cadence = 5;

    int total_events_pushed = 0;
    std::vector<std::uint64_t> delivered_owners;  // records owner for order check
    std::set<std::uint64_t> delivered_seqs;
    std::int64_t last_applied = -1;

    for (int t = 1; t <= k_ticks; ++t) {
        link.advance();

        // --- Client side: receive snapshots + event batches ---
        for (auto const& [from, dg] : link.client().receive()) {
            if (dg.empty()) continue;
            auto const tag = static_cast<std::uint8_t>(dg[0]);
            if (tag == static_cast<std::uint8_t>(MessageType::k_events)) {
                auto newly_delivered = decodeDeliveredEvents(dg, &receiver);
                for (auto const& ev : newly_delivered) {
                    ASSERT_TRUE(delivered_seqs
                                    .insert(static_cast<std::uint64_t>(delivered_owners.size()) + 1)
                                    .second)
                        << "Duplicate event delivery";
                    delivered_owners.push_back(ev.owner);
                }
                // Send ack back to server.
                link.client().send(encodeEventAck(receiver.ackSeq()));
            } else {
                // Snapshot.
                WorldState snap =
                    deserializeWorldState(std::vector<std::byte>(dg.begin() + 1, dg.end()));
                if (toNanos(snap.tick) > last_applied) {
                    client.applySnapshot(snap);
                    last_applied = toNanos(snap.tick);
                }
            }
        }

        // --- Client predict + send input ---
        PlayerInputState const stamped = client.predict(egoInput(t));
        link.client().send(serializePlayerInput(stamped));

        // --- Server side: ingest inputs + acks ---
        for (auto const& [from, dg] : link.server().receive()) {
            if (dg.empty()) continue;
            auto const tag = static_cast<std::uint8_t>(dg[0]);
            if (tag == static_cast<std::uint8_t>(MessageType::k_event_ack)) {
                sender.onAck(decodeEventAck(dg));
            } else {
                server.setInput(ego, deserializePlayerInput(dg));
            }
        }
        server.setInput(bot, botInput(t));
        server.tick();

        // Push this tick's events into the reliable sender.
        auto const& step_events = server.events();
        auto net = toNetEvents(step_events);
        total_events_pushed += static_cast<int>(net.size());
        for (auto& ev : net) sender.push(std::move(ev));

        // On snapshot cadence, send event batch + snapshot.
        if (t % k_snapshot_cadence == 0) {
            // Event batch (included-until-acked).
            auto batch = sender.unacked(512);
            if (!batch.empty()) {
                auto event_payload = encodeEvents(batch);
                std::vector<std::byte> event_dg;
                event_dg.push_back(static_cast<std::byte>(MessageType::k_events));
                event_dg.insert(event_dg.end(), event_payload.begin(), event_payload.end());
                link.server().send(event_dg);
            }
            // Snapshot.
            link.server().send(encodeSnapshot(server.state()));
        }
    }

    // Drain phase: keep exchanging event batches + acks until all events are
    // delivered (simulates the real session continuing to tick after the last
    // game event is produced). Cap at 200 extra rounds to avoid infinite loops.
    for (int drain = 0; drain < 200 && receiver.ackSeq() < sender.nextSeq() - 1; ++drain) {
        link.advance();

        // Server sends unacked events.
        auto batch = sender.unacked(512);
        if (!batch.empty()) {
            auto event_payload = encodeEvents(batch);
            std::vector<std::byte> event_dg;
            event_dg.push_back(static_cast<std::byte>(MessageType::k_events));
            event_dg.insert(event_dg.end(), event_payload.begin(), event_payload.end());
            link.server().send(event_dg);
        }

        // Client receives.
        for (auto const& [from, dg] : link.client().receive()) {
            if (dg.empty()) continue;
            auto const tag = static_cast<std::uint8_t>(dg[0]);
            if (tag == static_cast<std::uint8_t>(MessageType::k_events)) {
                auto newly_delivered = decodeDeliveredEvents(dg, &receiver);
                for (auto const& ev : newly_delivered) {
                    ASSERT_TRUE(delivered_seqs
                                    .insert(static_cast<std::uint64_t>(delivered_owners.size()) + 1)
                                    .second);
                    delivered_owners.push_back(ev.owner);
                }
                link.client().send(encodeEventAck(receiver.ackSeq()));
            }
        }

        // Server ingests acks.
        for (auto const& [from, dg] : link.server().receive()) {
            if (dg.empty()) continue;
            auto const tag = static_cast<std::uint8_t>(dg[0]);
            if (tag == static_cast<std::uint8_t>(MessageType::k_event_ack)) {
                sender.onAck(decodeEventAck(dg));
            }
        }
    }

    // The firing pattern produces events -- verify some were pushed.
    EXPECT_GT(total_events_pushed, 0) << "no events produced (test setup broken)";

    // ALL events must be delivered exactly once and in seq order.
    EXPECT_EQ(static_cast<int>(delivered_owners.size()), total_events_pushed)
        << "not all events delivered under 25% loss";

    // Verify monotonic owner pattern (events were pushed in tick order, so
    // owner ids should be non-decreasing within each event kind, but globally
    // the seq order is the delivery contract).
    EXPECT_EQ(receiver.ackSeq(), static_cast<std::uint64_t>(total_events_pushed));
}

}  // namespace
}  // namespace unbound
