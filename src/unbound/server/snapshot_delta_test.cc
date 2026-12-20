/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The host's snapshot delta rule (GameHost::k_full_snapshot_period) seen from joiners over a
// LoopbackLink, each receiving the snapshot parts through its own SnapshotIntake.
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/net/snapshot_intake.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr int k_period = 5;
/// Agents enough that their records alone pass 255 snapshot parts.
constexpr std::size_t k_lean_overflow_agents = 8'000;

/// \brief A host on `link`'s server end sending snapshots every k_period ticks.
std::unique_ptr<GameHost> makeDeltaHost(GameMap const& map, WorldState const& initial,
                                        LoopbackLink& link) {
    return std::make_unique<GameHost>(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, k_period);
}

WorldState oneAgentWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

/// \brief One complete snapshot tick as a joiner saw it, decoded through its own intake.
struct Arrival {
    bool delta = false;         ///< its parts name a base tick
    std::int64_t base_ns = -1;  ///< the named base tick of a delta
    std::optional<ReceivedSnapshot> decoded;
    bool matches_host = false;  ///< the decoded world's signature equals the host's right now
    [[nodiscard]] std::int64_t tickNs() const { return toNanos(decoded->world.tick); }
    [[nodiscard]] bool full() const {
        return (decoded->sections & SnapshotSections::k_full) == SnapshotSections::k_full;
    }
};

/// \brief A joiner over one client endpoint: decodes every snapshot tick it receives whole and
///   remembers it as a baseline; acks only what the test tells it to.
struct Joiner {
    Channel* link = nullptr;
    SnapshotIntake intake;

    void accept(Arrival const& a) const { link->send(encodeSnapshotAck(a.tickNs())); }
};

/// \brief Every snapshot tick completed by the datagrams waiting for `joiner`, decoded and
///   compared with the host now.
std::vector<Arrival> receiveSnapshots(Joiner& joiner, GameHost const& host) {
    std::vector<Arrival> out;
    for (auto const& [from, dg] : joiner.link->receive()) {
        if (messageType(dg) == MessageType::k_welcome)
            joiner.intake.setMapGeneration(decodeWelcomeMapGeneration(dg));
        if (messageType(dg) != MessageType::k_snapshot_part) continue;
        joiner.intake.add(dg);
        SnapshotPartHeader const header = decodeSnapshotPartHeader(dg);
        std::optional<ReceivedSnapshot> got = joiner.intake.takeNewest(header.tick_ns - 1);
        if (!got || !got->complete || toNanos(got->world.tick) != header.tick_ns) continue;
        (void)joiner.intake.rememberComplete();
        Arrival a;
        a.delta = header.base_tick_ns.has_value();
        a.base_ns = header.base_tick_ns.value_or(-1);
        a.decoded = std::move(got);
        a.matches_host = worldSignature(a.decoded->world) == worldSignature(host.state());
        out.push_back(std::move(a));
    }
    return out;
}

/// \brief Hello, then a spawn request after an unspawned Welcome, until a spawned Welcome; the
///   pending one is resent every 10 ticks so a lossy link cannot stall it. Returns the agent id,
///   or k_unspawned_agent_id on timeout.
std::uint64_t join(GameHost& host, LoopbackLink& link, Channel& client) {
    std::uint64_t id = k_unspawned_agent_id;
    bool welcomed = false;
    auto const spawn_request = [] {
        return encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0});
    };
    for (int t = 0; t < 400 && id == k_unspawned_agent_id; ++t) {
        if (t % 10 == 0) client.send(welcomed ? spawn_request() : encodeHello());
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const got = decodeWelcomeAgentId(dg);
            if (got != k_unspawned_agent_id) {
                id = got;
            } else if (!welcomed) {
                welcomed = true;
                client.send(spawn_request());
            }
        }
    }
    return id;
}

/// \brief Ticks the host once and returns what each joiner received.
std::vector<std::vector<Arrival>> step(GameHost& host, LoopbackLink& link,
                                       std::vector<Joiner*> const& joiners) {
    link.advance();
    host.poll();
    host.tick();
    std::vector<std::vector<Arrival>> out;
    for (Joiner* j : joiners) out.push_back(receiveSnapshots(*j, host));
    return out;
}

/// \brief Ticks until `joiner` receives a decodable snapshot `pick` accepts, at most `max` ticks.
template <typename Pick>
std::optional<Arrival> stepUntil(GameHost& host, LoopbackLink& link, Joiner& joiner, int max,
                                 Pick pick) {
    for (int t = 0; t < max; ++t) {
        std::vector<std::vector<Arrival>> const got = step(host, link, {&joiner});
        for (Arrival const& a : got[0]) {
            if (a.decoded && pick(a)) return a;
        }
    }
    return std::nullopt;
}

std::optional<Arrival> nextSnapshot(GameHost& host, LoopbackLink& link, Joiner& joiner) {
    return stepUntil(host, link, joiner, 4 * k_period, [](Arrival const&) { return true; });
}

TEST(SnapshotDeltaTest, AckingEachRebuiltSnapshotKeepsEveryLaterOneADeltaOnThePrevious) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    ASSERT_NE(join(host, link, *joiner.link), k_unspawned_agent_id);

    std::optional<Arrival> previous = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(previous.has_value());
    joiner.accept(*previous);
    bool saw_full = false;
    bool saw_lean = false;
    for (int n = 0; n < 8; ++n) {
        std::optional<Arrival> const next = nextSnapshot(host, link, joiner);
        ASSERT_TRUE(next.has_value()) << "snapshot " << n << " never decoded";
        EXPECT_TRUE(next->delta) << "snapshot " << n;
        EXPECT_EQ(next->base_ns, previous->tickNs()) << "snapshot " << n;
        EXPECT_TRUE(next->matches_host) << "snapshot " << n;
        if (next->full()) {
            saw_full = true;
        } else if (n + 1 < 8) {
            saw_lean = true;  // a lean snapshot the next round checks as the delta base
        }
        joiner.accept(*next);
        previous = next;
    }
    EXPECT_TRUE(saw_full);
    EXPECT_TRUE(saw_lean);
}

TEST(SnapshotDeltaTest, AckForATickNeverSentIsIgnored) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    ASSERT_NE(join(host, link, *joiner.link), k_unspawned_agent_id);

    // No counted ack: a bogus one (a non-cadence tick) leaves every snapshot raw.
    std::optional<Arrival> const first = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(first.has_value());
    joiner.link->send(encodeSnapshotAck(first->tickNs() + k_test_tick_ns));
    for (int n = 0; n < 3; ++n) {
        std::optional<Arrival> const next = nextSnapshot(host, link, joiner);
        ASSERT_TRUE(next.has_value());
        EXPECT_FALSE(next->delta) << "an ack for an unsent tick started deltas";
    }

    // A counted ack, then a newer bogus one: deltas keep naming the counted tick.
    std::optional<Arrival> const base = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(base.has_value());
    joiner.accept(*base);
    joiner.link->send(encodeSnapshotAck(base->tickNs() + k_test_tick_ns));
    for (int n = 0; n < 3; ++n) {
        std::optional<Arrival> const next = nextSnapshot(host, link, joiner);
        ASSERT_TRUE(next.has_value());
        EXPECT_TRUE(next->delta);
        EXPECT_EQ(next->base_ns, base->tickNs()) << "the bogus ack moved the base";
        EXPECT_TRUE(next->matches_host);
    }
}

TEST(SnapshotDeltaTest, AfterChangeMapTheNextSnapshotIsRawFullAndOldAcksAreIgnored) {
    GameMap const map = makeFlatMap();
    WorldState const initial = oneAgentWorld();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, initial, link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    ASSERT_NE(join(host, link, *joiner.link), k_unspawned_agent_id);

    std::optional<Arrival> const base = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(base.has_value());
    joiner.accept(*base);
    std::optional<Arrival> const delta = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(delta.has_value());
    ASSERT_TRUE(delta->delta) << "precondition: deltas flow before the map change";
    joiner.accept(*delta);
    std::int64_t const old_tick = delta->tickNs();

    host.changeMap("testbed", makeFlatMap(), initial);
    joiner.link->send(encodeSnapshotAck(old_tick));  // an ack from before the change
    std::optional<Arrival> const after = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(after.has_value()) << "no snapshot after the map change";
    EXPECT_FALSE(after->delta);
    EXPECT_EQ(after->decoded->sections & SnapshotSections::k_full, SnapshotSections::k_full);
    // Had the old (higher) tick been counted, this new-map ack would not be "newer" and no
    // delta would follow on it.
    ASSERT_LT(after->tickNs(), old_tick) << "precondition: the new map's clock restarted";
    joiner.accept(*after);
    std::optional<Arrival> const next = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(next.has_value());
    EXPECT_TRUE(next->delta) << "an ack from before changeMap was counted";
    EXPECT_EQ(next->base_ns, after->tickNs());
    EXPECT_TRUE(next->matches_host);
}

TEST(SnapshotDeltaTest, AJoinerWithoutABodyStillGetsSnapshots) {
    GameMap const map = makeFlatMap();
    WorldState const initial = oneAgentWorld();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, initial, link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};

    // Before its first spawn: Hello only, no spawn request.
    joiner.link->send(encodeHello());
    std::optional<Arrival> const before_spawn = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(before_spawn.has_value()) << "no snapshot before the first spawn";

    // After changeMap, its body is gone and it has not asked for a new one.
    ASSERT_NE(join(host, link, *joiner.link), k_unspawned_agent_id);
    host.changeMap("testbed", makeFlatMap(), initial);
    for (int n = 0; n < 3; ++n) {
        EXPECT_TRUE(nextSnapshot(host, link, joiner).has_value())
            << "snapshot " << n << " after changeMap missing";
    }
}

// After changeMap every joiner's first snapshot is full, and the later fulls are spread over the
// cadence ticks: at most ceil(joiners / k_full_snapshot_period) full snapshots on any one tick.
TEST(SnapshotDeltaTest, AfterChangeMapLaterFullSnapshotsAreSpreadOverTheCadenceTicks) {
    GameMap const map = makeFlatMap();
    WorldState const initial = oneAgentWorld();
    LoopbackLink link;
    constexpr std::size_t k_joiners = 6;
    std::vector<Channel*> channels = {&link.client()};
    while (channels.size() < k_joiners) channels.push_back(&link.addClient());
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, initial, link);
    GameHost& host = *owned;
    std::vector<Joiner> joiners;
    for (Channel* c : channels) joiners.push_back(Joiner{c});
    // All Hello on the same tick, then drain their join-time traffic.
    for (Joiner& j : joiners) j.link->send(encodeHello());
    for (int t = 0; t < 3 * k_period; ++t) (void)step(host, link, {});
    for (Joiner& j : joiners) (void)j.link->receive();

    host.changeMap("testbed", makeFlatMap(), initial);
    std::vector<Joiner*> all;
    for (Joiner& j : joiners) all.push_back(&j);
    std::map<std::int64_t, std::size_t> fulls_by_tick;
    std::map<std::int64_t, std::size_t> arrivals_by_tick;
    for (int t = 0; t < 8 * k_period * GameHost::k_full_snapshot_period; ++t) {
        std::vector<std::vector<Arrival>> const got = step(host, link, all);
        for (std::vector<Arrival> const& arrivals : got) {
            for (Arrival const& a : arrivals) {
                ++arrivals_by_tick[a.tickNs()];
                if (a.full()) ++fulls_by_tick[a.tickNs()];
            }
        }
    }
    ASSERT_GE(arrivals_by_tick.size(), 8U) << "too few cadence ticks decoded";
    std::size_t const spread =
        (k_joiners + GameHost::k_full_snapshot_period - 1) / GameHost::k_full_snapshot_period;
    auto const first = arrivals_by_tick.begin();
    EXPECT_EQ(first->second, k_joiners) << "a joiner missed the first snapshot on the new map";
    EXPECT_EQ(fulls_by_tick[first->first], k_joiners) << "a first snapshot on the new map was lean";
    for (auto it = std::next(first); it != arrivals_by_tick.end(); ++it) {
        EXPECT_LE(fulls_by_tick[it->first], spread) << "tick " << it->first;
    }
}

/// \brief `count` free balls on a grid 50 m over the flat map, owned by a non-agent.
std::vector<ProjectileState> ballCloud(std::size_t count) {
    std::vector<ProjectileState> out;
    out.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        ProjectileState p;
        p.spawn.owner = 99;
        p.spawn.id = (std::uint64_t{99} << 32) | i;
        auto const x = static_cast<std::int64_t>(i % 100) * 400 - 20'000;
        auto const y = static_cast<std::int64_t>(i / 100) * 400 - 20'000;
        p.live.position = Vec3Point<ExactLength>{x * mm, y * mm, 50'000 * mm};
        p.live.prev_position = p.live.position;
        p.spawn.origin = p.live.position;
        out.push_back(p);
    }
    return out;
}

// A full snapshot whose projectiles need more parts than a part header can count goes out lean
// instead of throwing out of tick(), and later snapshots are exact deltas on it.
TEST(SnapshotSizeFallbackTest, AFullSnapshotOverTheLimitGoesOutLeanAndDeltasFollow) {
    GameMap const map = makeFlatMap();
    WorldState initial = oneAgentWorld();
    initial.projectiles = ballCloud(10'000);
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, initial, link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    joiner.link->send(encodeHello());

    std::optional<Arrival> const first = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(first.has_value()) << "no snapshot arrived";
    ASSERT_GT(host.state().projectiles.size(), 5'000U) << "test setup: the balls are gone";
    EXPECT_FALSE(first->full()) << "an oversize full snapshot was not cut to lean";
    EXPECT_GE(host.snapshotsSentLeanForSize(), 1U);
    EXPECT_EQ(host.snapshotsSkippedForSize(), 0U);
    EXPECT_EQ(first->decoded->world.agents.size(), host.state().agents.size());

    joiner.accept(*first);
    std::optional<Arrival> const next = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(next.has_value());
    EXPECT_TRUE(next->delta);
    EXPECT_EQ(next->base_ns, first->tickNs());
    EXPECT_EQ(next->decoded->world.agents.size(), host.state().agents.size());
}

/// \brief The ego agent plus `count` more agents 2 m apart on a grid on the flat map.
std::vector<PlayerState> agentCrowd(std::size_t count) {
    std::vector<PlayerState> out = oneAgentWorld().agents;
    out.reserve(count + 1);
    for (std::size_t i = 0; i < count; ++i) {
        auto const x = static_cast<double>(i % 100) * 2000.0 - 100'000.0;
        auto const z = static_cast<double>(i / 100) * 2000.0 + 10'000.0;
        out.push_back(makeAgent(x, z, k_ego_agent_id + 1 + i));
    }
    return out;
}

// A snapshot whose lean records (agents) alone need more parts than a part header can count is not
// sent at all: no part reaches the joiner, tick() does not throw, and each skip is counted.
TEST(SnapshotSizeFallbackTest, ALeanSnapshotOverTheLimitIsSkipped) {
    GameMap const map = makeFlatMap();
    WorldState initial = oneAgentWorld();
    initial.agents = agentCrowd(k_lean_overflow_agents);
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, initial, link);
    GameHost& host = *owned;
    Channel& client = link.client();
    client.send(encodeHello());

    int parts = 0;
    for (int t = 0; t < 2 * k_period; ++t) {
        link.advance();
        host.poll();
        ASSERT_NO_THROW(host.tick());
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) == MessageType::k_snapshot_part) ++parts;
        }
    }
    ASSERT_GT(host.state().agents.size(), k_lean_overflow_agents)
        << "test setup: the agents are gone";
    EXPECT_EQ(parts, 0);
    EXPECT_GE(host.snapshotsSkippedForSize(), 2U);
    EXPECT_EQ(host.snapshotsSentLeanForSize(), 0U);
}

/// \brief The map generations of the k_snapshot_part datagrams `client` receives over `ticks`
///   host ticks.
std::vector<std::uint32_t> partGenerations(GameHost& host, LoopbackLink& link, Channel& client,
                                           int ticks) {
    std::vector<std::uint32_t> out;
    for (int t = 0; t < ticks; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) == MessageType::k_snapshot_part)
                out.push_back(decodeSnapshotPartHeader(dg).map_generation);
        }
    }
    return out;
}

TEST(SnapshotPartGenerationTest, PartsCarryTheHostsMapGenerationBeforeAndAfterChangeMap) {
    GameMap const map = makeFlatMap();
    WorldState const initial = oneAgentWorld();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, initial, link);
    GameHost& host = *owned;
    ASSERT_NE(join(host, link, link.client()), k_unspawned_agent_id);

    for (int change = 0; change < 3; ++change) {
        SCOPED_TRACE(change);
        if (change > 0) host.changeMap("testbed", makeFlatMap(), initial);
        std::vector<std::uint32_t> const got =
            partGenerations(host, link, link.client(), 4 * k_period);
        ASSERT_FALSE(got.empty());
        for (std::uint32_t const g : got) EXPECT_EQ(g, host.mapGeneration());
    }
}

// Smoke: an old-map part held back across changeMap and delivered after the new Welcome is
// ignored, and the receiver applies the new map's snapshots. The held-back part is a whole
// snapshot with no base, so only its map generation keeps it from decoding after the Welcome.
TEST(SnapshotPartGenerationSmokeTest, AnOldMapPartAfterTheNewWelcomeIsNeverApplied) {
    GameMap const map = makeFlatMap();
    WorldState const initial = oneAgentWorld();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, initial, link);
    GameHost& host = *owned;
    Channel& client = link.client();
    ASSERT_NE(join(host, link, client), k_unspawned_agent_id);
    TestSnapshotReceiver receiver;

    std::optional<std::vector<std::byte>> held_back;
    for (int t = 0; t < 40; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) == MessageType::k_snapshot_part) {
                // The newest single-part snapshot without a base stays back; every other part
                // goes in.
                SnapshotPartHeader const header = decodeSnapshotPartHeader(dg);
                if (header.base_tick_ns.has_value() || header.count != 1) {
                    (void)receiver.receive(dg);
                    continue;
                }
                if (held_back) (void)receiver.receive(*held_back);
                held_back = dg;
            } else {
                (void)receiver.receive(dg);
            }
        }
        // No acks: the host keeps sending whole snapshots without a base.
        (void)receiver.takeAcks();
    }
    ASSERT_TRUE(held_back.has_value()) << "precondition: a full old-map part was sent";
    std::int64_t const old_tick = decodeSnapshotPartHeader(*held_back).tick_ns;

    host.changeMap("testbed", makeFlatMap(), initial);
    bool welcomed = false;
    bool old_delivered = false;
    std::vector<std::int64_t> applied;
    for (int t = 0; t < 4 * k_period; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            std::optional<ReceivedSnapshot> const got = receiver.receive(dg);
            if (got) applied.push_back(toNanos(got->world.tick));
            if (messageType(dg) == MessageType::k_welcome && !old_delivered) {
                welcomed = true;
                old_delivered = true;
                std::optional<ReceivedSnapshot> const old = receiver.receive(*held_back);
                EXPECT_FALSE(old.has_value()) << "the old-map part was applied";
            }
        }
        for (std::int64_t const tick : receiver.takeAcks()) client.send(encodeSnapshotAck(tick));
    }
    ASSERT_TRUE(welcomed) << "no Welcome after changeMap";
    ASSERT_FALSE(applied.empty()) << "the new map's snapshots were never applied";
    for (std::int64_t const tick : applied) {
        EXPECT_NE(tick, old_tick);
        EXPECT_LT(tick, old_tick) << "precondition: the new map's clock restarted";
    }
}

TEST(SnapshotDeltaTest, TwoJoinersEachGetDeltasOnTheirOwnAckedTick) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    Channel& second = link.addClient();
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner a{&link.client()};
    Joiner b{&second};
    ASSERT_NE(join(host, link, *a.link), k_unspawned_agent_id);
    ASSERT_NE(join(host, link, *b.link), k_unspawned_agent_id);

    std::optional<Arrival> const a_base = nextSnapshot(host, link, a);
    ASSERT_TRUE(a_base.has_value());
    a.accept(*a_base);
    (void)b.link->receive();
    std::optional<Arrival> const b_base = nextSnapshot(host, link, b);
    ASSERT_TRUE(b_base.has_value());
    b.accept(*b_base);
    ASSERT_NE(a_base->tickNs(), b_base->tickNs());
    (void)a.link->receive();

    int a_deltas = 0;
    int b_deltas = 0;
    for (int t = 0; t < 6 * k_period; ++t) {
        std::vector<std::vector<Arrival>> const got = step(host, link, {&a, &b});
        for (Arrival const& x : got[0]) {
            if (!x.delta) continue;
            ++a_deltas;
            EXPECT_EQ(x.base_ns, a_base->tickNs());
            EXPECT_TRUE(x.matches_host);
        }
        for (Arrival const& x : got[1]) {
            if (!x.delta) continue;
            ++b_deltas;
            EXPECT_EQ(x.base_ns, b_base->tickNs());
            EXPECT_TRUE(x.matches_host);
        }
    }
    EXPECT_GT(a_deltas, 0);
    EXPECT_GT(b_deltas, 0);
}

TEST(SnapshotDeltaTest, AckOlderThanTheLast64CadenceTicksGivesARawSnapshot) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    ASSERT_NE(join(host, link, *joiner.link), k_unspawned_agent_id);

    std::optional<Arrival> const old = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(old.has_value());
    for (int t = 0; t < 66 * k_period; ++t) (void)step(host, link, {&joiner});
    joiner.link->send(encodeSnapshotAck(old->tickNs()));
    for (int n = 0; n < 2; ++n) {
        std::optional<Arrival> const next = nextSnapshot(host, link, joiner);
        ASSERT_TRUE(next.has_value());
        EXPECT_FALSE(next->delta) << "a delta on a base the host no longer holds";
    }
}

// --- Per-viewer snapshots (k_full_snapshot_period, "Per viewer") ------------------------------

/// \brief The host's state after each tick, by tick.
using HostHistory = std::map<std::int64_t, WorldState>;

/// \brief Moves, jets and aims every tick; never fires, so no projectile depends on the cadence.
PlayerInputState aimingInput(int t) {
    PlayerInputState in = egoInput(t);
    in.controls.fire_held = false;
    return in;
}

/// \brief Every joiner and the host's ego send aimingInput(t) stamped with the host's next
///   tick; then one host tick, recorded in
///   `history`, and what each joiner received.
std::vector<std::vector<Arrival>> stepAiming(GameHost& host, LoopbackLink& link,
                                             std::vector<Joiner*> const& joiners,
                                             HostHistory& history, int t) {
    PlayerInputState input = aimingInput(t);
    input.controls.tick = tickFromNanos(toNanos(host.state().tick) + k_test_tick_ns);
    for (Joiner* j : joiners) j->link->send(encodeInputs({input.controls}));
    host.setLocalInput(input);
    std::vector<std::vector<Arrival>> got = step(host, link, joiners);
    history[toNanos(host.state().tick)] = host.state();
    return got;
}

/// \brief Whether `a`'s world equals viewedBy(host state at its tick, `viewer`), both serialized
///   without k_per_viewer (every agent field) in the sections it carried.
bool decodesAsViewedBy(Arrival const& a, HostHistory const& history,
                       std::optional<std::uint64_t> viewer) {
    if (!a.decoded) return false;
    auto const it = history.find(a.tickNs());
    if (it == history.end()) return false;
    SnapshotSections const plain = (a.decoded->sections & SnapshotSections::k_full) |
                                   (a.decoded->sections & SnapshotSections::k_loadouts);
    return serializeWorldState(a.decoded->world, plain) ==
           serializeWorldState(viewedBy(it->second, viewer), plain);
}

/// \brief Whether two optional points are both empty or both hold the same point.
bool samePoint(std::optional<Vec3Point<ExactLength>> const& a,
               std::optional<Vec3Point<ExactLength>> const& b) {
    if (a.has_value() != b.has_value()) return false;
    return !a || (a->x == b->x && a->y == b->y && a->z == b->z);
}

PlayerState const* agentById(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

/// \brief The id of the one agent of `w` that is not the host's ego, if any.
std::optional<std::uint64_t> nonEgoAgent(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id != k_ego_agent_id) return a.spawn.agent_id;
    }
    return std::nullopt;
}

/// \brief `agent` carries the public fill: prev_position at position, drains 0, no aim target.
void expectPublicFill(PlayerState const& agent) {
    EXPECT_TRUE(samePoint(agent.live.body.prev_position, agent.live.body.position))
        << "agent " << agent.spawn.agent_id;
    EXPECT_EQ(agent.live.body.ski_lock_drain_millis, 0) << "agent " << agent.spawn.agent_id;
    EXPECT_EQ(agent.live.body.jet_drain_millis, 0) << "agent " << agent.spawn.agent_id;
    EXPECT_FALSE(agent.live.look.aim_target.has_value()) << "agent " << agent.spawn.agent_id;
}

/// \brief The first decodable snapshot within `max` aiming ticks, advancing `t`.
std::optional<Arrival> firstAiming(GameHost& host, LoopbackLink& link, Joiner& joiner,
                                   HostHistory& history, int& t, int max) {
    for (int n = 0; n < max; ++n, ++t) {
        std::vector<std::vector<Arrival>> const got = stepAiming(host, link, {&joiner}, history, t);
        for (Arrival const& a : got[0]) {
            if (a.decoded) {
                ++t;
                return a;
            }
        }
    }
    return std::nullopt;
}

TEST(SnapshotPerViewerTest, AJoinerSeesItsOwnAgentInOwnerFormAndEveryOtherInPublicForm) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    std::uint64_t const id = join(host, link, *joiner.link);
    ASSERT_NE(id, k_unspawned_agent_id);

    HostHistory history;
    int checked = 0;
    int deltas = 0;
    bool owner_fields_exercised = false;
    bool other_aimed = false;
    for (int t = 0; t < 12 * k_period; ++t) {
        std::vector<std::vector<Arrival>> const got = stepAiming(host, link, {&joiner}, history, t);
        for (Arrival const& a : got[0]) {
            ASSERT_TRUE(a.decoded.has_value());
            ++checked;
            if (a.delta) ++deltas;
            EXPECT_TRUE(hasSection(a.decoded->sections, SnapshotSections::k_per_viewer));
            EXPECT_EQ(a.decoded->owner, std::optional<std::uint64_t>(id));
            EXPECT_TRUE(decodesAsViewedBy(a, history, id)) << "tick " << a.tickNs();
            WorldState const& truth = history.at(a.tickNs());
            for (PlayerState const& agent : a.decoded->world.agents) {
                PlayerState const* real = agentById(truth, agent.spawn.agent_id);
                ASSERT_NE(real, nullptr);
                if (agent.spawn.agent_id == id) {
                    EXPECT_TRUE(
                        samePoint(agent.live.body.prev_position, real->live.body.prev_position));
                    EXPECT_EQ(agent.live.body.ski_lock_drain_millis,
                              real->live.body.ski_lock_drain_millis);
                    EXPECT_EQ(agent.live.body.jet_drain_millis, real->live.body.jet_drain_millis);
                    EXPECT_TRUE(samePoint(agent.live.look.aim_target, real->live.look.aim_target));
                    owner_fields_exercised =
                        owner_fields_exercised ||
                        (!samePoint(agent.live.body.prev_position, agent.live.body.position) &&
                         agent.live.look.aim_target.has_value());
                } else {
                    expectPublicFill(agent);
                    other_aimed = other_aimed || real->live.look.aim_target.has_value();
                }
            }
            joiner.accept(a);
        }
    }
    EXPECT_GT(checked, 0);
    EXPECT_GT(deltas, 0);
    EXPECT_TRUE(owner_fields_exercised) << "precondition: the joiner's agent moved and aimed";
    EXPECT_TRUE(other_aimed) << "precondition: the other agent had an aim target to hide";
}

TEST(SnapshotPerViewerTest, TwoJoinersEachSeeThemselvesInOwnerFormAndTheOtherInPublicForm) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    Channel& second = link.addClient();
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner a{&link.client()};
    Joiner b{&second};
    std::uint64_t const a_id = join(host, link, *a.link);
    ASSERT_NE(a_id, k_unspawned_agent_id);
    std::uint64_t const b_id = join(host, link, *b.link);
    ASSERT_NE(b_id, k_unspawned_agent_id);
    ASSERT_NE(a_id, b_id);
    (void)a.link->receive();

    HostHistory history;
    int seen[2] = {0, 0};
    for (int t = 0; t < 12 * k_period; ++t) {
        std::vector<std::vector<Arrival>> const got = stepAiming(host, link, {&a, &b}, history, t);
        for (int side = 0; side < 2; ++side) {
            std::uint64_t const self = side == 0 ? a_id : b_id;
            std::uint64_t const other = side == 0 ? b_id : a_id;
            for (Arrival const& x : got[side]) {
                ASSERT_TRUE(x.decoded.has_value());
                ++seen[side];
                EXPECT_EQ(x.decoded->owner, std::optional<std::uint64_t>(self));
                EXPECT_TRUE(decodesAsViewedBy(x, history, self)) << "joiner " << self;
                PlayerState const* seen_other = agentById(x.decoded->world, other);
                ASSERT_NE(seen_other, nullptr);
                expectPublicFill(*seen_other);
                PlayerState const* seen_self = agentById(x.decoded->world, self);
                ASSERT_NE(seen_self, nullptr);
                EXPECT_TRUE(seen_self->live.look.aim_target.has_value());
                EXPECT_TRUE(
                    samePoint(seen_self->live.look.aim_target,
                              agentById(history.at(x.tickNs()), self)->live.look.aim_target));
                (side == 0 ? a : b).accept(x);
            }
        }
    }
    EXPECT_GT(seen[0], 0);
    EXPECT_GT(seen[1], 0);
}

TEST(SnapshotPerViewerTest, AJoinerWithoutAnAgentSeesEveryAgentPublicThenItsOwnOnceSpawned) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    joiner.link->send(encodeHello());

    HostHistory history;
    int bodiless = 0;
    int t = 0;
    for (; t < 6 * k_period; ++t) {
        std::vector<std::vector<Arrival>> const got = stepAiming(host, link, {&joiner}, history, t);
        for (Arrival const& a : got[0]) {
            ASSERT_TRUE(a.decoded.has_value());
            ++bodiless;
            EXPECT_FALSE(a.decoded->owner.has_value());
            EXPECT_TRUE(decodesAsViewedBy(a, history, std::nullopt));
            for (PlayerState const& agent : a.decoded->world.agents) expectPublicFill(agent);
            joiner.accept(a);
        }
    }
    ASSERT_GT(bodiless, 0) << "no snapshot before the first spawn";
    ASSERT_FALSE(nonEgoAgent(host.state()).has_value()) << "precondition: no spawn request yet";

    std::optional<std::uint64_t> id;
    int owned_arrivals = 0;
    int owned_deltas = 0;
    for (int n = 0; n < 300 && owned_deltas < 4; ++t, ++n) {
        if (!id && n % 10 == 0) {
            joiner.link->send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
        }
        std::vector<std::vector<Arrival>> const got = stepAiming(host, link, {&joiner}, history, t);
        for (Arrival const& a : got[0]) {
            ASSERT_TRUE(a.decoded.has_value()) << "a snapshot after the spawn failed to decode";
            if (!id) id = nonEgoAgent(history.at(a.tickNs()));
            if (a.decoded->owner.has_value()) {
                ASSERT_TRUE(id.has_value());
                ++owned_arrivals;
                if (a.delta) ++owned_deltas;
                EXPECT_EQ(a.decoded->owner, id);
                EXPECT_TRUE(decodesAsViewedBy(a, history, id)) << "tick " << a.tickNs();
            } else {
                EXPECT_EQ(owned_arrivals, 0) << "owner form lost again after the spawn";
                EXPECT_TRUE(decodesAsViewedBy(a, history, std::nullopt));
            }
            joiner.accept(a);
        }
    }
    ASSERT_TRUE(id.has_value()) << "the spawn request never spawned an agent";
    EXPECT_GE(owned_deltas, 4) << "too few owner-form deltas after the spawn";
}

TEST(SnapshotPerViewerTest, DeathAndRespawnBetweenTwoAckedSnapshotsKeepDeltasExact) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    std::uint64_t const id = join(host, link, *joiner.link);
    ASSERT_NE(id, k_unspawned_agent_id);

    HostHistory history;
    int t = 0;
    std::optional<Arrival> const base = firstAiming(host, link, joiner, history, t, 4 * k_period);
    ASSERT_TRUE(base.has_value());
    ASSERT_EQ(base->decoded->owner, std::optional<std::uint64_t>(id));
    joiner.accept(*base);

    // A same-mode reset clears the joiner's last spawn request and keeps its body, so the death
    // below is refused (k_no_spot) and the agent leaves the world.
    host.resetTeamsForNewMode();
    ASSERT_NE(agentById(host.state(), id), nullptr) << "test setup: the reset keeps the body";

    // Death, through the reliable suicide request; no further ack until after the respawn.
    ReliableStream stream{ReliableStreamConfig{}};
    stream.send(encodeSuicideRequest());
    bool died = false;
    int dead_arrivals = 0;
    for (int n = 0; n < 60 && dead_arrivals < 2; ++t, ++n) {
        for (std::vector<std::byte>& dg : stream.drainOutgoing(t)) joiner.link->send(std::move(dg));
        std::vector<std::vector<Arrival>> const got = stepAiming(host, link, {&joiner}, history, t);
        died = died || std::ranges::any_of(host.events().deaths,
                                           [&](DeathEvent const& d) { return d.victim == id; });
        for (Arrival const& a : got[0]) {
            ASSERT_TRUE(a.decoded.has_value()) << "a snapshot failed to decode around the death";
            bool const present = agentById(history.at(a.tickNs()), id) != nullptr;
            EXPECT_EQ(a.decoded->owner, present ? std::optional<std::uint64_t>(id) : std::nullopt);
            EXPECT_TRUE(decodesAsViewedBy(a, history, id)) << "tick " << a.tickNs();
            if (!present) ++dead_arrivals;
        }
    }
    ASSERT_TRUE(died) << "precondition: the joiner's agent never died";
    ASSERT_GE(dead_arrivals, 1) << "precondition: the joiner's agent never left the world";

    // Respawn, still on the base acked before the death.
    std::optional<std::uint64_t> respawned;
    std::optional<Arrival> second_base;
    for (int n = 0; n < 200 && !second_base; ++t, ++n) {
        if (!respawned && n % 10 == 0) {
            joiner.link->send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
        }
        std::vector<std::vector<Arrival>> const got = stepAiming(host, link, {&joiner}, history, t);
        for (Arrival const& a : got[0]) {
            ASSERT_TRUE(a.decoded.has_value()) << "a snapshot failed to decode around the respawn";
            if (!respawned) respawned = nonEgoAgent(history.at(a.tickNs()));
            EXPECT_EQ(a.decoded->owner, respawned);
            EXPECT_TRUE(decodesAsViewedBy(a, history, respawned)) << "tick " << a.tickNs();
            if (!second_base && respawned && a.delta && a.base_ns == base->tickNs()) {
                second_base = a;
            }
        }
    }
    ASSERT_TRUE(second_base.has_value())
        << "no owner-form delta on the pre-death base after the respawn";
    joiner.accept(*second_base);

    std::optional<Arrival> const next = firstAiming(host, link, joiner, history, t, 4 * k_period);
    ASSERT_TRUE(next.has_value());
    EXPECT_TRUE(next->delta);
    EXPECT_EQ(next->base_ns, second_base->tickNs());
    EXPECT_EQ(next->decoded->owner, respawned);
    EXPECT_TRUE(decodesAsViewedBy(*next, history, respawned));
}

TEST(SnapshotPerViewerTest, EightCadenceSnapshotsAfterOneAckAreAllExactDeltasLeanAndFullAlike) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    std::uint64_t const id = join(host, link, *joiner.link);
    ASSERT_NE(id, k_unspawned_agent_id);

    HostHistory history;
    int t = 0;
    std::optional<Arrival> const base = firstAiming(host, link, joiner, history, t, 4 * k_period);
    ASSERT_TRUE(base.has_value());
    joiner.accept(*base);

    int received = 0;
    bool saw_full = false;
    bool saw_lean = false;
    for (int n = 0; n < 20 * k_period && received < 8; ++t, ++n) {
        std::vector<std::vector<Arrival>> const got = stepAiming(host, link, {&joiner}, history, t);
        for (Arrival const& a : got[0]) {
            if (received >= 8) break;
            ++received;
            ASSERT_TRUE(a.decoded.has_value()) << "snapshot " << received;
            EXPECT_TRUE(a.delta) << "snapshot " << received;
            EXPECT_EQ(a.base_ns, base->tickNs()) << "snapshot " << received;
            EXPECT_EQ(a.decoded->owner, std::optional<std::uint64_t>(id));
            EXPECT_TRUE(decodesAsViewedBy(a, history, id)) << "snapshot " << received;
            (a.full() ? saw_full : saw_lean) = true;
        }
    }
    EXPECT_EQ(received, 8);
    EXPECT_TRUE(saw_full);
    EXPECT_TRUE(saw_lean);
}

// End to end: a moving, aiming joiner over a lossy link decodes, applies, remembers and acks like
// the joining client; snapshots keep arriving, deltas carry most of the stream, and what it
// applies last is the host's world as that client's viewer sees it.
TEST(SnapshotPerViewerSmokeTest, LossyLinkAppliesTheHostWorldAsItsViewerSeesIt) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents.push_back(makeAgent(0.0, 5000.0, k_ego_agent_id));
    for (std::uint64_t i = 0; i < 6; ++i) {
        initial.agents.push_back(
            makeAgent(-6000.0 + 1500.0 * static_cast<double>(i), 5000.0, 100 + i));
    }
    LinkConditions conditions;
    conditions.drop_probability = 0.05;
    LoopbackLink link(conditions);
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, initial, link);
    GameHost& host = *owned;
    Channel& channel = link.client();
    std::uint64_t const my_id = join(host, link, channel);
    ASSERT_NE(my_id, k_unspawned_agent_id);
    ASSERT_EQ(host.state().agents.size(), 8U);

    GameClient client(map, my_id, host.state(), 64);
    TestSnapshotReceiver receiver;
    HostHistory history;
    std::optional<ReceivedSnapshot> last;
    std::vector<int> applied_at;
    int applied = 0;
    int applied_deltas = 0;
    bool applied_running_cooldown = false;
    for (int t = 0; t < 400; ++t) {
        PlayerInputState const input = egoInput(t);
        ASSERT_TRUE(input.controls.aim_target.has_value()) << "precondition: the client aims";
        PredictedTick const predicted = client.predict(input);
        channel.send(encodeInputs({predicted.controls}, predicted.actions));
        link.advance();
        host.poll();
        host.tick();
        history[toNanos(host.state().tick)] = host.state();
        for (auto const& [from, dg] : channel.receive()) {
            std::optional<ReceivedSnapshot> const got = receiver.receive(dg);
            if (!got) continue;
            bool const delta = decodeSnapshotPartHeader(dg).base_tick_ns.has_value();
            std::int64_t const tick_ns = toNanos(got->world.tick);
            if (last && tick_ns <= toNanos(last->world.tick)) continue;
            bool const full =
                (got->sections & SnapshotSections::k_full) == SnapshotSections::k_full;
            EXPECT_TRUE(hasSection(got->sections, SnapshotSections::k_per_viewer));
            EXPECT_TRUE(hasSection(got->sections, SnapshotSections::k_expiry_ticks));
            if (PlayerState const* mine = agentById(got->world, my_id)) {
                for (NanosecondI64 const c : mine->live.slots.cooldown_remaining) {
                    applied_running_cooldown = applied_running_cooldown || c > 0 * ns;
                }
            }
            client.applySnapshot(got->world, full, got->actions_received);
            for (std::int64_t const tick : receiver.takeAcks()) {
                channel.send(encodeSnapshotAck(tick));
            }
            last = got;
            applied_at.push_back(t);
            ++applied;
            if (delta) ++applied_deltas;
        }
    }

    ASSERT_TRUE(last.has_value());
    // At least one applied snapshot in every 20-tick window after the first second.
    for (int window = 100; window + 20 <= 400; window += 20) {
        bool any = false;
        for (int const at : applied_at) any = any || (at >= window && at < window + 20);
        EXPECT_TRUE(any) << "no snapshot applied in ticks [" << window << ", " << window + 20
                         << ")";
    }
    EXPECT_GE(2 * applied_deltas, applied) << applied_deltas << " deltas of " << applied;
    EXPECT_EQ(last->owner, std::optional<std::uint64_t>(my_id));
    EXPECT_TRUE(applied_running_cooldown)
        << "no applied snapshot had the client's agent with a running slot cooldown";
    Arrival final_arrival;
    final_arrival.decoded = last;
    EXPECT_TRUE(decodesAsViewedBy(final_arrival, history, my_id))
        << "the last applied world differs from viewedBy(host state at its tick, " << my_id << ")";
}

// End to end: three joiners that joined at different ticks (different full/lean phases) share
// one host pass; each acks every snapshot and every one decodes as its own viewer's world.
TEST(SnapshotPerViewerSmokeTest, ThreeJoinersAtDifferentPhasesEachDecodeTheirOwnViewerWorld) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id), makeAgent(2000.0, 5000.0, 100),
                      makeAgent(-2000.0, 5000.0, 101)};
    LoopbackLink link;
    Channel& second = link.addClient();
    Channel& third = link.addClient();
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, initial, link);
    GameHost& host = *owned;
    Joiner joiners[3] = {Joiner{&link.client()}, Joiner{&second}, Joiner{&third}};
    std::uint64_t ids[3] = {};
    for (int i = 0; i < 3; ++i) {
        ids[i] = join(host, link, *joiners[i].link);
        ASSERT_NE(ids[i], k_unspawned_agent_id) << "joiner " << i;
        for (int n = 0; n <= i; ++n) (void)step(host, link, {});  // shift the next join's phase
    }
    for (Joiner& j : joiners) (void)j.link->receive();

    HostHistory history;
    int received[3] = {};
    int deltas[3] = {};
    std::map<std::int64_t, std::map<int, bool>> full_by_tick;  // tick -> joiner -> full()
    for (int t = 0; t < 100; ++t) {
        std::vector<std::vector<Arrival>> const got =
            stepAiming(host, link, {&joiners[0], &joiners[1], &joiners[2]}, history, t);
        for (int i = 0; i < 3; ++i) {
            for (Arrival const& a : got[static_cast<std::size_t>(i)]) {
                ASSERT_TRUE(a.decoded.has_value()) << "joiner " << i << " at t " << t;
                ++received[i];
                if (a.delta) ++deltas[i];
                full_by_tick[a.tickNs()][i] = a.full();
                EXPECT_TRUE(decodesAsViewedBy(a, history, ids[i]))
                    << "joiner " << i << " tick " << a.tickNs();
                joiners[i].accept(a);
            }
        }
    }
    for (int i = 0; i < 3; ++i) {
        EXPECT_GT(received[i], 0) << "joiner " << i;
        EXPECT_GT(deltas[i], 0) << "joiner " << i;
    }
    // The joiners really are at different phases: at some tick one got a full snapshot and
    // another a lean one.
    bool mixed = false;
    for (auto const& [tick, by_joiner] : full_by_tick) {
        bool any_full = false;
        bool any_lean = false;
        for (auto const& [joiner, full] : by_joiner) (full ? any_full : any_lean) = true;
        if (any_full && any_lean) mixed = true;
    }
    EXPECT_TRUE(mixed) << "no tick where one joiner got a full snapshot and another a lean one";
}

}  // namespace
}  // namespace unbound
