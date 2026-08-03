#include "src/fpsz/server/game_host.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/net/loopback_link.hpp"
#include "src/fpsz/net/messages.hpp"
#include "src/fpsz/net/reliable_events.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/sync/byte_delta.hpp"
#include "src/fpsz/sync/serialization.hpp"
#include "src/fpsz/testing/net_test_util.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {
namespace {

// Fixtures (flat map, agents) come from testing/net_test_util.hpp, shared
// across the netcode suites.

std::uint64_t handshake(GameHost& host, LoopbackLink& link) {
    link.client().send(encodeHello());
    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                link.client().send(encodeSpawnRequest(SpawnRequestData{SuitType::k_light, 0, 0}));
            } else {
                my_id = id;
            }
        }
    }
    return my_id;
}

// The core of the reported disc bug: a single-tick fire "click" (one input with
// fire_held, among held-false inputs) must still produce a shot. With the old
// latest-wins input handling it was routinely collapsed away; the ordered jitter
// buffer applies every buffered input, so the rising edge is seen. Sent as a
// redundant batch, exactly like the client does.
TEST(GameHostTest, SingleTickFireClickInABatchProducesAShot) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;  // lossless, zero latency
    GameHost host(
        map, initial, &link.server(),
        [](SuitType suit, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.suit_type = suit;
            return p;
        },
        256, 5);

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    std::int64_t const base = toNanos(host.state().tick);
    auto input_at = [&](int k, bool fire) {
        PlayerInputState s;
        s.timestamp = tickFromNanos(base + static_cast<std::int64_t>(k + 1) * 10'000'000);
        s.desired_weapon = WeaponType::k_chaingun;
        s.fire_held = fire;
        s.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        s.dash_double_tap_window = 250'000'000 * ns;
        return s;
    };
    // A lone click at k=1, surrounded by held-false -- and delivered as a batch.
    link.client().send(encodeInputs({input_at(0, false), input_at(1, true), input_at(2, false)}));

    int max_owned_projectiles = 0;
    for (int t = 0; t < 30; ++t) {
        link.advance();
        host.poll();
        host.tick();
        int owned = 0;
        for (ProjectileState const& p : host.state().projectiles)
            if (p.owner == my_id) ++owned;
        max_owned_projectiles = std::max(max_owned_projectiles, owned);
    }
    EXPECT_GE(max_owned_projectiles, 1) << "the single-tick fire click never produced a shot";
}

// Regression for the respawn desync: respawnLocal injects a spawn state whose
// timestamp is a fresh epoch (makeSpawnState leaves it at 0) at the FRONT of
// the agents vector -- and stepWorld used to derive the world tick from that
// agent, so the world clock jumped backwards and the joiner's monotonic
// snapshot guard rejected every later snapshot forever.
TEST(GameHostTest, HostRespawnKeepsTheWorldClockMonotonic) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    for (int t = 0; t < 50; ++t) host.tick();
    std::int64_t const before_ns = toNanos(host.state().tick);
    ASSERT_EQ(before_ns, 50LL * 10'000'000);

    host.respawnLocal(makeAgent(1000.0, 5000.0, k_ego_agent_id));  // timestamp = 0 state
    host.tick();

    EXPECT_EQ(toNanos(host.state().tick), before_ns + 10'000'000)
        << "respawn dragged the world clock (snapshots would be rejected as stale)";
    // The respawned ego runs on the world clock, not its own spawn epoch.
    ASSERT_FALSE(host.state().agents.empty());
    EXPECT_EQ(toNanos(host.state().agents.front().timestamp), toNanos(host.state().tick));
}

// The latency probe the adaptive prediction lead is built on: the host echoes
// a ping's opaque stamp straight back as a pong.
TEST(GameHostTest, EchoesPingAsPong) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    link.client().send(encodePing(987654321));
    link.advance();
    host.poll();
    host.tick();

    bool pong_seen = false;
    for (std::vector<std::byte> const& dg : link.client().receive()) {
        if (messageType(dg) != MessageType::k_pong) continue;  // snapshots interleave
        EXPECT_EQ(decodePong(dg), 987654321);
        pong_seen = true;
    }
    EXPECT_TRUE(pong_seen) << "the host never echoed the ping";
}

// Snapshot delta compression, end to end at the host: once the client acks a
// snapshot tick, later cadence snapshots arrive as byte-deltas against that
// baseline, reconstruct to EXACTLY the authoritative world, and are smaller
// than the full snapshot they replace.
TEST(GameHostTest, SendsDeltaSnapshotsOnceAcked) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    // Grab the first full cadence snapshot as our baseline and ack it.
    std::vector<std::byte> base_bytes;
    std::int64_t base_ns = -1;
    for (int t = 0; t < 20 && base_ns < 0; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (messageType(dg) != MessageType::k_snapshot) continue;
            WorldState const snap = decodeSnapshot(dg);
            base_ns = toNanos(snap.tick);
            base_bytes = serializeWorldState(snap);  // deterministic: server-identical bytes
        }
    }
    ASSERT_GT(base_ns, 0) << "no full snapshot arrived to use as a baseline";
    link.client().send(encodeSnapshotAck(base_ns));

    // The next cadence snapshots must come as deltas that rebuild the exact
    // authoritative world (compared right after the sending tick()).
    bool delta_seen = false;
    for (int t = 0; t < 20 && !delta_seen; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (messageType(dg) != MessageType::k_delta_snapshot) continue;
            EXPECT_EQ(decodeDeltaSnapshotBaseTick(dg), base_ns);
            std::vector<std::byte> const delta = decodeDeltaSnapshotDelta(dg);
            std::vector<std::byte> const rebuilt = decodeByteDelta(base_bytes, delta);
            EXPECT_LT(delta.size(), rebuilt.size()) << "delta did not actually compress";
            WorldState const world = deserializeWorldState(rebuilt);
            EXPECT_EQ(worldSignature(world), worldSignature(host.state()))
                << "delta-reconstructed world diverged from the authoritative one";
            delta_seen = true;
        }
    }
    EXPECT_TRUE(delta_seen) << "host never switched to delta snapshots after the ack";
}

// Client liveness: a joiner that goes silent past the timeout loses its body
// (no ghost standing on the field) and the slot reopens -- a returning client
// handshakes fresh and gets a NEW id.
TEST(GameHostTest, DropsTimedOutClientAndAcceptsRejoin) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    std::uint64_t const first_id = handshake(host, link);
    ASSERT_NE(first_id, k_unspawned_agent_id);
    ASSERT_TRUE(hasAgent(host.state(), first_id));

    // Silence for just over the 5s timeout: the agent must be gone.
    for (int t = 0; t < 510; ++t) {
        link.advance();
        host.poll();
        host.tick();
        (void)link.client().receive();  // drain, but send nothing
    }
    EXPECT_FALSE(hasAgent(host.state(), first_id)) << "ghost body survived the timeout";
    EXPECT_FALSE(host.clientId().has_value()) << "slot never reopened";

    // The client comes back: fresh handshake, fresh id.
    std::uint64_t const second_id = handshake(host, link);
    ASSERT_NE(second_id, k_unspawned_agent_id);
    EXPECT_NE(second_id, first_id);
    EXPECT_TRUE(hasAgent(host.state(), second_id));
}

// Join metadata: once the joiner announces its identity (k_player_info) and
// spawns, the host's roster broadcast carries BOTH identities keyed by agent
// id -- what makes names/colors globally identical on every screen.
TEST(GameHostTest, BroadcastsRosterWithHostAndJoinerIdentity) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setLocalIdentity(PlayerInfoData{"hosty", 10, 20, 30});

    link.client().send(encodePlayerInfo(PlayerInfoData{"joiny", 200, 100, 50}));
    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    bool roster_seen = false;
    // The spawn-triggered broadcast is drained inside handshake(); wait for
    // the slow re-broadcast (every 200 ticks) that heals exactly this case.
    for (int t = 0; t < 250 && !roster_seen; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (messageType(dg) != MessageType::k_roster) continue;
            std::vector<RosterEntryData> const roster = decodeRoster(dg);
            if (roster.size() != 2) continue;  // pre-spawn broadcasts carry only the host
            EXPECT_EQ(roster[0].agent_id, k_ego_agent_id);
            EXPECT_EQ(roster[0].info.name, "hosty");
            EXPECT_EQ(roster[1].agent_id, my_id);
            EXPECT_EQ(roster[1].info.name, "joiny");
            EXPECT_EQ(roster[1].info.color_r, 200);
            roster_seen = true;
        }
    }
    EXPECT_TRUE(roster_seen) << "no roster with both identities arrived";
}

// Spawn markers mirror the roster: the host persists its own chosen spawn and
// the joiner's (announced via k_spawn_marker), then broadcasts the set as
// k_spawn_markers keyed by agent id -- what draws everyone's spawn marker.
TEST(GameHostTest, BroadcastsSpawnMarkersWithHostAndJoiner) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setLocalSpawnMarker(SpawnMarkerData{111, 222, 1000, 0, SuitType::k_heavy});

    link.client().send(encodeSpawnMarker(SpawnMarkerData{-333, 444, 0, -1000, SuitType::k_medium}));
    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    bool markers_seen = false;
    for (int t = 0; t < 250 && !markers_seen; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (messageType(dg) != MessageType::k_spawn_markers) continue;
            std::vector<SpawnMarkerEntryData> const markers = decodeSpawnMarkers(dg);
            if (markers.size() != 2) continue;  // pre-spawn broadcasts carry only the host
            EXPECT_EQ(markers[0].agent_id, k_ego_agent_id);
            EXPECT_EQ(markers[0].marker.x_mm, 111);
            EXPECT_EQ(markers[0].marker.suit, SuitType::k_heavy);
            EXPECT_EQ(markers[1].agent_id, my_id);
            EXPECT_EQ(markers[1].marker.x_mm, -333);
            EXPECT_EQ(markers[1].marker.dir_y_milli, -1000);
            markers_seen = true;
        }
    }
    EXPECT_TRUE(markers_seen) << "no spawn-markers datagram with both entries arrived";
}

// The host broadcasts the scoreboard on its slow cadence: after enough ticks
// a k_stats datagram arrives carrying a row per known agent (from the
// underlying GameServer's stats), which the client scoreboard renders.
TEST(GameHostTest, BroadcastsStats) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    // Latch a peer so broadcasts actually go out.
    link.client().send(encodeHello());

    bool stats_seen = false;
    for (int t = 0; t < 260 && !stats_seen; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (messageType(dg) != MessageType::k_stats) continue;
            std::vector<ScoreEntryData> const scores = decodeStats(dg);
            EXPECT_FALSE(scores.empty()) << "stats broadcast carried no rows";
            stats_seen = true;
        }
    }
    EXPECT_TRUE(stats_seen) << "host never broadcast a k_stats datagram";
}

// The session clamp the joiner needs (snapshots omit it): the host announces
// its world's constraint via k_session_info -- an unclamped session broadcasts
// "free heading", a y0-clamped one broadcasts the plane. Reaches the joiner at
// join (Hello) and on the slow re-broadcast.
TEST(GameHostTest, AnnouncesTheSessionClampToJoiners) {
    GameMap const map = makeFlatMap();
    auto const spawn = [](SuitType, double x, double y) { return makeAgent(x, y, 0); };

    auto announced_unclamped = [&](MovementConstraint session) -> bool {
        WorldState initial;
        initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        initial.constraint = session;
        LoopbackLink link;
        GameHost host(map, initial, &link.server(), spawn, 256, 5);
        link.client().send(encodeHello());
        for (int t = 0; t < 20; ++t) {
            link.advance();
            host.poll();
            host.tick();
            for (std::vector<std::byte> const& dg : link.client().receive()) {
                if (messageType(dg) == MessageType::k_session_info) {
                    return !decodeSessionInfo(dg).clamped();
                }
            }
        }
        ADD_FAILURE() << "host never announced the session clamp";
        return false;
    };

    EXPECT_TRUE(announced_unclamped(freeHeading())) << "unclamped session announced as clamped";
    EXPECT_FALSE(announced_unclamped(clampedTo(Slice{}))) << "clamped session announced as free";
}

// The joiner's own hits confirm across the wire: a pure client has no per-hit
// damage events, so the host sends it a k_hit_confirm whenever ITS shot damages
// another agent. A round owned by the (future) joiner id overlaps the host ego;
// once the joiner has spawned (claiming that id, WITHOUT a tick that would run
// the round off first), the tick that lands the hit queues a k_hit_confirm to
// the peer -- targeting the ego, and owner grace spares the joiner's own body.
TEST(GameHostTest, ConfirmsAJoinerHitToThePeer) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    PlayerState ego = makeAgent(0.0, 0.0, k_ego_agent_id);
    ego.shield = 0;
    ego.armor = 100;  // survives the hit, so it stays on the field to be hit
    initial.agents = {ego};
    ProjectileState round;  // owned by the first server-assigned id (the joiner)
    round.owner = 1;
    round.kind = ProjectileKind::k_chaingun_round;
    round.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    round.prev_position = round.position;
    initial.projectiles = {round};

    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    // Spawn the joiner via poll() alone (no tick), so the seeded round is still
    // aloft when the first tick runs it into the ego.
    link.client().send(encodeHello());
    link.advance();
    host.poll();
    link.client().send(encodeSpawnRequest(SpawnRequestData{SuitType::k_light, 0, 0}));
    link.advance();
    host.poll();
    ASSERT_TRUE(host.clientId().has_value());
    ASSERT_EQ(*host.clientId(), 1u);
    (void)link.client().receive();  // drain the welcomes

    bool hit_confirm_seen = false;
    for (int t = 0; t < 10 && !hit_confirm_seen; ++t) {
        host.tick();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (messageType(dg) != MessageType::k_hit_confirm) continue;
            EXPECT_EQ(decodeHitConfirm(dg), k_ego_agent_id);  // the target the joiner hit
            hit_confirm_seen = true;
        }
    }
    EXPECT_TRUE(hit_confirm_seen) << "the host never confirmed the joiner's hit to the peer";
}

// Anyone can send UDP to the host's port: a garbage datagram must be dropped,
// not unwind the host's thread (messageType/decode throw on malformed input).
TEST(GameHostTest, MalformedDatagramIsIgnored) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](SuitType, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    link.client().send({std::byte{0xFF}});               // unknown type byte
    link.client().send({});                              // empty datagram
    link.client().send({static_cast<std::byte>(0x02)});  // truncated welcome-typed
    link.advance();
    EXPECT_NO_THROW({
        host.poll();
        host.tick();
    });
}

// End-to-end proof: the GameHost's integrated reliable event channel delivers
// EVERY fire/explosion/despawn event produced by the sim to a bare
// ReliableEventReceiver across a lossy link. The ground truth is accumulated
// directly from host.events() each tick; the receiver must match it exactly.
TEST(GameHostTest, GameHostEmitsReliableEventsUnderLoss) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id),
                      makeAgent(6000.0, 5000.0, 100)};  // a bot to shoot at
    LinkConditions cond;
    cond.latency_ticks = 3;
    cond.jitter_ticks = 2;
    cond.drop_probability = 0.25;
    cond.seed = 0xCAFEBABE;
    LoopbackLink link(cond);
    GameHost host(
        map, initial, &link.server(),
        [](SuitType suit, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.suit_type = suit;
            return p;
        },
        256, 5);

    ReliableEventReceiver receiver;
    std::vector<NetGameEvent> ground_truth;
    std::vector<NetGameEvent> delivered;

    // Handshake + spawn the client so the host starts pushing events. Retry
    // Hello on the lossy link until the handshake completes.
    std::uint64_t my_id = k_unspawned_agent_id;
    bool spawn_sent = false;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        if (t % 10 == 0 && !spawn_sent) link.client().send(encodeHello());
        link.advance();
        host.poll();
        host.tick();
        // Events pushed once the client connected must be in the ground truth.
        if (host.clientId()) {
            auto net = toNetEvents(host.events());
            ground_truth.insert(ground_truth.end(), net.begin(), net.end());
        }
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id && !spawn_sent) {
                link.client().send(encodeSpawnRequest(SpawnRequestData{SuitType::k_light, 0, 0}));
                spawn_sent = true;
            } else if (id != k_unspawned_agent_id) {
                my_id = id;
            }
        }
    }
    ASSERT_NE(my_id, k_unspawned_agent_id);

    constexpr int k_ticks = 600;
    std::int64_t const base_ns = toNanos(host.state().tick);

    for (int t = 1; t <= k_ticks; ++t) {
        link.advance();

        // Feed client-bound datagrams: snapshot/delta (ignore), k_events (ingest),
        // everything else (ignore).
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (dg.empty()) continue;
            MessageType const mt = messageType(dg);
            if (mt == MessageType::k_events) {
                std::vector<std::byte> const payload(dg.begin() + 1, dg.end());
                auto batch = decodeEvents(payload);
                auto newly = receiver.ingest(batch);
                delivered.insert(delivered.end(), newly.begin(), newly.end());
                // Ack back through the lossy link.
                std::vector<std::byte> ack_payload = encodeEventAck(receiver.ackSeq());
                std::vector<std::byte> ack_dg;
                ack_dg.reserve(ack_payload.size() + 1);
                ack_dg.push_back(static_cast<std::byte>(MessageType::k_event_ack));
                ack_dg.insert(ack_dg.end(), ack_payload.begin(), ack_payload.end());
                link.client().send(std::move(ack_dg));
            }
            // Other message types (snapshots, roster, stats, etc.) -- ignored.
        }

        // Drive the sim: the host ego fires, the bot wanders.
        PlayerInputState ego_in = egoInput(t);
        ego_in.timestamp = tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_test_tick_ns);
        link.client().send(encodeInputs({ego_in}));

        host.poll();
        host.setLocalInput(egoInput(t));
        host.tick();

        // Accumulate ground truth from the authoritative events this tick.
        auto net = toNetEvents(host.events());
        ground_truth.insert(ground_truth.end(), net.begin(), net.end());
    }

    // Drain phase: keep ticking (no new game events produced because inputs
    // are idle) until every event is acked, capped at 300 extra ticks.
    for (int drain = 0; drain < 300 && delivered.size() < ground_truth.size(); ++drain) {
        link.advance();
        for (std::vector<std::byte> const& dg : link.client().receive()) {
            if (dg.empty()) continue;
            if (messageType(dg) == MessageType::k_events) {
                std::vector<std::byte> const payload(dg.begin() + 1, dg.end());
                auto batch = decodeEvents(payload);
                auto newly = receiver.ingest(batch);
                delivered.insert(delivered.end(), newly.begin(), newly.end());
                std::vector<std::byte> ack_payload = encodeEventAck(receiver.ackSeq());
                std::vector<std::byte> ack_dg;
                ack_dg.reserve(ack_payload.size() + 1);
                ack_dg.push_back(static_cast<std::byte>(MessageType::k_event_ack));
                ack_dg.insert(ack_dg.end(), ack_payload.begin(), ack_payload.end());
                link.client().send(std::move(ack_dg));
            }
        }
        host.poll();
        host.tick();
        // Drain ticks may still produce events (projectiles in flight despawn).
        auto drain_net = toNetEvents(host.events());
        ground_truth.insert(ground_truth.end(), drain_net.begin(), drain_net.end());
    }

    // The firing pattern must produce events -- verify setup.
    ASSERT_GT(ground_truth.size(), 0U) << "no events produced (test setup broken)";

    // ALL events must be delivered exactly once and in seq order.
    ASSERT_EQ(delivered.size(), ground_truth.size()) << "not all events delivered under 25% loss";

    // Verify event-by-event match against ground truth (same kind, owner, tick).
    for (std::size_t i = 0; i < ground_truth.size(); ++i) {
        EXPECT_EQ(delivered[i].kind, ground_truth[i].kind) << "kind mismatch at index " << i;
        EXPECT_EQ(delivered[i].owner, ground_truth[i].owner) << "owner mismatch at index " << i;
        EXPECT_EQ(toNanos(delivered[i].tick), toNanos(ground_truth[i].tick))
            << "tick mismatch at index " << i;
        EXPECT_EQ(delivered[i].projectile_id, ground_truth[i].projectile_id)
            << "projectile_id mismatch at index " << i;
    }
}

}  // namespace
}  // namespace fpsz
