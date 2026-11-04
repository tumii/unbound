// The host's snapshot delta rule (GameHost::k_full_snapshot_period) seen from joiners over a
// LoopbackLink, each decoding with the client's own SnapshotBaselines.
#include <cstddef>
#include <cstdint>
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
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr int k_period = 5;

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

/// \brief One snapshot datagram as a joiner saw it, decoded with its own baselines.
struct Arrival {
    bool delta = false;
    std::int64_t base_ns = -1;  ///< the named base tick of a delta
    std::optional<ReceivedSnapshot> decoded;
    bool matches_host = false;  ///< the decoded world's signature equals the host's right now
    [[nodiscard]] std::int64_t tickNs() const { return toNanos(decoded->world.tick); }
    [[nodiscard]] bool full() const {
        return (decoded->sections & SnapshotSections::k_full) == SnapshotSections::k_full;
    }
};

/// \brief A joiner over one client endpoint: decodes every snapshot it receives; remembers and
///   acks only what the test tells it to.
struct Joiner {
    Channel* link = nullptr;
    SnapshotBaselines baselines;

    void accept(Arrival const& a) {
        baselines.remember(*a.decoded);
        link->send(encodeSnapshotAck(a.tickNs()));
    }
};

/// \brief Every snapshot datagram waiting for `joiner`, decoded and compared with the host now.
std::vector<Arrival> receiveSnapshots(Joiner& joiner, GameHost const& host) {
    std::vector<Arrival> out;
    for (auto const& [from, dg] : joiner.link->receive()) {
        MessageType const type = messageType(dg);
        if (type != MessageType::k_snapshot && type != MessageType::k_delta_snapshot) continue;
        Arrival a;
        a.delta = type == MessageType::k_delta_snapshot;
        if (a.delta) a.base_ns = decodeDeltaSnapshotBaseTick(dg);
        a.decoded = joiner.baselines.decode(dg);
        a.matches_host = a.decoded.has_value() &&
                         worldSignature(a.decoded->world) == worldSignature(host.state());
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

TEST(SnapshotDeltaTest, AckedLeanSnapshotIsTheBaseOfTheNextDelta) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeDeltaHost(map, oneAgentWorld(), link);
    GameHost& host = *owned;
    Joiner joiner{&link.client()};
    ASSERT_NE(join(host, link, *joiner.link), k_unspawned_agent_id);

    std::optional<Arrival> const lean =
        stepUntil(host, link, joiner, 20 * k_period, [](Arrival const& a) { return !a.full(); });
    ASSERT_TRUE(lean.has_value()) << "no lean snapshot arrived";
    joiner.accept(*lean);

    std::optional<Arrival> const next = nextSnapshot(host, link, joiner);
    ASSERT_TRUE(next.has_value());
    EXPECT_TRUE(next->delta);
    EXPECT_EQ(next->base_ns, lean->tickNs());
    EXPECT_TRUE(next->matches_host) << "rebuilt world differs from the host's";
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
        (next->full() ? saw_full : saw_lean) = true;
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
    joiner.baselines.remember(*first->decoded);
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
    joiner.baselines.remember(*old->decoded);
    for (int t = 0; t < 66 * k_period; ++t) (void)step(host, link, {&joiner});
    joiner.link->send(encodeSnapshotAck(old->tickNs()));
    for (int n = 0; n < 2; ++n) {
        std::optional<Arrival> const next = nextSnapshot(host, link, joiner);
        ASSERT_TRUE(next.has_value());
        EXPECT_FALSE(next->delta) << "a delta on a base the host no longer holds";
    }
}

// End to end: a moving joiner over a lossy link decodes, applies, remembers and acks like the
// joining client; deltas carry most of the stream and the last applied world is the host's.
TEST(SnapshotDeltaSmokeTest, LossyLinkStreamsDeltasThatRebuildTheHostWorld) {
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
    SnapshotBaselines baselines;
    std::map<std::int64_t, std::vector<std::int64_t>> host_at;
    std::optional<std::int64_t> last_applied_ns;
    std::vector<std::int64_t> last_applied_sig;
    std::vector<int> applied_at;
    int applied_deltas = 0;
    for (int t = 0; t < 400; ++t) {
        PredictedTick const predicted = client.predict(egoInput(t));
        channel.send(encodeInputs({predicted.controls}));
        if (!predicted.actions.empty()) channel.send(encodeActions(predicted.actions));
        link.advance();
        host.poll();
        host.tick();
        host_at[toNanos(host.state().tick)] = worldSignature(host.state());
        for (auto const& [from, dg] : channel.receive()) {
            MessageType const type = messageType(dg);
            if (type != MessageType::k_snapshot && type != MessageType::k_delta_snapshot) continue;
            std::optional<ReceivedSnapshot> const got = baselines.decode(dg);
            if (!got) continue;
            std::int64_t const tick_ns = toNanos(got->world.tick);
            if (last_applied_ns && tick_ns <= *last_applied_ns) continue;
            bool const full =
                (got->sections & SnapshotSections::k_full) == SnapshotSections::k_full;
            client.applySnapshot(got->world, full, got->actions_received);
            baselines.remember(*got);
            channel.send(encodeSnapshotAck(tick_ns));
            last_applied_ns = tick_ns;
            last_applied_sig = worldSignature(got->world);
            applied_at.push_back(t);
            if (type == MessageType::k_delta_snapshot) ++applied_deltas;
        }
    }

    int const applied = static_cast<int>(applied_at.size());
    ASSERT_GT(applied, 0);
    // At least one applied snapshot in every 20-tick window after the first second.
    for (int window = 100; window + 20 <= 400; window += 20) {
        bool any = false;
        for (int const at : applied_at) any = any || (at >= window && at < window + 20);
        EXPECT_TRUE(any) << "no snapshot applied in ticks [" << window << ", " << window + 20
                         << ")";
    }
    EXPECT_GE(2 * applied_deltas, applied) << applied_deltas << " deltas of " << applied;
    ASSERT_TRUE(host_at.contains(*last_applied_ns));
    EXPECT_EQ(last_applied_sig, host_at[*last_applied_ns]);
}

}  // namespace
}  // namespace unbound
