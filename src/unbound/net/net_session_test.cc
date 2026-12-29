/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_groups.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// End-to-end netcode over the transport seam: a headless GameServer and
// GameClient exchanging *serialized* snapshots and inputs across a LoopbackLink
// with latency, jitter, and loss. Any real Channel (UDP) drives this
// same loop unchanged. Everything is deterministic (fixed sim + seeded link), so
// a whole lossy session is bit-for-bit reproducible.
namespace unbound {
namespace {

/// \brief Predicts one tick of `client` from `input` and sends what a joining client sends for it
///   through `channel`: the stamped controls (k_inputs) and, when the tick acted, its actions
///   (k_actions).
void sendPredicted(GameClient& client, PlayerInputState const& input, Channel& channel) {
    PredictedTick const predicted = client.predict(input);
    channel.send(encodeInputs({predicted.controls}));
    if (!predicted.actions.empty()) channel.send(encodeActions(predicted.actions));
}

/// \brief Queues one client datagram on `server` for the authored `agent`, as GameHost routes it:
///   k_actions to queueActions, k_inputs to queueControls.
void queueAuthored(GameServer& server, std::uint64_t agent,
                   std::vector<std::byte> const& datagram) {
    if (messageType(datagram) == MessageType::k_actions) {
        server.queueActions(agent, decodeActions(datagram));
        return;
    }
    for (PlayerControls const& controls : decodeInputs(datagram)) {
        server.queueControls(agent, controls);
    }
}

/// \brief `input` stamped with the tick `client.predict(input)` produced -- what the caller sends
///   on the input wire.
PlayerInputState predictStamped(GameClient& client, PlayerInputState input) {
    input.controls.tick = client.predict(input).controls.tick;
    return input;
}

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
        PlayerInputState const stamped = predictStamped(client, egoInput(t));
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
        PlayerInputState const stamped = predictStamped(client, egoInput(t));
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
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        in.controls.fire_held = true;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.controls.aim_target =
            Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};  // toward the ego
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
        PlayerInputState const stamped = predictStamped(client, idle);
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
            if (p.spawn.owner == bot) ++bot_projectiles;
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
        in.controls.fire_held = true;
        in.controls.tick =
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
        PlayerInputState const stamped = predictStamped(client, joiner_fires(t));
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(joiner, deserializePlayerInput(dg));
        }
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
        int joiner_projectiles = 0;
        for (ProjectileState const& p : client.state().projectiles)
            if (p.spawn.owner == joiner) ++joiner_projectiles;
        max_joiner_projectiles = std::max(max_joiner_projectiles, joiner_projectiles);
        if (joiner_projectiles > 0) ++client_ticks_with_proj;
        int server_joiner_projectiles = 0;
        for (ProjectileState const& p : server.state().projectiles)
            if (p.spawn.owner == joiner) ++server_joiner_projectiles;
        if (server_joiner_projectiles > 0) ++server_ticks_with_proj;
    }
    EXPECT_GT(max_joiner_projectiles, 0) << "mid-game joiner's own projectiles never appear";
    // The client should hold its own projectiles on at least as many ticks as
    // the server does (it predicts them immediately, so typically MORE) -- i.e.
    // no flicker/gap that would make them invisible.
    EXPECT_GE(client_ticks_with_proj, server_ticks_with_proj)
        << "client " << client_ticks_with_proj << " vs server " << server_ticks_with_proj;
}

// Smoke test: a client holds fire on its chaingun for a second through the authored
// wire (k_inputs + k_actions). Its rounds reach the server, and the spin it predicted for a tick
// equals the server's spin at that tick.
TEST(NetSessionTest, AClientsHeldChaingunSpinsUpIdenticallyOnTheServerAndItsRoundsArrive) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    PlayerState shooter_spawn = makeAgent(0.0, 5000.0);
    shooter_spawn.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    std::uint64_t const ego = server.addAgent(shooter_spawn);
    server.setAuthored(ego);
    GameClient client(map, ego, server.state(), 512);
    constexpr int k_latency = 1;
    constexpr int k_lead = k_latency + 1;
    LinkConditions cond;
    cond.latency_ticks = k_latency;
    LoopbackLink link(cond);

    auto spin_of = [&](WorldState const& w) -> std::optional<NanosecondI64> {
        for (PlayerState const& a : w.agents) {
            if (a.spawn.agent_id == ego) return a.live.slots.spin_ns;
        }
        return std::nullopt;
    };

    std::vector<std::pair<std::int64_t, NanosecondI64>> predicted;
    int compared = 0;
    bool reached_full_spin = false;
    int const one_second = static_cast<int>(1'000'000'000 / k_tick_ns);
    int const ramp = k_lead + k_latency;
    for (int t = 1; t <= ramp + one_second; ++t) {
        link.advance();
        // Pace the client k_lead ticks ahead, as CorrectionsAreNoOpsWhenPredictionIsPerfect does.
        std::int64_t const target = (static_cast<std::int64_t>(t) + k_lead) * k_tick_ns;
        while (toNanos(client.tick()) < target) {
            PlayerInputState in = egoInput(t);
            in.controls.fire_held = t > ramp;
            sendPredicted(client, in, link.client());
            std::optional<NanosecondI64> const mine = spin_of(client.state());
            ASSERT_TRUE(mine.has_value());
            predicted.emplace_back(toNanos(client.state().tick), *mine);
        }
        for (auto const& [from, dg] : link.server().receive()) queueAuthored(server, ego, dg);
        server.tick();
        std::optional<NanosecondI64> const theirs = spin_of(server.state());
        ASSERT_TRUE(theirs.has_value());
        for (auto const& [tick_ns, spin] : predicted) {
            if (tick_ns != toNanos(server.state().tick)) continue;
            EXPECT_EQ(spin, *theirs) << "tick " << tick_ns;
            ++compared;
        }
        if (*theirs == weaponSpinup(weapon::WeaponType::k_chaingun_s)) reached_full_spin = true;
    }
    EXPECT_GT(compared, one_second / 2) << "too few ticks lined up to compare";
    EXPECT_TRUE(reached_full_spin);
    PlayerState const* shooter = nullptr;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == ego) shooter = &a;
    }
    ASSERT_NE(shooter, nullptr);
    EXPECT_GT(shooter->live.projectiles_spawned, 0u)
        << "the client's rounds never reached the server";
}

// Smoke test: a deployable the host adds between ticks
// reaches the client on its next snapshot; the client's OWN shot
// (predicted locally, applied server-side through the ordinary input path)
// destroys it on the host; and the client's list is empty again once a
// snapshot taken after the destruction arrives.
TEST(NetSessionTest, HostDeployableSyncsAndTheClientsOwnShotDestroysItOnTheHost) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    GameClient client(map, ego, server.state(), 512);
    LinkConditions cond;
    cond.latency_ticks = 2;
    cond.seed = 5;
    LoopbackLink link(cond);

    // Sits exactly on egoInput's own fixed aim_target (6000, 0, 1500): the
    // fired round's launch direction is re-derived toward that absolute
    // world point from wherever the muzzle actually is (see
    // spawnFiredProjectile's own doc comment), so every shot converges on it
    // regardless of the ego's drift.
    DeployableState d;
    d.live.center = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
    d.spawn.half_extents = Vec3<ExactLength>{500 * mm, 500 * mm, 500 * mm};
    // Enough hitpoints to survive past the first few periodic snapshots
    // (each landed round does a modest amount of kinetic-energy damage), so
    // the client actually observes it intact before it is eventually
    // destroyed.
    d.live.hitpoints = 200;
    d.spawn.hitpoints_max = 200;
    std::uint64_t const deployable_id = server.addDeployable(d);
    ASSERT_NE(deployable_id, 0u);

    std::int64_t last_applied = -1;
    bool client_saw_it = false;
    bool client_saw_it_gone_after_having_it = false;
    for (int t = 1; t <= 400; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState const stamped = predictStamped(client, egoInput(t));
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(ego, deserializePlayerInput(dg));
        }
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());

        if (!client.state().deployables.empty()) {
            client_saw_it = true;
        } else if (client_saw_it) {
            client_saw_it_gone_after_having_it = true;
        }
    }

    EXPECT_TRUE(client_saw_it) << "the client's snapshot never carried the host's deployable";
    EXPECT_TRUE(server.state().deployables.empty())
        << "the host's own copy was never destroyed by the client's shot";
    EXPECT_TRUE(client_saw_it_gone_after_having_it)
        << "the client's list never emptied out once the deployable was destroyed";
}

// Smoke test: a protector turret (the arm's own placement path is exercised end
// to end by physics_world_test.cc) syncs from the host to the client, and a disc the client fires
// at it -- a large, non-`isSmall` projectile, the turret's own documented target class -- gets
// tracked and shot down by the turret's chaingun rounds; the host-side explosion this produces is
// what the client's own synced world eventually reflects too (no lingering disc survives either
// side).
TEST(NetSessionTest, ClientSeesTheHostsProtectorAndItsFireShootsDownTheClientsDisc) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);

    PlayerState shooter = makeAgent(0.0, 5000.0);
    shooter.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_disc_launcher_s;
    std::uint64_t const ego = server.addAgent(shooter);
    GameClient client(map, ego, server.state(), 512);

    // World-owned (owner 0, team 0), sitting exactly on egoInput's own fixed aim_target, so every
    // disc the shooter fires converges on it and starts out already within the 10m track radius.
    DeployableState turret;
    turret.spawn.kind = DeployableKind::k_protector_turret;
    turret.live.center = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
    turret.spawn.half_extents = deployableHalfExtents(DeployableKind::k_protector_turret);
    turret.live.hitpoints =
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    turret.spawn.hitpoints_max =
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    turret.live.shield = extension<weapon::Protector>(weapon::WeaponType::k_protector)->shield;
    turret.spawn.shield_max = extension<weapon::Protector>(weapon::WeaponType::k_protector)->shield;
    std::uint64_t const turret_id = server.addDeployable(turret);
    ASSERT_NE(turret_id, 0u);

    LinkConditions cond;
    cond.latency_ticks = 2;
    cond.seed = 11;
    LoopbackLink link(cond);

    std::int64_t last_applied = -1;
    bool client_saw_turret = false;
    bool host_saw_explosion = false;
    for (int t = 1; t <= 400 && !host_saw_explosion; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        if (!client.state().deployables.empty()) client_saw_turret = true;

        // A discrete trigger pull every 10 ticks (well under the disc launcher's own semi-auto
        // cooldown, so a press is never suppressed by a still-held key from the previous one) --
        // over 400 ticks, several separate shots converge on the turret.
        PlayerInputState in;
        bool const press = (t % 10) == 1;
        in.intents.fire_pressed = press;
        in.controls.fire_held = press;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.controls.aim_target = turret.live.center;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        PlayerInputState const stamped = predictStamped(client, in);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(ego, deserializePlayerInput(dg));
        }
        server.tick();
        if (!server.events().explosions.empty()) host_saw_explosion = true;
        if (t % 5 == 0) link.server().send(server.snapshot());
    }

    ASSERT_TRUE(client_saw_turret) << "the client's snapshot never carried the host's protector";
    ASSERT_TRUE(host_saw_explosion) << "the turret never shot down the client's disc on the host";

    // Let a few more snapshots through so the disc's destruction, already authoritative on the
    // host, reaches the client's own synced world too.
    PlayerInputState idle;
    for (int t = 401; t <= 450; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        idle.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        PlayerInputState const stamped = predictStamped(client, idle);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(ego, deserializePlayerInput(dg));
        }
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
    }

    for (ProjectileState const& p : server.state().projectiles) {
        EXPECT_NE(projectileBody(p), weapon::ProjectileType::k_disc)
            << "a disc the turret shot down must not linger";
    }
    for (ProjectileState const& p : client.state().projectiles) {
        EXPECT_NE(projectileBody(p), weapon::ProjectileType::k_disc)
            << "the client's synced world must reflect the host-side explosion too";
    }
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
    server.setAuthored(ego);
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
            sendPredicted(client, raw, link.client());
        }
        for (auto const& [from, dg] : link.server().receive()) queueAuthored(server, ego, dg);
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
    }
    EXPECT_GT(corrections_checked, 40);  // the property was actually exercised
    // Only the unprimed ramp-up ticks may coast without their tags; steady state coasts on none.
    EXPECT_LE(server.lateControlsDropped(), k_lead + k_latency);
}

// A disc jumper on incomplete snapshots: the ego fires a disc at its feet every 40 ticks over a
// lossless latency-only link; three of every four received snapshots are applied incomplete
// (projectiles and explosions cleared), the fourth complete. The prediction is
// exact, so every apply, complete or not, leaves the client's world unchanged.
TEST(NetSessionTest, CompleteAndIncompleteAppliesAreNoOpsForAnOwnDiscJumper) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    PlayerState jumper = makeAgent(0.0, 0.0);
    jumper.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_disc_launcher_s;
    std::uint64_t const ego = server.addAgent(jumper);
    server.setAuthored(ego);
    server.addAgent(makeAgent(6000.0, 0.0));  // passive bot: never any input
    GameClient client(map, ego, server.state(), 512);
    constexpr int k_latency = 3;
    constexpr int k_lead = k_latency + 1;
    LinkConditions cond;
    cond.latency_ticks = k_latency;
    LoopbackLink link(cond);

    int applies = 0;
    int incomplete_applies = 0;
    bool saw_round = false;
    std::int64_t last_applied = -1;
    for (int t = 1; t <= 400; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) <= last_applied) continue;
            last_applied = toNanos(snap.tick);
            saw_round = saw_round || !snap.projectiles.empty();
            bool const complete = applies % 4 == 3;
            if (!complete) {
                snap.projectiles.clear();
                snap.explosions.clear();
                ++incomplete_applies;
            }
            std::vector<std::int64_t> const before = worldSignature(client.state());
            client.applySnapshot(snap, complete);
            EXPECT_EQ(before, worldSignature(client.state()))
                << (complete ? "complete" : "incomplete") << " apply was not a no-op at loop " << t;
            ++applies;
        }
        std::int64_t const target = (static_cast<std::int64_t>(t) + k_lead) * k_tick_ns;
        while (toNanos(client.tick()) < target) {
            PlayerInputState raw;
            if (t > k_lead + k_latency) {
                raw.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
                Vec3Point<ExactLength> feet = client.state().agents.front().live.body.position;
                feet.x += 300 * mm;
                raw.controls.aim_target = feet;
                bool const fire = toNanos(client.tick()) / k_tick_ns % 40 == 39;
                raw.intents.fire_pressed = fire;
                raw.controls.fire_held = fire;
            }
            sendPredicted(client, raw, link.client());
        }
        for (auto const& [from, dg] : link.server().receive()) queueAuthored(server, ego, dg);
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
    }
    EXPECT_TRUE(saw_round) << "the ego fired discs";
    EXPECT_GT(incomplete_applies, 40);
    EXPECT_GT(applies - incomplete_applies, 10);
}

// A joiner falling onto a host's rubber patch: the patch rides every snapshot, the joiner predicts
// the elastic bounce exactly, so every reconciliation is a no-op and the joiner's world holds the
// server's patches at each snapshot tick.
TEST(NetSessionTest, JoinerFallingOntoAHostRubberPatchReconcilesWithoutACorrection) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    server.setAuthored(ego);
    WorldState seeded = server.state();
    RubberPatch patch;
    patch.center = Vec3Point<ExactLength>{0 * mm, 0 * mm, 500 * mm};
    patch.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    patch.spawn_tick = seeded.tick;
    seeded.rubber_patches = {patch};
    server.resetWorld(map, seeded);
    ASSERT_EQ(server.state().rubber_patches.size(), 1U);
    GameClient client(map, ego, server.state(), 512);

    constexpr int k_latency = 3;
    constexpr int k_lead = k_latency + 1;
    LinkConditions cond;
    cond.latency_ticks = k_latency;
    LoopbackLink link(cond);

    int corrections_checked = 0;
    bool bounced = false;
    std::int64_t last_applied = -1;
    for (int t = 1; t <= 200; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) <= last_applied) continue;
            last_applied = toNanos(snap.tick);
            EXPECT_EQ(snap.rubber_patches.size(), 1U) << "loop " << t;
            std::vector<std::int64_t> const before = worldSignature(client.state());
            client.applySnapshot(snap);
            EXPECT_EQ(before, worldSignature(client.state()))
                << "reconciliation was not a no-op at loop " << t;
            ASSERT_EQ(client.state().rubber_patches.size(), 1U);
            EXPECT_EQ(client.state().rubber_patches.front().spawn_tick, patch.spawn_tick);
            ++corrections_checked;
        }
        std::int64_t const target = (static_cast<std::int64_t>(t) + k_lead) * k_tick_ns;
        while (toNanos(client.tick()) < target) {
            sendPredicted(client, PlayerInputState{}, link.client());
        }
        for (auto const& [from, dg] : link.server().receive()) queueAuthored(server, ego, dg);
        server.tick();
        for (PlayerState const& a : server.state().agents) {
            if (a.spawn.agent_id == ego && a.live.body.velocity.z > 1000 * mm / s) bounced = true;
        }
        if (t % 5 == 0) link.server().send(server.snapshot());
    }
    EXPECT_TRUE(bounced) << "test setup: the joiner never bounced on the patch";
    EXPECT_GT(corrections_checked, 20);
}

// GameServer keeps `initial.rubber_patches` as given, through both its world constructor and
// resetWorld.
TEST(NetSessionTest, ServerKeepsTheInitialRubberPatchesThroughConstructorAndResetWorld) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0)};
    RubberPatch patch;
    patch.center = Vec3Point<ExactLength>{1234 * mm, -56 * mm, 789 * mm};
    patch.source_weapon = weapon::WeaponType::k_mine_rubber;
    patch.spawn_tick = initial.tick;
    initial.rubber_patches = {patch, patch};
    initial.rubber_patches.back().source_weapon = weapon::WeaponType::k_grenade_sticky_rubber;

    auto const expect_kept = [&](WorldState const& w) {
        ASSERT_EQ(w.rubber_patches.size(), 2U);
        for (std::size_t i = 0; i < 2; ++i) {
            EXPECT_EQ(w.rubber_patches[i].center.x, initial.rubber_patches[i].center.x) << i;
            EXPECT_EQ(w.rubber_patches[i].center.y, initial.rubber_patches[i].center.y) << i;
            EXPECT_EQ(w.rubber_patches[i].center.z, initial.rubber_patches[i].center.z) << i;
            EXPECT_EQ(w.rubber_patches[i].source_weapon, initial.rubber_patches[i].source_weapon)
                << i;
            EXPECT_EQ(w.rubber_patches[i].spawn_tick, initial.rubber_patches[i].spawn_tick) << i;
        }
    };
    GameServer built(map, initial, 64);
    expect_kept(built.state());
    GameServer reset(map, Slice{}, 64);
    reset.resetWorld(map, initial);
    expect_kept(reset.state());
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
    server.setAuthored(ego);
    server.addAgent(makeAgent(6000.0, 5000.0));  // passive bot: never any input
    GameClient client(map, ego, server.state(), 512);
    client.setConstraintOverride(freeHeading());  // the server's announcement
    ASSERT_FALSE(client.state().rules.constraint.clamped());

    constexpr int k_latency = 3;
    constexpr int k_lead = k_latency + 1;
    LinkConditions cond;
    cond.latency_ticks = k_latency;
    LoopbackLink link(cond);

    // A genuinely free-heading pattern: turning yaw + forward accel + strafe, so
    // the ego moves off the old y=0 slice (which a re-clamp would snap back).
    auto free_input = [](int t) {
        PlayerInputState in;
        in.controls.view_yaw = static_cast<std::uint16_t>((t * 701) & 0xFFFF);
        in.controls.move_forward = (t % 4) < 2;
        in.controls.move_right = (t / 10) % 2 == 0;
        in.controls.jet_held = (t % 3) != 0;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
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
            EXPECT_FALSE(client.state().rules.constraint.clamped())
                << "the snapshot silently re-clamped the session at loop " << t;
            ++corrections_checked;
        }
        std::int64_t const target = (static_cast<std::int64_t>(t) + k_lead) * k_tick_ns;
        while (toNanos(client.tick()) < target) {
            PlayerInputState const raw =
                t <= k_lead + k_latency ? PlayerInputState{} : free_input(t);
            sendPredicted(client, raw, link.client());
        }
        for (auto const& [from, dg] : link.server().receive()) queueAuthored(server, ego, dg);
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());
        for (PlayerState const& a : server.state().agents) {
            std::int64_t const y_mm = toMillimeters(a.live.body.position.y);
            if (a.spawn.agent_id == ego && (y_mm > 100 || y_mm < -100)) moved_off_slice = true;
        }
    }
    EXPECT_GT(corrections_checked, 40);  // the property was actually exercised
    EXPECT_TRUE(moved_off_slice) << "free heading never left y=0 -- test didn't exercise unclamp";
}

// The k_sim_rules precedent/pitfall, mirroring the constraint test above:
// SessionRules::friendly_fire is NOT serialized, so a deserialized
// snapshot always reads the default (no friendly fire) -- without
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
    client.setMatchOverride(announced.friendly_fire);
    EXPECT_TRUE(client.state().rules.friendly_fire);

    server.tick();
    WorldState const snapshot = deserializeWorldState(server.snapshot());
    ASSERT_FALSE(snapshot.rules.friendly_fire);

    client.applySnapshot(snapshot);
    EXPECT_TRUE(client.state().rules.friendly_fire)
        << "applySnapshot must re-apply the sticky match override";

    // The wire round-trip a real host/client pair would use.
    SimRulesData const decoded = decodeSimRules(encodeSimRules(announced));
    EXPECT_EQ(decoded.phase, MatchPhase::k_warmup);
    EXPECT_TRUE(decoded.friendly_fire);
}

// Smoke test: a client's agent spawns as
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
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    heavy.spawn.suit_type = loadout.suit;
    heavy.spawn.loadout.weapons = loadout.weapons;
    std::uint64_t const joiner = server.addAgent(heavy);
    GameClient client(map, joiner, server.state(), 512);
    LoopbackLink
        link;  // lossless, zero latency -- the loadout path is the point, not the transport

    std::uint8_t const mortar_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    std::int64_t last_applied = -1;
    int const press_tick =
        1 + static_cast<int>(toNanos(slotSwitchDuration(loadout.suit, loadout.weapons,
                                                        InventorySlot::k_weapon_4)) /
                             k_tick_ns);
    for (int t = 1; t <= press_tick + 14; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        in.intents.select_slot = mortar_slot;
        in.controls.aim_target = Vec3Point<ExactLength>{500'000 * mm, 0 * mm, 5000 * mm};
        bool const press = (t == press_tick);  // the first tick the switch gate admits -- one click
        in.controls.fire_held = press;
        in.intents.fire_pressed = press;
        PlayerInputState const stamped = predictStamped(client, in);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(joiner, deserializePlayerInput(dg));
        }
        server.tick();
        link.server().send(server.snapshot());
    }

    bool switched = false;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == joiner && a.live.slots.current == mortar_slot) switched = true;
    }
    EXPECT_TRUE(switched) << "the agent never switched to the mortar slot";

    int mortar_count = 0;
    for (ProjectileState const& p : server.state().projectiles) {
        if (p.spawn.owner != joiner) continue;
        EXPECT_EQ(projectileBody(p), weapon::ProjectileType::k_mortar_shell);
        ++mortar_count;
    }
    EXPECT_EQ(mortar_count, 1)
        << "the host's world must hold exactly the one mortar shell the single click fired";
}

// Smoke test: the joiner presses E (melee_pressed)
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
        if (a.spawn.agent_id == host_ego) armor_before = a.live.vitals.armor;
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
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        // Both agents spawn 5m up (see makeAgent) and fall to the flat ground
        // under gravity; press E well after they've settled.
        in.intents.melee_pressed = (t == 350);
        PlayerInputState const stamped = predictStamped(client, in);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(joiner, deserializePlayerInput(dg));
        }
        server.tick();
        link.server().send(server.snapshot());
    }

    std::int32_t armor_after = -1;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == host_ego) armor_after = a.live.vitals.armor;
    }
    ASSERT_NE(armor_after, -1) << "the host's ego must still be alive after a single swing";
    EXPECT_LT(armor_after, armor_before) << "the swing must have reduced the target's armor";

    auto const stats_it = server.stats().find(joiner);
    ASSERT_NE(stats_it, server.stats().end());
    EXPECT_EQ(stats_it->second.damage_dealt, static_cast<std::int64_t>(armor_before - armor_after))
        << "the joiner's stats must attribute exactly the damage the swing dealt";
}

// Joiner A holds its laser on an enemy bot; joiner B, A's teammate, reads A's laser_mark from the
// snapshots it applies (the mark is replicated, not recomputed by the viewer).
TEST(NetSessionTest, AJoinersLaserMarkReachesItsTeammatesAppliedSnapshot) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    ModeRules rules;
    rules.kind = ModeKind::k_tdm;
    rules.team_count = 2;
    rules.warmup_s = 600;  // the whole session stays in warmup
    server.setModeRules(rules);
    // A at x = 0 faces +x (view_yaw 0) at level pitch; the bot, the same suit, stands 6 m ahead,
    // so A's eye ray crosses the bot's capsule. B stands off the ray behind A.
    PlayerState a_state = makeAgent(0.0, 5000.0);
    a_state.spawn.team_id = 1;
    PlayerState b_state = makeAgent(-3000.0, 5000.0);
    b_state.spawn.team_id = 1;
    b_state.live.body.position.y = 3000 * mm;
    b_state.live.body.prev_position = b_state.live.body.position;
    PlayerState bot_state = makeAgent(6000.0, 5000.0);
    bot_state.spawn.team_id = 2;
    std::uint64_t const a = server.addAgent(a_state);
    std::uint64_t const b = server.addAgent(b_state);
    std::uint64_t const bot = server.addAgent(bot_state);
    ASSERT_TRUE(server.assignTeam(a, 1));
    ASSERT_TRUE(server.assignTeam(b, 1));
    ASSERT_TRUE(server.assignTeam(bot, 2));
    GameClient client_a(map, a, server.state(), 512);
    GameClient client_b(map, b, server.state(), 512);
    LoopbackLink link_a;
    LoopbackLink link_b;

    std::int64_t last_a = -1;
    std::int64_t last_b = -1;
    std::optional<std::uint64_t> b_sees;
    auto pull = [](LoopbackLink& link, GameClient& client, std::int64_t& last) {
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last) {
                client.applySnapshot(snap);
                last = toNanos(snap.tick);
            }
        }
    };
    for (int t = 1; t <= 300; ++t) {
        link_a.advance();
        link_b.advance();
        pull(link_a, client_a, last_a);
        pull(link_b, client_b, last_b);
        PlayerInputState a_in;
        a_in.controls.laser_held = true;
        link_a.client().send(serializePlayerInput(predictStamped(client_a, a_in)));
        link_b.client().send(serializePlayerInput(predictStamped(client_b, PlayerInputState{})));
        for (auto const& [from, dg] : link_a.server().receive()) {
            server.setInput(a, deserializePlayerInput(dg));
        }
        for (auto const& [from, dg] : link_b.server().receive()) {
            server.setInput(b, deserializePlayerInput(dg));
        }
        server.tick();
        std::vector<std::byte> const snapshot = server.snapshot();
        link_a.server().send(snapshot);
        link_b.server().send(snapshot);
    }
    pull(link_b, client_b, last_b);
    ASSERT_GT(last_b, 0) << "B applied snapshots";
    for (PlayerState const& agent : server.state().agents) {
        if (agent.spawn.agent_id == a) {
            ASSERT_EQ(agent.live.look.laser_mark, std::optional<std::uint64_t>{bot})
                << "test setup: A's laser rests on the bot on the server";
        }
    }
    auto mark_of_a = [a](WorldState const& w) {
        std::optional<std::uint64_t> mark;
        for (PlayerState const& agent : w.agents) {
            if (agent.spawn.agent_id == a) mark = agent.live.look.laser_mark;
        }
        return mark;
    };
    b_sees = mark_of_a(client_b.state());
    EXPECT_EQ(b_sees, std::optional<std::uint64_t>{bot});

    // Both teammates' worlds give the same laser tracking of the enemy.
    std::vector<std::uint64_t> const expected{bot};
    EXPECT_EQ(visibility::laserTrackedAgents(client_a.state(), KnowledgeSide{1, a}), expected);
    EXPECT_EQ(visibility::laserTrackedAgents(client_b.state(), KnowledgeSide{1, b}), expected);

    // B predicts past its last applied snapshot: A's mark stays.
    for (int k = 0; k < 5; ++k) (void)client_b.predict(PlayerInputState{});
    EXPECT_EQ(mark_of_a(client_b.state()), std::optional<std::uint64_t>{bot}) << "predicted";

    // A newer snapshot lands behind B's prediction: the reconciliation replay keeps A's mark.
    link_a.client().send(serializePlayerInput(predictStamped(
        client_a, PlayerInputState{.controls = PlayerControls{.laser_held = true}})));
    for (auto const& [from, dg] : link_a.server().receive()) {
        server.setInput(a, deserializePlayerInput(dg));
    }
    server.tick();
    link_b.server().send(server.snapshot());
    link_b.advance();
    std::int64_t const before = last_b;
    pull(link_b, client_b, last_b);
    ASSERT_GT(last_b, before) << "test setup: B applied the newer snapshot";
    EXPECT_EQ(mark_of_a(client_b.state()), std::optional<std::uint64_t>{bot}) << "replayed";
    EXPECT_EQ(visibility::laserTrackedAgents(client_b.state(), KnowledgeSide{1, b}), expected);
}

// The joiner-slot-switch-and-melee-swing scenario's pose/trail half moved to
// render:weapon_presentation_snapshot_test: it needs
// render/melee_trail.hpp, which net/ tests should not depend on. That test asserts the same
// wire-preservation property (slots.current/slots.switched_at/
// melee.cooldown_remaining) directly against a serializeWorldState/deserializeWorldState round
// trip, without needing a live client/server/link session for it.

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

// End-to-end game-event delivery over a LOSSY simulated session: the server
// accumulates WorldStepEvents and sends them as k_game_events through its
// ReliableStream on the snapshot cadence (resent until acked), over a
// LoopbackLink with 25% drop, and the client unwraps them through its own
// ReliableStream, which acks. Asserts EVERY produced event is delivered
// exactly once, in production order.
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

    constexpr int k_ticks = 600;
    constexpr int k_snapshot_cadence = 5;
    ReliableStream server_stream{ReliableStreamConfig{.initial_rto_ticks = k_snapshot_cadence,
                                                      .min_rto_ticks = k_snapshot_cadence,
                                                      .max_rto_ticks = k_snapshot_cadence,
                                                      .max_resends_per_drain = 64}};
    ReliableStream client_stream;

    std::vector<NetGameEvent> produced;
    std::vector<NetGameEvent> pending;
    std::vector<NetGameEvent> delivered;
    std::int64_t last_applied = -1;
    std::int64_t stream_ticks = 0;
    TestSnapshotReceiver snapshots;

    // Client side: everything goes through its stream (acks owed go back out); game events are
    // collected, snapshots applied.
    auto const client_receive = [&] {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) {
            if (!dg.empty()) client_stream.unwrap(std::move(dg), &inner);
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_game_events) {
                std::vector<NetGameEvent> const events = decodeGameEvents(dg);
                delivered.insert(delivered.end(), events.begin(), events.end());
            } else if (std::optional<ReceivedSnapshot> const received = snapshots.receive(dg)) {
                WorldState const& snap = received->world;
                if (toNanos(snap.tick) > last_applied) {
                    client.applySnapshot(snap);
                    last_applied = toNanos(snap.tick);
                }
            }
        }
        for (std::vector<std::byte>& out : client_stream.drainOutgoing(stream_ticks)) {
            link.client().send(std::move(out));
        }
    };
    // Server side: acks retire the stream's outbox; everything else is the ego's (untagged)
    // input.
    auto const server_receive = [&] {
        std::vector<std::vector<std::byte>> acks;
        for (auto& [from, dg] : link.server().receive()) {
            if (dg.empty()) continue;
            if (static_cast<std::uint8_t>(dg[0]) ==
                static_cast<std::uint8_t>(MessageType::k_reliable)) {
                server_stream.unwrap(std::move(dg), &acks);
            } else {
                server.setInput(ego, deserializePlayerInput(dg));
            }
        }
    };
    auto const server_send = [&] {
        for (std::vector<std::byte>& out : server_stream.drainOutgoing(stream_ticks)) {
            link.server().send(std::move(out));
        }
    };

    for (int t = 1; t <= k_ticks; ++t) {
        ++stream_ticks;
        link.advance();
        client_receive();

        PlayerInputState const stamped = predictStamped(client, egoInput(t));
        link.client().send(serializePlayerInput(stamped));

        server_receive();
        server.setInput(bot, botInput(t));
        server.tick();

        std::vector<NetGameEvent> const net = toNetEvents(server.events());
        produced.insert(produced.end(), net.begin(), net.end());
        pending.insert(pending.end(), net.begin(), net.end());

        // On the snapshot cadence: the accumulated events (at most 255 per message), then the
        // snapshot.
        if (t % k_snapshot_cadence == 0) {
            for (std::size_t first = 0; first < pending.size();
                 first += k_max_game_events_per_message) {
                std::size_t const last =
                    std::min(first + k_max_game_events_per_message, pending.size());
                server_stream.send(encodeGameEvents(std::vector<NetGameEvent>(
                    pending.begin() + static_cast<std::ptrdiff_t>(first),
                    pending.begin() + static_cast<std::ptrdiff_t>(last))));
            }
            pending.clear();
            link.server().send(encodeSnapshot(server.state()));
        }
        server_send();
    }

    // Drain phase: keep the streams exchanging resends and acks until every event is delivered
    // (the real session keeps ticking after the last game event). Capped at 200 extra rounds.
    for (int drain = 0; drain < 200 && delivered.size() < produced.size(); ++drain) {
        ++stream_ticks;
        link.advance();
        client_receive();
        server_receive();
        server_send();
    }

    ASSERT_GT(produced.size(), 0U) << "no events produced (test setup broken)";
    ASSERT_EQ(delivered.size(), produced.size()) << "not all events delivered under 25% loss";
    for (std::size_t i = 0; i < produced.size(); ++i) {
        EXPECT_EQ(delivered[i].kind, produced[i].kind) << "kind mismatch at index " << i;
        EXPECT_EQ(delivered[i].owner, produced[i].owner) << "owner mismatch at index " << i;
        EXPECT_EQ(delivered[i].projectile_id, produced[i].projectile_id)
            << "projectile id mismatch at index " << i;
        EXPECT_EQ(toNanos(delivered[i].tick), toNanos(produced[i].tick))
            << "tick mismatch at index " << i;
    }
}

// Smoke test: a fixture map with two flag stands (teams 1 and 2). The joining client's
// own agent (team 2, the default grenade arm) starts exactly on team 1's stand, so it grabs that
// team's flag immediately; holding then releasing the throw key throws it (k_flying), it settles
// (k_dropped), and once flag_return_s elapses it returns home (k_home) -- on the server AND on
// the client's own decoded snapshot alike.
TEST(NetSessionTest, JoinerGrabsThrowsAndTheFlagReturnsHomeOnBothSides) {
    GameMap map = makeFlatMap();  // flat floor at world z == 0
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 6000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 512);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.flag_return_s = 4;  // fast and deterministic, but generous enough to observe the
                              // flag settle (k_dropped) before it times out
    rules.warmup_s = 600;     // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    // Exactly on team 1's stand, feet already on the ground (no fall to contaminate the later
    // throw's inherited agent velocity) -- an enemy (team 2) of that flag.
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 0.0));
    ASSERT_TRUE(server.assignTeam(ego, 2));

    GameClient client(map, ego, server.state(), 512);
    LinkConditions cond;
    cond.latency_ticks = 2;
    cond.seed = 13;
    LoopbackLink link(cond);

    auto find_ego = [ego](WorldState const& w) -> PlayerState const* {
        for (PlayerState const& a : w.agents) {
            if (a.spawn.agent_id == ego) return &a;
        }
        return nullptr;
    };

    bool client_saw_carried = false;
    bool server_saw_carried = false;
    bool client_saw_flying = false;
    bool server_saw_flying = false;
    bool client_saw_dropped = false;
    bool server_saw_dropped = false;

    std::int64_t last_applied = -1;
    // t in [51, 110]: hold the throw key past spin-up (k_arm_spinup_ns, 0.5s == 50 ticks) before
    // releasing; idle otherwise.
    for (int t = 1; t <= 900; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }

        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        in.intents.throw_held = t >= 51 && t <= 110;
        in.controls.aim_target =
            Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};  // roughly level,
                                                                   // well clear of the
                                                                   // grab radius once
                                                                   // it lands
        // Walk away from team 1's own stand once the flag is thrown, so the timed return can
        // actually be observed at k_home instead of the carrier re-grabbing it on the spot the
        // instant it reappears there.
        // Away from +x, the direction the flag itself was thrown in, so the escape path
        // never crosses back over where it lands.
        in.controls.move_left = t > 150;
        PlayerInputState const stamped = predictStamped(client, in);
        link.client().send(serializePlayerInput(stamped));

        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(ego, deserializePlayerInput(dg));
        }
        server.tick();
        if (t % 5 == 0) link.server().send(server.snapshot());

        PlayerState const* client_ego = find_ego(client.state());
        PlayerState const* server_ego = find_ego(server.state());
        if (client_ego != nullptr && client_ego->live.arm.item == ArmItem::k_flag &&
            flagIndexHeldBy(client.state().flags, ego).has_value()) {
            client_saw_carried = true;
        }
        if (server_ego != nullptr && server_ego->live.arm.item == ArmItem::k_flag &&
            flagIndexHeldBy(server.state().flags, ego).has_value()) {
            server_saw_carried = true;
        }
        if (!client.state().flags.empty() &&
            client.state().flags[0].live.phase == FlagPhase::k_flying) {
            client_saw_flying = true;
        }
        if (!server.state().flags.empty() &&
            server.state().flags[0].live.phase == FlagPhase::k_flying) {
            server_saw_flying = true;
        }
        if (!client.state().flags.empty() &&
            client.state().flags[0].live.phase == FlagPhase::k_dropped) {
            client_saw_dropped = true;
        }
        if (!server.state().flags.empty() &&
            server.state().flags[0].live.phase == FlagPhase::k_dropped) {
            server_saw_dropped = true;
        }
    }

    EXPECT_TRUE(client_saw_carried)
        << "the client's own decoded snapshot never showed the flag carried by its own id";
    EXPECT_TRUE(server_saw_carried);
    EXPECT_TRUE(server_saw_flying) << "the server never saw the thrown flag flying";
    EXPECT_TRUE(client_saw_flying) << "the client never saw the thrown flag flying";
    EXPECT_TRUE(server_saw_dropped) << "the server never saw the thrown flag settle";
    EXPECT_TRUE(client_saw_dropped) << "the client never saw the thrown flag settle";

    ASSERT_FALSE(server.state().flags.empty());
    ASSERT_FALSE(client.state().flags.empty());
    EXPECT_EQ(server.state().flags[0].live.phase, FlagPhase::k_home)
        << "the server's flag never returned home";
    EXPECT_EQ(client.state().flags[0].live.phase, FlagPhase::k_home)
        << "the client's own decoded flag never returned home";
}

// Smoke test: the joining client's own agent starts exactly on the enemy (team 1)
// stand, grabbing it on the host's very first tick -- the host's matchEvents() carries one
// k_flag_taken and the stats wire round-trips a captures == 0 row for the carrier. Once the
// carrier reaches its OWN team's stand (the ordinary server-authoritative reposition path,
// GameServerTest's own capture fixture), the host's matchEvents() carries one k_flag_captured and
// the stats wire round-trips captures == 1 -- and a few more exchanged snapshots bring the
// client's own decoded world to agree that the (team 1) flag is home again.
TEST(NetSessionTest, ClientGrabsThenCapturesTheEnemyFlagWithMatchEventsAndStatsOnTheWire) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 512);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    // Exactly on team 1's stand -- an enemy (team 2) of that flag.
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 0.0));
    ASSERT_TRUE(server.assignTeam(ego, 2));

    GameClient client(map, ego, server.state(), 512);
    LinkConditions cond;
    cond.latency_ticks = 2;
    cond.seed = 17;
    LoopbackLink link(cond);

    std::int64_t last_applied = -1;
    auto step_once = [&](int t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        PlayerInputState const stamped = predictStamped(client, in);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(ego, deserializePlayerInput(dg));
        }
        server.tick();
        link.server().send(server.snapshot());
    };

    step_once(1);  // the ego starts exactly on the stand, so this tick grabs it

    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, ego).has_value())
        << "test setup: the agent must actually grab the flag on the very first tick";
    // Index 0 is this tick's own k_team_joined (drained from the assignTeam call above); the
    // grab's k_flag_taken follows it.
    ASSERT_EQ(server.matchEvents().size(), 2u)
        << "test setup: the grab itself must fire exactly one match event this tick";
    EXPECT_EQ(server.matchEvents()[1].kind, MatchEventKind::k_flag_taken);
    EXPECT_EQ(server.matchEvents()[1].subject_agent, ego);

    // The stats wire round-trips a captures == 0 row for the carrier before it captures anything.
    ScoreEntryData before_entry;
    before_entry.agent_id = ego;
    std::vector<ScoreEntryData> const decoded_before = decodeStats(encodeStats({before_entry}));
    ASSERT_EQ(decoded_before.size(), 1u);
    EXPECT_EQ(decoded_before[0].captures, 0);

    // A few more ticks so the client actually receives and decodes a snapshot carrying the grab.
    for (int t = 2; t <= 10; ++t) step_once(t);
    ASSERT_TRUE(flagIndexHeldBy(client.state().flags, ego).has_value())
        << "the client's own decoded snapshot never showed the flag carried by its own id";

    // Teleport the carrier onto its own (team 2) stand.
    PlayerState carrying = server.state().agents[0];
    carrying.live.body.position = Vec3Point<ExactLength>{20000 * mm, 0 * mm, 0 * mm};
    server.resetAgent(ego, carrying);
    server.tick();  // captures
    link.server().send(server.snapshot());

    ASSERT_EQ(server.matchEvents().size(), 1u)
        << "test setup: the capture itself must fire exactly one match event this tick";
    EXPECT_EQ(server.matchEvents()[0].kind, MatchEventKind::k_flag_captured);
    EXPECT_EQ(server.matchEvents()[0].subject_agent, ego);

    auto const stats_it = server.stats().find(ego);
    ASSERT_NE(stats_it, server.stats().end());
    EXPECT_EQ(stats_it->second.captures, 1);

    // The capturer's captures == 1 round-trips over the same wire format the scoreboard uses.
    ScoreEntryData after_entry;
    after_entry.agent_id = ego;
    after_entry.captures = stats_it->second.captures;
    std::vector<ScoreEntryData> const decoded_after = decodeStats(encodeStats({after_entry}));
    ASSERT_EQ(decoded_after.size(), 1u);
    EXPECT_EQ(decoded_after[0].captures, 1);

    // A few more exchanged snapshots so the client's own decoded world reflects the capture too --
    // both sides agree, the same "both sides" check every other test in this file makes.
    for (int t = 12; t <= 20; ++t) step_once(t);
    ASSERT_FALSE(client.state().flags.empty());
    EXPECT_EQ(client.state().flags[0].live.phase, FlagPhase::k_home)
        << "the client's own decoded snapshot never showed team 1's flag home again";
}

// Smoke test: a joiner grabs the enemy flag then dies, and its OWN k_match_event stream over
// net/reliable_stream (the technique
// ClientKillsABotInTdmAndSeesTheKillEventAndItsAuthoritativeScore below uses) carries
// k_flag_taken before k_flag_dropped, in that order -- the announcement reaching a joined client
// end to end through GameHost, not just GameServer's own matchEvents() accessor.
TEST(NetSessionTest, JoinerGrabsThenDiesAndItsWireOrderIsFlagTakenThenFlagDropped) {
    GameMap map = makeFlatMap();  // no spawn zones: the spawn request stands as asked
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    LoopbackLink link;
    GameHost host(
        map, WorldState{}, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    host.setModeRules(rules);

    link.client().send(encodeHello());
    link.advance();
    host.poll();
    link.client().send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    link.advance();
    host.poll();
    ASSERT_EQ(host.clientIds().size(), 1u);
    std::uint64_t const joiner_id = host.clientIds().front();
    (void)link.client().receive();  // drain the welcomes

    ReliableStream stream;  // symmetric: unwraps inbound k_match_event AND sends the suicide
    std::vector<MatchEventKind> flag_kinds_in_wire_order;
    bool suicide_sent = false;

    for (int t = 0; t < 60 && flag_kinds_in_wire_order.size() < 2; ++t) {
        for (std::vector<std::byte>& out_dg : stream.drainOutgoing(t)) {
            link.client().send(std::move(out_dg));
        }
        link.advance();
        host.poll();
        host.tick();

        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : link.client().receive()) {
            stream.unwrap(std::move(dg), &datagrams);
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) != MessageType::k_match_event) continue;
            MatchEventData const event = decodeMatchEvent(dg);
            if (event.subject_agent != joiner_id) continue;
            if (event.kind == MatchEventKind::k_flag_taken ||
                event.kind == MatchEventKind::k_flag_dropped) {
                flag_kinds_in_wire_order.push_back(event.kind);
            }
        }

        if (!flag_kinds_in_wire_order.empty() && !suicide_sent) {
            stream.send(encodeSuicideRequest());
            suicide_sent = true;
        }
    }

    ASSERT_EQ(flag_kinds_in_wire_order.size(), 2u)
        << "the client's own reliable stream never carried both flag events";
    EXPECT_EQ(flag_kinds_in_wire_order[0], MatchEventKind::k_flag_taken);
    EXPECT_EQ(flag_kinds_in_wire_order[1], MatchEventKind::k_flag_dropped);
}

// A joiner's connect (identity + spawn) and later disconnect each
// reach every OTHER connected client as one k_match_event over its own reliable stream --
// k_player_joined the tick both its id and its identity are known (game_host.hpp's Joiner doc),
// k_player_left the tick the host's liveness watchdog releases it.
TEST(NetSessionTest, HostAnnouncesAJoinersConnectAndDisconnectToAnotherClient) {
    GameMap const map = makeFlatMap();
    WorldState initial;  // no pre-existing ego -- both parties are remote joiners
    LoopbackLink link;
    Channel& observer_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    // The observer connects and spawns first, but never announces its own identity, so its own
    // arrival never becomes a k_player_joined (Joiner::joined_announced needs both an id AND an
    // identity) -- it exists purely to watch the wire for the SECOND joiner's events.
    ReliableStream observer_stream;
    std::int64_t observer_ticks = 0;
    auto const ack_observer = [&]() {
        for (std::vector<std::byte>& dg : observer_stream.drainOutgoing(++observer_ticks)) {
            observer_link.send(std::move(dg));
        }
    };
    observer_link.send(encodeHello());
    std::uint64_t observer_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && observer_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> arrived;
        for (auto& [from, dg] : observer_link.receive()) {
            observer_stream.unwrap(std::move(dg), &arrived);
        }
        ack_observer();
        for (std::vector<std::byte> const& dg : arrived) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                observer_link.send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            } else {
                observer_id = id;
            }
        }
    }
    ASSERT_NE(observer_id, k_unspawned_agent_id);

    std::vector<MatchEventData> observed;
    auto const drain_observer = [&]() {
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : observer_link.receive()) {
            observer_stream.unwrap(std::move(dg), &datagrams);
        }
        ack_observer();
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) == MessageType::k_match_event) {
                observed.push_back(decodeMatchEvent(dg));
            }
        }
    };

    // A second joiner connects and spawns, then (like a real client, only once it has a real id)
    // announces its own identity.
    link.client().send(encodeHello());
    std::uint64_t joiner_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && joiner_id == k_unspawned_agent_id; ++t) {
        observer_link.send(encodeInputs({PlayerControls{}}));  // keep the observer alive
        link.advance();
        host.poll();
        host.tick();
        drain_observer();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                link.client().send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            } else {
                joiner_id = id;
            }
        }
    }
    ASSERT_NE(joiner_id, k_unspawned_agent_id);
    ASSERT_NE(joiner_id, observer_id);
    link.client().send(
        encodePlayerInfo(AgentIdentity{.name = "newbie", .body_color = {10, 20, 30, 255}}));

    // A few more ticks so the reliable k_player_joined has time to reach the observer.
    for (int t = 0; t < 20; ++t) {
        observer_link.send(encodeInputs({PlayerControls{}}));
        link.client().send(encodeInputs({PlayerControls{}}));
        link.advance();
        host.poll();
        host.tick();
        drain_observer();
    }
    int joined_count = 0;
    for (MatchEventData const& e : observed) {
        if (e.kind == MatchEventKind::k_player_joined && e.subject_agent == joiner_id) {
            ++joined_count;
        }
    }
    EXPECT_EQ(joined_count, 1)
        << "the observer never saw exactly one k_player_joined for the second joiner";

    // Now the second joiner goes silent; past the host's liveness timeout it is released, and
    // the observer sees its k_player_left.
    observed.clear();
    for (int t = 0; t < k_client_timeout_ticks + 10; ++t) {
        observer_link.send(encodeInputs({PlayerControls{}}));
        link.advance();
        host.poll();
        host.tick();
        drain_observer();
    }
    int left_count = 0;
    for (MatchEventData const& e : observed) {
        if (e.kind == MatchEventKind::k_player_left && e.subject_agent == joiner_id) ++left_count;
    }
    EXPECT_EQ(left_count, 1)
        << "the observer never saw exactly one k_player_left for the departed joiner";
}

// Smoke test: a listen-server host and one real client, tdm; the client
// kills a bot (a body seeded directly in the world, never a joiner) and receives the k_kill event
// over its own reliable stream; its own decoded scoreboard row's score equals what
// world/score_rules.hpp's own scoreFor reports for that row's stats -- the wire never lets the
// client recompute it independently.
TEST(NetSessionTest, ClientKillsABotInTdmAndSeesTheKillEventAndItsAuthoritativeScore) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    PlayerState bot = makeAgent(0.0, 0.0, /*id=*/2);  // a body, never a joiner
    bot.live.vitals.armor = 1;
    bot.live.vitals.shield = 0;
    initial.agents = {bot};
    ProjectileState round;  // owned by the joiner's own (predictable) id 3 -- ids continue past
                            // the seeded bot's id 2 (GameServer's own doc)
    round.spawn.owner = 3;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};

    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));

    // Spawn the joiner via poll() alone (no tick), so the seeded round is still aloft when the
    // first tick runs it into the bot -- game_host_test.cc's ConfirmsAJoinerHitToThePeer's own
    // technique.
    link.client().send(encodeHello());
    link.advance();
    host.poll();
    link.client().send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    link.advance();
    host.poll();
    ASSERT_EQ(host.clientIds().size(), 1U);
    ASSERT_EQ(host.clientIds().front(), 3u)
        << "test setup: ids continue past the seeded bot's id 2";
    std::uint64_t const joiner_id = host.clientIds().front();
    (void)link.client().receive();  // drain the welcomes

    ReliableStream peer_stream;
    bool kill_seen = false;
    for (int t = 0; t < 10 && !kill_seen; ++t) {
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : link.client().receive()) {
            peer_stream.unwrap(std::move(dg), &datagrams);
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) != MessageType::k_match_event) continue;
            MatchEventData const event = decodeMatchEvent(dg);
            if (event.kind != MatchEventKind::k_kill) continue;
            EXPECT_EQ(event.subject_agent, 2u);  // the bot
            EXPECT_EQ(event.other_agent, joiner_id);
            kill_seen = true;
        }
    }
    ASSERT_TRUE(kill_seen) << "the client never received the k_kill event for its own kill";

    std::vector<ScoreEntryData> const rows = host.scores();
    ScoreEntryData const* joiner_row = nullptr;
    for (ScoreEntryData const& row : rows) {
        if (row.agent_id == joiner_id) joiner_row = &row;
    }
    ASSERT_NE(joiner_row, nullptr);
    std::vector<ScoreEntryData> const decoded = decodeStats(encodeStats({*joiner_row}));
    ASSERT_EQ(decoded.size(), 1u);
    ASSERT_EQ(decoded[0].kills, 1);
    ScoreWeights const tdm_weights = scoreWeightsFor(ScoringKind::k_kills);
    EXPECT_EQ(decoded[0].score, scoreFor(decoded[0].kills, decoded[0].damage_dealt,
                                         decoded[0].captures, decoded[0].returns, tdm_weights));
}

// -- GameHost::changeMap ---------------------------------

// Drives one client's Hello -> Welcome -> SpawnRequest -> spawned Welcome over `client` and
// returns the agent id it was given (k_unspawned_agent_id on timeout) -- the same handshake shape
// used throughout this file, kept local since it isn't shared across suites.
std::uint64_t handshakeJoiner(GameHost& host, LoopbackLink& link, Channel& client) {
    client.send(encodeHello());
    std::uint64_t id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const welcomed = decodeWelcomeAgentId(dg);
            if (welcomed == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            } else {
                id = welcomed;
            }
        }
    }
    return id;
}

// Smoke test: joiner A holds the laser (its controls' laser_held); the host's world
// then has A's look.laser_on set, and so does the snapshot the other joiner B decodes.
TEST(NetSessionTest, AJoinersHeldLaserReachesTheHostAndTheOtherJoinersSnapshot) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    std::uint64_t const id_a = handshakeJoiner(host, link, link.client());
    std::uint64_t const id_b = handshakeJoiner(host, link, second_link);
    ASSERT_NE(id_a, k_unspawned_agent_id);
    ASSERT_NE(id_b, k_unspawned_agent_id);
    (void)link.client().receive();
    (void)second_link.receive();

    auto laser_of = [&](WorldState const& w) -> std::optional<bool> {
        for (PlayerState const& a : w.agents) {
            if (a.spawn.agent_id == id_a) return a.live.look.laser_on;
        }
        return std::nullopt;
    };
    ASSERT_EQ(laser_of(host.state()), std::optional<bool>{false});

    bool host_sees = false;
    bool b_sees = false;
    TestSnapshotReceiver b_snapshots;
    for (int t = 0; t < 60 && !(host_sees && b_sees); ++t) {
        PlayerControls held;
        held.laser_held = true;
        held.tick = host.state().tick + (k_tick_ns * ns);
        link.client().send(encodeInputs({held}));
        second_link.send(encodeInputs({PlayerControls{}}));
        link.advance();
        host.poll();
        host.tick();
        if (laser_of(host.state()) == std::optional<bool>{true}) host_sees = true;
        for (auto const& [from, dg] : second_link.receive()) {
            std::optional<ReceivedSnapshot> const received = b_snapshots.receive(dg);
            if (!received) continue;
            if (laser_of(received->world) == std::optional<bool>{true}) b_sees = true;
        }
    }
    EXPECT_TRUE(host_sees) << "the host's world never had the joiner's laser on";
    EXPECT_TRUE(b_sees) << "the other joiner's snapshot never had the laser on";
}

// Smoke test: A (uid U, name "Alice") joins, earns a stat, goes
// silent; B joins with the SAME uid U more than k_stale_takeover_ticks (but well under the 5s
// timeout) later and spawns -- A's stale slot is released at once and its row folds into B's,
// under B's own name. A third client's decoded k_stats shows the same. Then D (uid V) leaves by
// the ordinary 5s timeout: its row stays, present == false, under its own name.
TEST(NetSessionTest, StaleUidTwinFoldsAtOnceAndAnOrdinaryTimeoutLeavesADepartedRow) {
    GameMap const map = makeFlatMap();
    WorldState initial;  // no pre-existing ego -- every party below is a remote joiner
    LoopbackLink link;
    Channel& a_link = link.client();
    Channel& observer_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    constexpr std::uint64_t k_uid_u = 555;
    constexpr std::uint64_t k_uid_v = 909;

    // A joins, announces its identity, spawns, then earns a real stat (a sustained run gives it
    // a large, unmistakable top speed -- max-folded, so B's own at-rest 0 can never outrank it).
    std::uint64_t const a_id = handshakeJoiner(host, link, a_link);
    ASSERT_NE(a_id, k_unspawned_agent_id);
    a_link.send(encodePlayerInfo(AgentIdentity{.name = "Alice", .uid = k_uid_u}));
    // A single tick-tagged input, a couple ticks ahead of "now": GameServer::tick's own "becomes
    // the coasting input" rule keeps A running for the whole window below with no per-tick
    // resend needed (an untimestamped/stale-tagged input would only be dropped as late).
    PlayerInputState move_in;
    move_in.controls.move_right = true;
    move_in.controls.jet_held = true;
    move_in.controls.tick = tickFromNanos(toNanos(host.state().tick) + 2 * k_tick_ns);
    a_link.send(encodeInputs({move_in.controls}));
    for (int t = 0; t < 60; ++t) {
        link.advance();
        host.poll();
        host.tick();
        (void)a_link.receive();
    }
    // A neutral input takes over so A's velocity decays instead of continuing to accelerate --
    // top_speed_mm_s is a running MAX (physics_world.cpp never lowers it), so once the peak above
    // is reached it stays fixed for the rest of this test, however many more ticks pass.
    PlayerInputState stop_in;
    stop_in.controls.tick = tickFromNanos(toNanos(host.state().tick) + 2 * k_tick_ns);
    a_link.send(encodeInputs({stop_in.controls}));
    for (int t = 0; t < 40; ++t) {
        link.advance();
        host.poll();
        host.tick();
        (void)a_link.receive();
    }
    auto top_speed_of = [&](std::uint64_t id) -> std::int32_t {
        for (ScoreEntryData const& e : host.scores()) {
            if (e.agent_id == id) return e.top_speed_mm_s;
        }
        return -1;
    };
    std::int32_t const a_top_speed_captured = top_speed_of(a_id);
    ASSERT_GT(a_top_speed_captured, 1000) << "test setup: A must have visibly moved";

    // A goes silent -- past k_stale_takeover_ticks, well under the 5s (500-tick) timeout.
    for (int t = 0; t < k_stale_takeover_ticks + 50; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }

    // B joins with the SAME uid and name -- the realistic reconnect: identity announced before
    // the first spawn request (session/client_session.cpp's own join order).
    Channel& b_link = link.addClient();
    b_link.send(encodeHello());
    link.advance();
    host.poll();
    host.tick();
    (void)b_link.receive();  // the initial (unspawned) Welcome -- expected, and never repeats
    b_link.send(encodePlayerInfo(AgentIdentity{.name = "Alice", .uid = k_uid_u}));
    b_link.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    std::uint64_t b_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && b_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : b_link.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id != k_unspawned_agent_id) b_id = id;
        }
    }
    ASSERT_NE(b_id, k_unspawned_agent_id);
    ASSERT_NE(b_id, a_id);

    bool found_b_row = false;
    bool found_a_row = false;
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == b_id) {
            found_b_row = true;
            EXPECT_EQ(e.name, "Alice");
            EXPECT_TRUE(e.present);
            EXPECT_EQ(e.top_speed_mm_s, a_top_speed_captured);
        }
        if (e.agent_id == a_id) found_a_row = true;
    }
    EXPECT_TRUE(found_b_row) << "B's own row must carry A's folded totals";
    EXPECT_FALSE(found_a_row) << "A's old id must be gone from stats()";

    // A third client's own decoded k_stats shows the exact same thing (the wire, not just the
    // host's in-process accessor).
    bool observer_confirmed = false;
    observer_link.send(encodeHello());
    for (int t = 0; t < 210 && !observer_confirmed; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : observer_link.receive()) {
            if (messageType(dg) != MessageType::k_stats_batch) continue;
            for (ScoreEntryData const& e : decodeStatsBatch(dg).rows) {
                if (e.agent_id != b_id) continue;
                if (e.name == "Alice" && e.present && e.top_speed_mm_s == a_top_speed_captured) {
                    observer_confirmed = true;
                }
            }
        }
    }
    EXPECT_TRUE(observer_confirmed) << "a third client's own k_stats must show B's folded row";

    // D joins under a DIFFERENT uid, then leaves by the ordinary 5s timeout (never a stale
    // takeover, since nobody else ever claims uid V): its row stays, present == false, named.
    Channel& d_link = link.addClient();
    std::uint64_t const d_id = handshakeJoiner(host, link, d_link);
    ASSERT_NE(d_id, k_unspawned_agent_id);
    d_link.send(encodePlayerInfo(AgentIdentity{.name = "Vic", .uid = k_uid_v}));
    for (int t = 0; t < 5; ++t) {
        link.advance();
        host.poll();
        host.tick();
        (void)d_link.receive();
    }
    for (int t = 0; t < k_client_timeout_ticks + 10; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }
    bool found_departed_d = false;
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id != d_id) continue;
        found_departed_d = true;
        EXPECT_FALSE(e.present);
        EXPECT_EQ(e.name, "Vic");
    }
    EXPECT_TRUE(found_departed_d) << "D's departed row must still be in scores()";
}

// Two joiners sharing one uid both keep
// accumulating and neither is released while both are actively sending traffic -- only a STALE
// twin (see the smoke test above) is ever taken over.
TEST(NetSessionTest, TwoLiveJoinersWithTheSameUidBothKeepAccumulatingAndNeitherIsReleased) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    LoopbackLink link;
    Channel& a_link = link.client();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    constexpr std::uint64_t k_uid = 777;

    // A connects, announces uid k_uid, and spawns.
    a_link.send(encodeHello());
    link.advance();
    host.poll();
    host.tick();
    (void)a_link.receive();
    a_link.send(encodePlayerInfo(AgentIdentity{.name = "A", .uid = k_uid}));
    a_link.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    std::uint64_t a_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && a_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : a_link.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const welcomed = decodeWelcomeAgentId(dg);
            if (welcomed != k_unspawned_agent_id) a_id = welcomed;
        }
    }
    ASSERT_NE(a_id, k_unspawned_agent_id);

    // B connects and announces the SAME uid while A keeps sending a datagram at least every 10
    // ticks -- comfortably under k_stale_takeover_ticks, so A must never look stale to the scan
    // that runs the moment B's own uid becomes known (B's first spawn).
    Channel& b_link = link.addClient();
    b_link.send(encodeHello());
    link.advance();
    host.poll();
    host.tick();
    (void)b_link.receive();
    b_link.send(encodePlayerInfo(AgentIdentity{.name = "B", .uid = k_uid}));
    b_link.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 2000, 0}));
    std::uint64_t b_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && b_id == k_unspawned_agent_id; ++t) {
        if (t % 10 == 0) {
            PlayerInputState keep_alive;
            keep_alive.controls.tick = tickFromNanos(toNanos(host.state().tick) + 2 * k_tick_ns);
            a_link.send(encodeInputs({keep_alive.controls}));
        }
        link.advance();
        host.poll();
        host.tick();
        (void)a_link.receive();
        for (auto const& [from, dg] : b_link.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const welcomed = decodeWelcomeAgentId(dg);
            if (welcomed != k_unspawned_agent_id) b_id = welcomed;
        }
    }
    ASSERT_NE(b_id, k_unspawned_agent_id);
    ASSERT_NE(b_id, a_id) << "B must be its own agent -- A must not have been released/absorbed";

    bool found_a = false;
    bool found_b = false;
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == a_id) {
            found_a = true;
            EXPECT_TRUE(e.present) << "A, live and sending throughout, must not read departed";
        }
        if (e.agent_id == b_id) {
            found_b = true;
            EXPECT_TRUE(e.present);
        }
    }
    EXPECT_TRUE(found_a) << "A's own row must still be in scores() -- not folded away";
    EXPECT_TRUE(found_b) << "B's own row must be in scores()";
}

// A stale-uid takeover announces the SAME
// k_player_left match event an ordinary timeout does, on the very next tick() after the
// takeover (k_stale_takeover_ticks' own doc, and GameHost::releaseJoinerByPeer's).
TEST(NetSessionTest, StaleUidTakeoverAnnouncesAPlayerLeftLikeAnOrdinaryTimeout) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    LoopbackLink link;
    Channel& a_link = link.client();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    constexpr std::uint64_t k_uid = 42;

    // A connects, announces uid k_uid, and spawns.
    a_link.send(encodeHello());
    link.advance();
    host.poll();
    host.tick();
    (void)a_link.receive();
    a_link.send(encodePlayerInfo(AgentIdentity{.name = "A", .uid = k_uid}));
    a_link.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    std::uint64_t a_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && a_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : a_link.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const welcomed = decodeWelcomeAgentId(dg);
            if (welcomed != k_unspawned_agent_id) a_id = welcomed;
        }
    }
    ASSERT_NE(a_id, k_unspawned_agent_id);

    // A goes silent past k_stale_takeover_ticks.
    for (int t = 0; t < k_stale_takeover_ticks + 50; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }

    // B joins with the SAME uid; the poll()/tick() pair that pairs B's uid releases A, and the
    // very next tick() must carry A's k_player_left.
    Channel& b_link = link.addClient();
    b_link.send(encodeHello());
    link.advance();
    host.poll();
    host.tick();
    (void)b_link.receive();
    b_link.send(encodePlayerInfo(AgentIdentity{.name = "B", .uid = k_uid}));
    b_link.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    bool found_player_left_for_a = false;
    std::uint64_t b_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && b_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (MatchEventData const& e : host.matchEvents()) {
            if (e.kind == MatchEventKind::k_player_left && e.subject_agent == a_id) {
                found_player_left_for_a = true;
            }
        }
        for (auto const& [from, dg] : b_link.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const welcomed = decodeWelcomeAgentId(dg);
            if (welcomed != k_unspawned_agent_id) b_id = welcomed;
        }
    }
    ASSERT_NE(b_id, k_unspawned_agent_id);
    EXPECT_TRUE(found_player_left_for_a)
        << "a stale-uid takeover must announce k_player_left, like an ordinary timeout";
}

// -- The restart matrix ------------------------------------

// When the restarted client's traffic first reaches the host, measured in ticks since the old
// client's last datagram.
enum class RestartTiming : std::uint8_t {
    k_after_timeout,    // R1: the old joiner already timed out (k_client_timeout_ticks + 1)
    k_takeover,         // R2: exactly k_stale_takeover_ticks -- the stale-uid takeover
    k_before_takeover,  // R3: both live for a while, then the old one times out
};

// The order in which the restarted client announces its identity and its first spawn.
enum class IdentityOrder : std::uint8_t {
    k_identity_first,  // C1: k_player_info before the first k_spawn_request
                       // (session/client_session.cpp)
    k_spawn_first,     // C2: first spawn, then k_player_info
};

// The old client's body when it quit.
enum class OldBody : std::uint8_t {
    k_alive,  // S1
    k_dead,   // S2: died, its death-respawn body held until release
    k_gone,   // S2': died with no request on record (refused k_no_spot), pruned from the world
};

struct RestartCell {
    RestartTiming timing;
    IdentityOrder order;
    OldBody old_body;
    ModeKind mode;
};

std::string restartCellName(testing::TestParamInfo<RestartCell> const& info) {
    RestartCell const& cell = info.param;
    std::string name;
    switch (cell.timing) {
        case RestartTiming::k_after_timeout:
            name += "AfterTimeout";
            break;
        case RestartTiming::k_takeover:
            name += "AtTakeover";
            break;
        case RestartTiming::k_before_takeover:
            name += "BeforeTakeover";
            break;
    }
    name += cell.order == IdentityOrder::k_identity_first ? "_IdentityFirst" : "_SpawnFirst";
    name += cell.old_body == OldBody::k_alive  ? "_OldAlive"
            : cell.old_body == OldBody::k_dead ? "_OldDead"
                                               : "_OldGone";
    name += cell.mode == ModeKind::k_tdm ? "_Tdm" : "_Roam";
    return name;
}

class NetSessionRestartMatrixTest : public testing::TestWithParam<RestartCell> {};

// A player (uid U, "Alice") joins, earns a top speed, and quits -- alive or dead -- and the same
// config restarts and rejoins at the cell's timing and in the cell's identity/spawn order. Once
// the old slot is certainly gone, the host's own scores(), an observer's decoded k_stats and the
// restarted client's own decoded k_stats each hold exactly one row for that player: under the
// restarted client's welcomed id, present, carrying at least the old top speed.
TEST_P(NetSessionRestartMatrixTest, RestartedClientOwnsExactlyOnePresentRowWithItsOldStats) {
    RestartCell const cell = GetParam();
    GameMap const map = makeFlatMap();
    WorldState initial;
    LoopbackLink link;
    Channel& old_link = link.client();
    Channel& observer_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    if (cell.mode != ModeKind::k_roam) host.setModeRules(rulesFor(cell.mode));
    bool const teams = rulesFor(cell.mode).team_count > 0;

    constexpr std::uint64_t k_uid = 4242;
    AgentIdentity const identity{.name = "Alice", .uid = k_uid};

    Channel* new_link = nullptr;
    std::vector<ScoreEntryData> observer_rows;
    std::vector<ScoreEntryData> new_client_rows;
    bool observer_rows_fresh = false;
    bool new_client_rows_fresh = false;
    ReliableStream observer_stream;
    ReliableStream new_stream;
    std::int64_t client_ticks = 0;
    // One host tick: the observer (and the restarted client once it exists) stay alive and ack
    // the host's reliable stream, the newest k_stats each of them receives is kept.
    auto const step = [&]() {
        observer_link.send(encodeInputs({PlayerControls{}}));
        if (new_link != nullptr) new_link->send(encodeInputs({PlayerControls{}}));
        link.advance();
        host.poll();
        host.tick();
        ++client_ticks;
        std::vector<std::vector<std::byte>> arrived;
        for (auto& [from, dg] : observer_link.receive()) {
            observer_stream.unwrap(std::move(dg), &arrived);
        }
        for (std::vector<std::byte>& dg : observer_stream.drainOutgoing(client_ticks)) {
            observer_link.send(std::move(dg));
        }
        for (std::vector<std::byte> const& dg : arrived) {
            if (messageType(dg) != MessageType::k_stats_batch) continue;
            observer_rows = decodeStatsBatch(dg).rows;
            observer_rows_fresh = true;
        }
    };
    auto const drain_new_client = [&](std::uint64_t* welcomed_id) {
        std::vector<std::vector<std::byte>> arrived;
        for (auto& [from, dg] : new_link->receive()) {
            new_stream.unwrap(std::move(dg), &arrived);
        }
        for (std::vector<std::byte>& dg : new_stream.drainOutgoing(client_ticks)) {
            new_link->send(std::move(dg));
        }
        for (std::vector<std::byte> const& dg : arrived) {
            if (messageType(dg) == MessageType::k_stats_batch) {
                new_client_rows = decodeStatsBatch(dg).rows;
                new_client_rows_fresh = true;
            }
            if (welcomed_id == nullptr || messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id != k_unspawned_agent_id) *welcomed_id = id;
        }
    };

    observer_link.send(encodeHello());
    step();

    // The old client joins in the real client's order and earns an unmistakable top speed.
    old_link.send(encodeHello());
    step();
    (void)old_link.receive();
    if (teams) old_link.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    old_link.send(encodePlayerInfo(identity));
    old_link.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    std::uint64_t old_id = k_unspawned_agent_id;
    for (int t = 0; t < k_stale_takeover_ticks && old_id == k_unspawned_agent_id; ++t) {
        step();
        for (auto const& [from, dg] : old_link.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id != k_unspawned_agent_id) old_id = id;
        }
    }
    ASSERT_NE(old_id, k_unspawned_agent_id);
    old_link.send(encodePlayerInfo(identity));
    PlayerInputState move_in;
    move_in.controls.move_right = true;
    move_in.controls.jet_held = true;
    move_in.controls.tick = tickFromNanos(toNanos(host.state().tick) + 2 * k_tick_ns);
    old_link.send(encodeInputs({move_in.controls}));
    for (int t = 0; t < 60; ++t) {
        step();
        (void)old_link.receive();
    }
    PlayerInputState stop_in;
    stop_in.controls.tick = tickFromNanos(toNanos(host.state().tick) + 2 * k_tick_ns);
    old_link.send(encodeInputs({stop_in.controls}));
    for (int t = 0; t < 40; ++t) {
        step();
        (void)old_link.receive();
    }
    std::int32_t old_top_speed = -1;
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == old_id) old_top_speed = e.top_speed_mm_s;
    }
    ASSERT_GT(old_top_speed, 0) << "test setup: the old client must have visibly moved";

    // k_gone: a same-mode reset clears every last spawn request and keeps the body, so the death
    // below has nothing to respawn at.
    if (cell.old_body == OldBody::k_gone) {
        host.resetTeamsForNewMode();
        ASSERT_TRUE(std::any_of(host.state().agents.begin(), host.state().agents.end(),
                                [&](PlayerState const& a) { return a.spawn.agent_id == old_id; }))
            << "test setup: the reset must keep the old body";
    }
    // The old client's last datagram: a ping while alive, or its own suicide.
    old_link.send(cell.old_body == OldBody::k_alive ? encodePing(0) : encodeSuicideRequest());
    step();
    int silent_ticks = 1;
    auto const old_has_body = [&]() {
        return std::any_of(host.state().agents.begin(), host.state().agents.end(),
                           [&](PlayerState const& a) { return a.spawn.agent_id == old_id; });
    };
    if (cell.old_body == OldBody::k_dead) {
        ASSERT_TRUE(std::any_of(host.state().agents.begin(), host.state().agents.end(),
                                [&](PlayerState const& a) {
                                    return a.spawn.agent_id == old_id && a.spawn.hold_until_release;
                                }))
            << "test setup: the old body must be replaced by a held one";
    } else if (cell.old_body == OldBody::k_gone) {
        ASSERT_FALSE(old_has_body()) << "test setup: the old body must be pruned";
    } else {
        ASSERT_TRUE(old_has_body());
    }

    int restart_at = 1;
    switch (cell.timing) {
        case RestartTiming::k_after_timeout:
            restart_at = k_client_timeout_ticks + 1;
            break;
        case RestartTiming::k_takeover:
            restart_at = k_stale_takeover_ticks;
            break;
        case RestartTiming::k_before_takeover:
            restart_at = 1;
            break;
    }
    for (; silent_ticks < restart_at; ++silent_ticks) step();
    if (cell.timing == RestartTiming::k_after_timeout) {
        std::vector<std::uint64_t> const ids = host.clientIds();
        ASSERT_EQ(std::count(ids.begin(), ids.end(), old_id), 0)
            << "test setup: the old joiner must have timed out before the restart";
    }

    // The restarted client: same config, so the same uid and name.
    new_link = &link.addClient();
    new_link->send(encodeHello());
    step();
    ++silent_ticks;
    drain_new_client(nullptr);
    if (teams) new_link->send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    if (cell.order == IdentityOrder::k_identity_first) new_link->send(encodePlayerInfo(identity));
    new_link->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    std::uint64_t new_id = k_unspawned_agent_id;
    for (int t = 0; t < k_stale_takeover_ticks && new_id == k_unspawned_agent_id; ++t) {
        step();
        ++silent_ticks;
        drain_new_client(&new_id);
    }
    ASSERT_NE(new_id, k_unspawned_agent_id);
    // Every adopted Welcome re-announces the identity (session/client_session.cpp); in the
    // spawn-first order this is the first announcement.
    new_link->send(encodePlayerInfo(identity));
    if (cell.timing == RestartTiming::k_before_takeover) {
        ASSERT_LT(silent_ticks, k_stale_takeover_ticks)
            << "test setup: the restart must complete before the old joiner looks stale";
    }
    if (cell.timing == RestartTiming::k_takeover) {
        // The uid is known by now in either order (the identity was just re-announced): one poll
        // later the stale twin must be gone -- by the takeover, long before the timeout could.
        step();
        ++silent_ticks;
        drain_new_client(nullptr);
        ASSERT_LT(silent_ticks, k_client_timeout_ticks)
            << "test setup: this check must run before the ordinary timeout could release it";
        std::vector<std::uint64_t> const ids = host.clientIds();
        EXPECT_EQ(std::count(ids.begin(), ids.end(), old_id), 0)
            << "the stale-uid takeover did not release the old joiner";
    }

    // Until the old slot is certainly gone, then until each view has received a fresh k_stats.
    for (; silent_ticks <= k_client_timeout_ticks + 1; ++silent_ticks) {
        step();
        drain_new_client(nullptr);
    }
    observer_rows_fresh = false;
    new_client_rows_fresh = false;
    for (int t = 0; t < k_client_timeout_ticks && !(observer_rows_fresh && new_client_rows_fresh);
         ++t) {
        step();
        drain_new_client(nullptr);
    }
    ASSERT_TRUE(observer_rows_fresh) << "the observer never received a k_stats";
    ASSERT_TRUE(new_client_rows_fresh) << "the restarted client never received a k_stats";

    auto const expect_one_present_row = [&](std::vector<ScoreEntryData> const& rows,
                                            char const* view) {
        int player_rows = 0;
        for (ScoreEntryData const& e : rows) {
            bool const belongs = e.agent_id == old_id || e.agent_id == new_id || e.name == "Alice";
            if (!belongs) continue;
            ++player_rows;
            EXPECT_EQ(e.agent_id, new_id) << view << ": the row must sit under the welcomed id";
            EXPECT_TRUE(e.present) << view << ": the restarted player's row reads departed";
            EXPECT_EQ(e.name, "Alice") << view;
            EXPECT_GE(e.top_speed_mm_s, old_top_speed) << view << ": the old stats were lost";
        }
        EXPECT_EQ(player_rows, 1) << view << ": the restarted player must own exactly one row";
    };
    expect_one_present_row(host.scores(), "host.scores()");
    expect_one_present_row(observer_rows, "observer k_stats");
    expect_one_present_row(new_client_rows, "restarted client k_stats");
}

using RestartCellTuple = std::tuple<RestartTiming, IdentityOrder, OldBody, ModeKind>;

INSTANTIATE_TEST_SUITE_P(
    RestartMatrix, NetSessionRestartMatrixTest,
    testing::ConvertGenerator<RestartCellTuple>(
        testing::Combine(testing::Values(RestartTiming::k_after_timeout, RestartTiming::k_takeover,
                                         RestartTiming::k_before_takeover),
                         testing::Values(IdentityOrder::k_identity_first,
                                         IdentityOrder::k_spawn_first),
                         testing::Values(OldBody::k_alive, OldBody::k_dead, OldBody::k_gone),
                         testing::Values(ModeKind::k_roam, ModeKind::k_tdm)),
        [](RestartCellTuple const& t) {
            return RestartCell{std::get<0>(t), std::get<1>(t), std::get<2>(t), std::get<3>(t)};
        }),
    restartCellName);

// -- A body taken while the player stays connected ----------

// One host tick with every channel in `keep_alive` sending an empty input batch first, so none
// of them times out while a test waits on the host.
void tickKeepingAlive(GameHost& host, LoopbackLink& link, std::vector<Channel*> const& keep_alive) {
    for (Channel* channel : keep_alive) channel->send(encodeInputs({PlayerControls{}}));
    link.advance();
    host.poll();
    host.tick();
}

// Drives `client` through the real client's join order (session/client_session.cpp): Hello, the
// funnel's team pick when `team` is set, its identity, then its first spawn at (`x_mm`, 0). Returns
// the id the spawned Welcome carried, k_unspawned_agent_id when none arrived.
std::uint64_t joinInRealOrder(GameHost& host, LoopbackLink& link, Channel& client,
                              AgentIdentity const& identity, std::optional<std::uint8_t> team,
                              std::int64_t x_mm, std::vector<Channel*> const& keep_alive,
                              suit::SuitType suit = suit::SuitType::k_light) {
    client.send(encodeHello());
    tickKeepingAlive(host, link, keep_alive);
    (void)client.receive();
    if (team) client.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, *team}));
    client.send(encodePlayerInfo(identity));
    client.send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit), x_mm, 0}));
    for (int t = 0; t < k_stale_takeover_ticks; ++t) {
        tickKeepingAlive(host, link, keep_alive);
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id != k_unspawned_agent_id) return id;
        }
    }
    return k_unspawned_agent_id;
}

// Ticks (keeping `keep_alive` alive) until `observer` receives a k_stats, and returns its decoded
// rows -- empty when none arrived within k_client_timeout_ticks.
std::vector<ScoreEntryData> nextObservedStats(GameHost& host, LoopbackLink& link, Channel& observer,
                                              std::vector<Channel*> const& keep_alive) {
    (void)observer.receive();
    for (int t = 0; t < k_client_timeout_ticks; ++t) {
        tickKeepingAlive(host, link, keep_alive);
        for (auto const& [from, dg] : observer.receive()) {
            if (messageType(dg) == MessageType::k_stats_batch) return decodeStatsBatch(dg).rows;
        }
    }
    return {};
}

bool hostHasBody(GameHost const& host, std::uint64_t agent_id) {
    return std::any_of(host.state().agents.begin(), host.state().agents.end(),
                       [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
}

// Exactly one row in `rows` carries `agent_id` or `name`, and it is `agent_id`'s own, present.
void expectOnePresentRow(std::vector<ScoreEntryData> const& rows, std::uint64_t agent_id,
                         std::string const& name, char const* view) {
    int player_rows = 0;
    for (ScoreEntryData const& e : rows) {
        if (e.agent_id != agent_id && e.name != name) continue;
        ++player_rows;
        EXPECT_EQ(e.agent_id, agent_id) << view;
        EXPECT_TRUE(e.present) << view << ": a connected, playing joiner's row reads departed";
    }
    EXPECT_EQ(player_rows, 1) << view << ": the joiner must own exactly one row";
}

// A listen host's round-based match (duel): a joiner enters the ladder as a spectator and a
// warmup promotion hands it a duelist slot and a body. Playing, its row is present -- on the
// host's own scores() and on an observer's decoded k_stats.
TEST(NetSessionTest, DuelJoinerPromotedToADuelistKeepsAPresentRow) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& joiner_link = link.client();
    Channel& observer_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& loadout, double x, double y) { return makeAgent(x, y, 0, loadout.suit); },
        256, 5);
    host.setModeRules(rulesFor(ModeKind::k_duel));
    observer_link.send(encodeHello());
    tickKeepingAlive(host, link, {});

    std::vector<Channel*> const alive = {&observer_link, &joiner_link};
    AgentIdentity const identity{.name = "Alice", .uid = 31};
    std::uint64_t const joiner_id = joinInRealOrder(host, link, joiner_link, identity, 2, 2000,
                                                    {&observer_link}, suit::SuitType::k_medium);
    ASSERT_NE(joiner_id, k_unspawned_agent_id);
    for (int t = 0; t < k_client_timeout_ticks && !hostHasBody(host, joiner_id); ++t) {
        tickKeepingAlive(host, link, alive);
    }
    ASSERT_TRUE(hostHasBody(host, joiner_id)) << "test setup: the promotion must spawn the joiner";

    std::vector<ScoreEntryData> const observed =
        nextObservedStats(host, link, observer_link, alive);
    ASSERT_TRUE(hostHasBody(host, joiner_id));
    expectOnePresentRow(host.scores(), joiner_id, identity.name, "host.scores()");
    expectOnePresentRow(observed, joiner_id, identity.name, "observer k_stats");
}

// tdm: a spawned joiner switches team -- the host takes its body -- and respawns on the new
// team. Playing again, its row is present on the host and on an observer's decoded k_stats.
TEST(NetSessionTest, TdmJoinerSwitchingTeamAndRespawningKeepsAPresentRow) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    LoopbackLink link;
    Channel& joiner_link = link.client();
    Channel& observer_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));
    observer_link.send(encodeHello());
    tickKeepingAlive(host, link, {});

    std::vector<Channel*> const alive = {&observer_link, &joiner_link};
    AgentIdentity const identity{.name = "Alice", .uid = 32};
    std::uint64_t const joiner_id =
        joinInRealOrder(host, link, joiner_link, identity, 1, 2000, {&observer_link});
    ASSERT_NE(joiner_id, k_unspawned_agent_id);
    ASSERT_TRUE(hostHasBody(host, joiner_id));

    joiner_link.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    tickKeepingAlive(host, link, alive);
    ASSERT_FALSE(hostHasBody(host, joiner_id)) << "test setup: a team switch takes the body";
    joiner_link.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 2000, 0}));
    // The respawn lands once the spawn request limit since the first spawn has passed.
    for (std::int64_t t = 0;
         t <= k_spawn_request_min_interval_ns / k_physics_tick_ns && !hostHasBody(host, joiner_id);
         ++t) {
        tickKeepingAlive(host, link, alive);
    }
    ASSERT_TRUE(hostHasBody(host, joiner_id)) << "test setup: the respawn must land";

    std::vector<ScoreEntryData> const observed =
        nextObservedStats(host, link, observer_link, alive);
    expectOnePresentRow(host.scores(), joiner_id, identity.name, "host.scores()");
    expectOnePresentRow(observed, joiner_id, identity.name, "observer k_stats");
}

// roam: a spawned joiner goes spectating (the host takes its body), then picks a team again and
// respawns. Playing again, its row is present on the host and on an observer's decoded k_stats.
TEST(NetSessionTest, RoamJoinerSpectatingThenRejoiningKeepsAPresentRow) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    LoopbackLink link;
    Channel& joiner_link = link.client();
    Channel& observer_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    observer_link.send(encodeHello());
    tickKeepingAlive(host, link, {});

    std::vector<Channel*> const alive = {&observer_link, &joiner_link};
    AgentIdentity const identity{.name = "Alice", .uid = 33};
    std::uint64_t const joiner_id =
        joinInRealOrder(host, link, joiner_link, identity, 0, 2000, {&observer_link});
    ASSERT_NE(joiner_id, k_unspawned_agent_id);
    ASSERT_TRUE(hostHasBody(host, joiner_id));

    joiner_link.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
    tickKeepingAlive(host, link, alive);
    ASSERT_FALSE(hostHasBody(host, joiner_id)) << "test setup: spectating takes the body";
    joiner_link.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 0}));
    joiner_link.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 2000, 0}));
    // The respawn lands once the spawn request limit since the first spawn has passed.
    for (std::int64_t t = 0;
         t <= k_spawn_request_min_interval_ns / k_physics_tick_ns && !hostHasBody(host, joiner_id);
         ++t) {
        tickKeepingAlive(host, link, alive);
    }
    ASSERT_TRUE(hostHasBody(host, joiner_id)) << "test setup: the respawn must land";

    std::vector<ScoreEntryData> const observed =
        nextObservedStats(host, link, observer_link, alive);
    expectOnePresentRow(host.scores(), joiner_id, identity.name, "host.scores()");
    expectOnePresentRow(observed, joiner_id, identity.name, "observer k_stats");
}

// GameHost::changeMap's own contract with two connected joiners: both keep their agent id across
// the change but lose their body, the very next snapshot each receives afterwards names no base, no
// reservation survives, a fresh spawn request still works on the new map, and serverInfo() is
// updated to the new map's wire form.
TEST(NetSessionTest, ChangeMapReWelcomesBothJoinersBodilessAndTheNextSnapshotNamesNoBase) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.configureServerInfo("test", "maps/ubdev_testbed.map.ubd", 8, true);

    std::uint64_t const id_a = handshakeJoiner(host, link, link.client());
    std::uint64_t const id_b = handshakeJoiner(host, link, second_link);
    ASSERT_NE(id_a, k_unspawned_agent_id);
    ASSERT_NE(id_b, k_unspawned_agent_id);
    ASSERT_NE(id_a, id_b);
    ASSERT_TRUE(hasAgent(host.state(), id_a));
    ASSERT_TRUE(hasAgent(host.state(), id_b));
    (void)link.client().receive();  // drain whatever cadence traffic is already queued
    (void)second_link.receive();

    host.changeMap("ubd_cave", makeFlatMap(), WorldState{});

    EXPECT_EQ(host.serverInfo().map_name, "maps/ubd_cave.map.ubd");
    EXPECT_FALSE(hasAgent(host.state(), id_a)) << "a re-Welcomed joiner has no body";
    EXPECT_FALSE(hasAgent(host.state(), id_b));
    EXPECT_TRUE(host.spawnMarkers().empty()) << "changeMap clears every reservation";

    bool welcome_a = false;
    bool welcome_b = false;
    bool snapshot_a = false;
    bool snapshot_b = false;
    TestSnapshotReceiver a_snapshots;
    TestSnapshotReceiver b_snapshots;
    auto const expect_first = [](std::vector<std::byte> const& dg, ReceivedSnapshot const& got) {
        EXPECT_FALSE(decodeSnapshotPartHeader(dg).base_tick_ns.has_value());
        EXPECT_EQ(got.sections, k_joined_snapshot_sections);
    };
    for (int t = 0; t < 40 && !(snapshot_a && snapshot_b); ++t) {
        link.advance();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) == MessageType::k_welcome) {
                EXPECT_EQ(decodeWelcomeAgentId(dg), id_a) << "a joiner must keep its own id";
                welcome_a = true;
                (void)a_snapshots.receive(dg);
            } else if (std::optional<ReceivedSnapshot> const received = a_snapshots.receive(dg)) {
                if (!welcome_a || snapshot_a) continue;
                snapshot_a = true;
                expect_first(dg, *received);
            }
        }
        for (auto const& [from, dg] : second_link.receive()) {
            if (messageType(dg) == MessageType::k_welcome) {
                EXPECT_EQ(decodeWelcomeAgentId(dg), id_b);
                welcome_b = true;
                (void)b_snapshots.receive(dg);
            } else if (std::optional<ReceivedSnapshot> const received = b_snapshots.receive(dg)) {
                if (!welcome_b || snapshot_b) continue;
                snapshot_b = true;
                expect_first(dg, *received);
            }
        }
    }
    EXPECT_TRUE(welcome_a) << "joiner a was never re-Welcomed";
    EXPECT_TRUE(welcome_b) << "joiner b was never re-Welcomed";
    EXPECT_TRUE(snapshot_a) << "no snapshot after the re-Welcome";
    EXPECT_TRUE(snapshot_b) << "no snapshot after the re-Welcome";

    // A fresh spawn request on the new map still works, for the id it kept.
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    bool respawned = false;
    for (int t = 0; t < 40 && !respawned; ++t) {
        link.advance();
        host.poll();
        host.tick();
        respawned = hasAgent(host.state(), id_a);
    }
    EXPECT_TRUE(respawned) << "a spawn request after a map change must still work";
}

// Smoke test: an admin joiner's own "/force map <name>" chat command reaches the host, its
// private CommandReply lands on that joiner alone (never the public ring, never the local ego),
// and once the session thread's own role (resolve + load the map, then GameHost::changeMap) is
// played back, both ends of the wire agree on the new map.
TEST(NetSessionTest, MapChatCommandPrivatelyRepliesAndTheAppliedChangeReachesBothEnds) {
    GameMap const map = loadMap("maps/ubdev_testbed.map.ubd");
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.configureServerInfo("test", "maps/ubdev_testbed.map.ubd", 8, true);
    host.setMapCatalog(
        {{"ubd_cave", "ubdev_testbed"},
         {"ubd_cave", "ubdev_testbed"}});  // "ubd_cave" is the unique second stem asked for below

    std::uint64_t const joiner_id = handshakeJoiner(host, link, link.client());
    ASSERT_NE(joiner_id, k_unspawned_agent_id);

    host.postLocalChat(ChatScope::k_all, "/force admin " + std::to_string(joiner_id));
    (void)host.takeLocalChat();
    ReliableStream joiner_stream;
    std::int64_t ticks = 0;
    joiner_stream.send(encodeChat(ChatMessage{ChatScope::k_all, "/force map cave"}));
    for (std::vector<std::byte>& dg : joiner_stream.drainOutgoing(++ticks)) {
        link.client().send(std::move(dg));
    }

    std::vector<ChatLine> private_lines;
    std::int64_t const hold_ticks = k_map_switch_hold_s * 1'000'000'000LL / k_physics_tick_ns;
    for (std::int64_t t = 0; t < hold_ticks + 20; ++t) {
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive())
            joiner_stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_chat_line) {
                ChatLine line = decodeChatLine(dg);
                if (!line.text.starts_with("switching map") && !line.text.ends_with(" is admin"))
                    private_lines.push_back(std::move(line));
            }
        }
        for (std::vector<std::byte>& dg : joiner_stream.drainOutgoing(++ticks)) {
            link.client().send(std::move(dg));
        }
    }
    ASSERT_EQ(private_lines.size(), 1u) << "the command's reply must reach the sender exactly once";
    EXPECT_EQ(private_lines[0].text,
              "changing map to ubd_cave (" + std::string(modeName(ModeRules{}.kind)) + ")");
    for (ChatLine const& line : host.takeLocalChat()) {
        EXPECT_EQ(line.from_agent, k_server_chat_agent_id) << line.text;
        EXPECT_TRUE(line.text.starts_with("switching map"))
            << "the local ego got more than the countdown broadcast: " << line.text;
    }

    std::vector<PendingCommand> const commands = host.takePendingCommands();
    ASSERT_EQ(commands.size(), 1u);
    EXPECT_EQ(commands[0].from_agent, joiner_id);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(commands[0].command));
    std::string const pending = std::get<ChangeMapCommand>(commands[0].command).stem;
    EXPECT_EQ(pending, "ubd_cave");
    EXPECT_TRUE(host.takePendingCommands().empty()) << "cleared on read";

    // The session thread's own role (Design "Dispatch"): resolve and load the requested map, then
    // apply the change.
    GameMap const cave = loadMap("maps/" + pending + ".map.ubd");
    host.changeMap(pending, cave, WorldState{});

    EXPECT_EQ(host.serverInfo().map_name, "maps/ubd_cave.map.ubd");
    EXPECT_FALSE(hasAgent(host.state(), joiner_id))
        << "the host's world is now the fresh, bodiless one";

    std::optional<std::string> client_session_map;
    for (int t = 0; t < 20 && !client_session_map.has_value(); ++t) {
        link.advance();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) == MessageType::k_session_info) {
                client_session_map = decodeSessionInfo(dg).map_name;
            }
        }
    }
    ASSERT_TRUE(client_session_map.has_value()) << "the client was never told about the new map";
    EXPECT_EQ(*client_session_map, host.serverInfo().map_name) << "both ends must agree on the map";
}

// Agent A looks a quarter turn round with a raised pitch and jets forward; joiner B predicts A on
// the controls A's state carries (its view, laser bit and held levels), so it reads A's look, jet
// bit and jet direction as the newest snapshot left them -- and reads A as not jetting once a
// snapshot says A let go.
TEST(NetSessionTest, AJoinerSeesARemotesLookJetBitAndJetDirectionFromTheNewestSnapshot) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    server.setConstraint(freeHeading());
    std::uint64_t const a = server.addAgent(makeAgent(0.0, 5000.0));
    std::uint64_t const b = server.addAgent(makeAgent(-3000.0, 5000.0));
    GameClient client_b(map, b, server.state(), 512);
    client_b.setConstraintOverride(freeHeading());
    LoopbackLink link_b;

    std::int64_t last_b = -1;
    std::optional<PlayerState> a_in_newest;  // A as the newest snapshot B applied holds it
    auto pull = [&] {
        for (auto const& [from, dg] : link_b.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_b) {
                client_b.applySnapshot(snap);
                last_b = toNanos(snap.tick);
                for (PlayerState const& agent : snap.agents) {
                    if (agent.spawn.agent_id == a) a_in_newest = agent;
                }
            }
        }
    };
    auto a_in = [&](WorldState const& w) -> PlayerState const* {
        for (PlayerState const& agent : w.agents) {
            if (agent.spawn.agent_id == a) return &agent;
        }
        return nullptr;
    };
    auto run = [&](bool jet, int ticks) {
        for (int t = 0; t < ticks; ++t) {
            link_b.advance();
            pull();
            link_b.client().send(
                serializePlayerInput(predictStamped(client_b, PlayerInputState{})));
            for (auto const& [from, dg] : link_b.server().receive()) {
                server.setInput(b, deserializePlayerInput(dg));
            }
            PlayerInputState in;
            in.controls.view_yaw = yawToQuantum(std::numbers::pi / 2.0);
            in.controls.view_pitch = 4000;
            in.controls.move_forward = true;
            in.controls.jet_held = jet;
            server.setInput(a, in);
            server.tick();
            link_b.server().send(server.snapshot());
        }
    };

    run(/*jet=*/true, 30);
    ASSERT_TRUE(a_in_newest.has_value()) << "B applied a snapshot holding A";
    ASSERT_TRUE(a_in_newest->live.body.jetting) << "test setup: A jets in B's newest snapshot";
    Vec3<double> const dir = a_in_newest->live.body.jet_thrust_dir;
    EXPECT_GT(dir.y, 0.0) << "A jets toward its quarter-turn heading";
    PlayerState const* seen = a_in(client_b.state());
    ASSERT_NE(seen, nullptr);
    EXPECT_GT(toNanos(client_b.tick()), last_b) << "B predicted past the snapshot";
    EXPECT_EQ(seen->live.look.view_yaw, a_in_newest->live.look.view_yaw);
    EXPECT_EQ(seen->live.look.view_yaw, yawToQuantum(std::numbers::pi / 2.0));
    EXPECT_EQ(seen->live.look.view_pitch, a_in_newest->live.look.view_pitch);
    EXPECT_NE(seen->live.look.view_pitch, 0);
    EXPECT_TRUE(seen->live.body.jetting);
    EXPECT_EQ(seen->live.body.jet_thrust_dir.x, dir.x);
    EXPECT_EQ(seen->live.body.jet_thrust_dir.y, dir.y);
    EXPECT_EQ(seen->live.body.jet_thrust_dir.z, dir.z);

    run(/*jet=*/false, 30);
    ASSERT_FALSE(a_in_newest->live.body.jetting) << "test setup: A stopped in the newest snapshot";
    seen = a_in(client_b.state());
    ASSERT_NE(seen, nullptr);
    EXPECT_FALSE(seen->live.body.jetting);
    EXPECT_EQ(seen->live.body.jet_thrust_dir.x, 0.0);
    EXPECT_EQ(seen->live.body.jet_thrust_dir.y, 0.0);
    EXPECT_EQ(seen->live.body.jet_thrust_dir.z, 0.0);
}

}  // namespace
}  // namespace unbound
