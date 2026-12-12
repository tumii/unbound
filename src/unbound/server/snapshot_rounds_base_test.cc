/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The host's rounds base (GameHost::k_full_snapshot_period, "Rounds base") seen from joiners over a
// LoopbackLink: which full snapshots name one, which tick they name, and that every snapshot still
// decodes as the host's world as the joiner's viewer sees it.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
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
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr int k_period = 5;

std::unique_ptr<GameHost> makeHost(GameMap const& map, WorldState const& initial,
                                   LoopbackLink& link) {
    return std::make_unique<GameHost>(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, k_period);
}

/// \brief `count` free balls on a grid 50 m over the flat map, owned by a non-agent, so full
///   snapshots carry projectile records.
std::vector<ProjectileState> ballCloud(std::size_t count) {
    std::vector<ProjectileState> out;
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

WorldState worldWithRounds(std::size_t balls) {
    WorldState w;
    w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    w.projectiles = ballCloud(balls);
    return w;
}

using HostHistory = std::map<std::int64_t, WorldState>;

/// \brief One complete snapshot tick as a joiner decoded it, with its parts' header.
struct Arrival {
    SnapshotPartHeader header;
    ReceivedSnapshot decoded;
    [[nodiscard]] std::int64_t tickNs() const { return header.tick_ns; }
    [[nodiscard]] bool full() const {
        return (decoded.sections & SnapshotSections::k_full) == SnapshotSections::k_full;
    }
};

/// \brief Whether `a`'s world equals viewedBy(host state at its tick, `viewer`), both serialized
///   without k_per_viewer in the sections it carried.
bool decodesAsViewedBy(ReceivedSnapshot const& got, HostHistory const& history,
                       std::optional<std::uint64_t> viewer) {
    auto const it = history.find(toNanos(got.world.tick));
    if (it == history.end()) return false;
    SnapshotSections const plain =
        (got.sections & SnapshotSections::k_full) | (got.sections & SnapshotSections::k_loadouts);
    return serializeWorldState(got.world, plain) ==
           serializeWorldState(viewedBy(it->second, viewer), plain);
}

/// \brief A joiner that decodes every snapshot tick it receives whole through its own intake,
///   acks the ones `should_ack` picks, and keeps what it saw for the rounds base checks.
struct Joiner {
    Channel* link = nullptr;
    std::function<bool(Arrival const&)> should_ack = [](Arrival const&) { return true; };
    SnapshotIntake intake;
    /// The kind (true = full) of every tick decoded since the session began.
    std::map<std::int64_t, bool> full_by_tick;
    /// The newest full tick this joiner acked since the session began.
    std::optional<std::int64_t> newest_acked_full;

    void ack(std::int64_t tick, bool full) {
        link->send(encodeSnapshotAck(tick));
        if (full && (!newest_acked_full || tick > *newest_acked_full)) newest_acked_full = tick;
    }

    /// \brief Forgets the session's kinds and acks (a new Hello or changeMap).
    void newSession() {
        full_by_tick.clear();
        newest_acked_full.reset();
    }
};

/// \brief Every snapshot tick completed by the datagrams waiting for `joiner`, decoded; each one
///   `should_ack` picks is acked right after.
std::vector<Arrival> receive(Joiner& joiner) {
    std::vector<Arrival> out;
    for (auto const& [from, dg] : joiner.link->receive()) {
        if (messageType(dg) == MessageType::k_welcome)
            joiner.intake.setMapGeneration(decodeWelcomeMapGeneration(dg));
        if (messageType(dg) != MessageType::k_snapshot_part) continue;
        joiner.intake.add(dg);
        SnapshotPartHeader header = decodeSnapshotPartHeader(dg);
        std::optional<ReceivedSnapshot> got = joiner.intake.takeNewest(header.tick_ns - 1);
        if (!got || !got->complete || toNanos(got->world.tick) != header.tick_ns) continue;
        (void)joiner.intake.rememberComplete();
        header.index = 0;
        Arrival a{header, std::move(*got)};
        joiner.full_by_tick[a.tickNs()] = a.full();
        out.push_back(std::move(a));
    }
    return out;
}

/// \brief Hello, then a spawn request, until a spawned Welcome. Returns the agent id, or
///   k_unspawned_agent_id on timeout.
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

/// \brief What a run saw: every arrival, each with the joiner's state just before it.
struct Seen {
    Arrival arrival;
    /// The kind the joiner was sent its base tick as; empty without a base.
    std::optional<bool> base_full;
    /// The joiner's newest acked full of this session before this arrival.
    std::optional<std::int64_t> acked_full_before;
};

/// \brief Ticks the host `ticks` times, recording its state in `history`; the joiner receives
///   and acks after each tick. Returns every arrival.
std::vector<Seen> run(GameHost& host, LoopbackLink& link, Joiner& joiner, HostHistory& history,
                      int ticks) {
    std::vector<Seen> out;
    for (int t = 0; t < ticks; ++t) {
        link.advance();
        host.poll();
        host.tick();
        history[toNanos(host.state().tick)] = host.state();
        std::optional<std::int64_t> const acked_before = joiner.newest_acked_full;
        for (Arrival& a : receive(joiner)) {
            Seen s{a, std::nullopt, acked_before};
            if (a.header.base_tick_ns) {
                auto const it = joiner.full_by_tick.find(*a.header.base_tick_ns);
                if (it != joiner.full_by_tick.end()) s.base_full = it->second;
            }
            if (joiner.should_ack(a)) joiner.ack(a.tickNs(), a.full());
            out.push_back(std::move(s));
        }
    }
    return out;
}

/// \brief A host with `balls` rounds and one joined joiner whose session's kinds and acks start
///   empty.
struct Fixture {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> host;
    Joiner joiner;
    std::uint64_t id = k_unspawned_agent_id;
    HostHistory history;

    explicit Fixture(std::size_t balls = 20) {
        host = makeHost(map, worldWithRounds(balls), link);
        joiner.link = &link.client();
        id = join(*host, link, *joiner.link);
    }
};

constexpr int k_ticks_per_full = k_period * GameHost::k_full_snapshot_period;

TEST(SnapshotRoundsBaseTest, AckingEverythingEveryFullOnALeanBaseNamesTheNewestAckedFull) {
    Fixture f;
    ASSERT_NE(f.id, k_unspawned_agent_id);
    std::vector<Seen> const seen = run(*f.host, f.link, f.joiner, f.history, 10 * k_ticks_per_full);
    int fulls = 0;
    int named = 0;
    for (Seen const& s : seen) {
        Arrival const& a = s.arrival;
        SCOPED_TRACE(a.tickNs());
        EXPECT_TRUE(decodesAsViewedBy(a.decoded, f.history, f.id));
        if (!a.full()) continue;
        if (++fulls < 2) continue;
        ASSERT_TRUE(s.base_full.has_value()) << "every snapshot after the first is a delta";
        if (*s.base_full) continue;
        ASSERT_TRUE(a.header.rounds_base_tick_ns.has_value());
        ++named;
        EXPECT_EQ(a.header.rounds_base_tick_ns, s.acked_full_before);
        EXPECT_LT(*a.header.rounds_base_tick_ns, *a.header.base_tick_ns);
    }
    EXPECT_GE(fulls, 8);
    EXPECT_GE(named, 6) << "fulls on a lean base are the rule when every tick is acked";
}

TEST(SnapshotRoundsBaseTest, NoLeanAndNoFullOnAFullBaseNamesARoundsBase) {
    Fixture f;
    ASSERT_NE(f.id, k_unspawned_agent_id);
    // Acking only fulls makes every full's base a full.
    f.joiner.should_ack = [](Arrival const& a) { return a.full(); };
    std::vector<Seen> const seen = run(*f.host, f.link, f.joiner, f.history, 8 * k_ticks_per_full);
    int full_on_full = 0;
    for (Seen const& s : seen) {
        SCOPED_TRACE(s.arrival.tickNs());
        EXPECT_FALSE(s.arrival.header.rounds_base_tick_ns.has_value());
        EXPECT_TRUE(decodesAsViewedBy(s.arrival.decoded, f.history, f.id));
        if (s.arrival.full() && s.base_full == true) ++full_on_full;
    }
    EXPECT_GE(full_on_full, 4);
}

TEST(SnapshotRoundsBaseTest, AJoinerAckingOnlyLeansNeverGetsARoundsBase) {
    Fixture f;
    ASSERT_NE(f.id, k_unspawned_agent_id);
    f.joiner.should_ack = [](Arrival const& a) { return !a.full(); };
    std::vector<Seen> const seen = run(*f.host, f.link, f.joiner, f.history, 8 * k_ticks_per_full);
    int full_on_lean = 0;
    for (Seen const& s : seen) {
        SCOPED_TRACE(s.arrival.tickNs());
        EXPECT_FALSE(s.arrival.header.rounds_base_tick_ns.has_value());
        EXPECT_TRUE(decodesAsViewedBy(s.arrival.decoded, f.history, f.id));
        if (s.arrival.full() && s.base_full == false) ++full_on_lean;
    }
    EXPECT_GE(full_on_lean, 4) << "setup: fulls on a lean base were sent";
}

TEST(SnapshotRoundsBaseTest, AnOlderFullAckedAfterALeanIsTheNextFullsRoundsBase) {
    Fixture f;
    ASSERT_NE(f.id, k_unspawned_agent_id);
    f.joiner.should_ack = [](Arrival const&) { return false; };
    std::optional<std::int64_t> full_tick;
    std::optional<std::int64_t> lean_tick;
    for (int t = 0; t < 4 * k_ticks_per_full && !lean_tick; ++t) {
        for (Seen const& s : run(*f.host, f.link, f.joiner, f.history, 1)) {
            if (s.arrival.full()) {
                full_tick = s.arrival.tickNs();
            } else if (full_tick && !lean_tick) {
                lean_tick = s.arrival.tickNs();
            }
        }
    }
    ASSERT_TRUE(full_tick && lean_tick);
    f.joiner.ack(*lean_tick, false);
    f.joiner.ack(*full_tick, true);  // older, after the lean
    std::optional<Seen> next_full;
    for (int t = 0; t < 2 * k_ticks_per_full && !next_full; ++t) {
        for (Seen const& s : run(*f.host, f.link, f.joiner, f.history, 1)) {
            if (s.arrival.full() && !next_full) next_full = s;
        }
    }
    ASSERT_TRUE(next_full.has_value());
    EXPECT_EQ(next_full->arrival.header.base_tick_ns, lean_tick);
    EXPECT_EQ(next_full->arrival.header.rounds_base_tick_ns, full_tick);
    EXPECT_TRUE(decodesAsViewedBy(next_full->arrival.decoded, f.history, f.id));
}

/// \brief Checks a run's fulls after a session start: none names a rounds base before the
///   joiner acked a full of the new session; each later one on a lean base names the newest.
void expectRoundsBasesOfTheNewSession(std::vector<Seen> const& seen, HostHistory const& history,
                                      std::uint64_t id) {
    int named = 0;
    for (Seen const& s : seen) {
        Arrival const& a = s.arrival;
        SCOPED_TRACE(a.tickNs());
        EXPECT_TRUE(decodesAsViewedBy(a.decoded, history, id));
        if (!s.acked_full_before) {
            EXPECT_FALSE(a.header.rounds_base_tick_ns.has_value())
                << "a rounds base before a full of the new session was acked";
        } else if (a.full() && s.base_full == false) {
            EXPECT_EQ(a.header.rounds_base_tick_ns, s.acked_full_before);
            ++named;
        }
    }
    EXPECT_GE(named, 2) << "rounds bases resumed in the new session";
}

TEST(SnapshotRoundsBaseTest, AfterChangeMapNoFullNamesARoundsBaseUntilANewFullIsAcked) {
    Fixture f;
    ASSERT_NE(f.id, k_unspawned_agent_id);
    (void)run(*f.host, f.link, f.joiner, f.history, 4 * k_ticks_per_full);
    ASSERT_TRUE(f.joiner.newest_acked_full.has_value()) << "setup: fulls were acked";

    f.host->changeMap("testbed", makeFlatMap(), worldWithRounds(20));
    f.history.clear();
    f.joiner.newSession();
    expectRoundsBasesOfTheNewSession(
        run(*f.host, f.link, f.joiner, f.history, 6 * k_ticks_per_full), f.history, f.id);
}

TEST(SnapshotRoundsBaseTest, AfterANewHelloNoFullNamesARoundsBaseUntilANewFullIsAcked) {
    Fixture f;
    ASSERT_NE(f.id, k_unspawned_agent_id);
    (void)run(*f.host, f.link, f.joiner, f.history, 4 * k_ticks_per_full);
    ASSERT_TRUE(f.joiner.newest_acked_full.has_value()) << "setup: fulls were acked";

    f.joiner.link->send(encodeHello());
    f.joiner.newSession();
    expectRoundsBasesOfTheNewSession(
        run(*f.host, f.link, f.joiner, f.history, 6 * k_ticks_per_full), f.history, f.id);
}

TEST(SnapshotRoundsBaseTest, AnAckedFullOlderThanTheLast64CadenceTicksIsNeverNamed) {
    Fixture f;
    ASSERT_NE(f.id, k_unspawned_agent_id);
    // Ack only the first full, then only leans.
    f.joiner.should_ack = [&f](Arrival const& a) {
        return !a.full() || !f.joiner.newest_acked_full.has_value();
    };
    std::vector<Seen> const seen = run(*f.host, f.link, f.joiner, f.history, 80 * k_period);
    std::optional<std::size_t> f_index;
    int named_inside = 0;
    int fulls_outside = 0;
    for (std::size_t i = 0; i < seen.size(); ++i) {
        Arrival const& a = seen[i].arrival;
        SCOPED_TRACE(a.tickNs());
        EXPECT_TRUE(decodesAsViewedBy(a.decoded, f.history, f.id));
        if (!f_index) {
            if (a.full()) f_index = i;
            continue;
        }
        if (!a.full()) continue;
        std::size_t const age = i - *f_index;  // cadence ticks since F (one arrival each)
        if (age <= 60) {
            if (a.header.rounds_base_tick_ns) ++named_inside;
        } else if (age >= 65) {
            ++fulls_outside;
            EXPECT_FALSE(a.header.rounds_base_tick_ns.has_value()) << "age " << age;
        }
    }
    ASSERT_TRUE(f_index.has_value());
    EXPECT_GE(named_inside, 1) << "setup: F was named while it was recent";
    EXPECT_GE(fulls_outside, 2) << "setup: the run went past 64 cadence ticks";
}

// The size fallback (as SnapshotSizeFallbackTest): every full goes out lean for size, so no
// snapshot names a rounds base, and the deltas keep decoding.
TEST(SnapshotRoundsBaseTest, AFullResentLeanForSizeNamesNoRoundsBase) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const host = makeHost(map, worldWithRounds(10'000), link);
    Joiner joiner{&link.client()};
    joiner.link->send(encodeHello());
    HostHistory history;
    std::vector<Seen> const seen = run(*host, link, joiner, history, 3 * k_ticks_per_full);
    ASSERT_GT(host->state().projectiles.size(), 5'000U) << "setup: the balls are gone";
    EXPECT_GE(host->snapshotsSentLeanForSize(), 2U);
    int deltas = 0;
    for (Seen const& s : seen) {
        SCOPED_TRACE(s.arrival.tickNs());
        EXPECT_FALSE(s.arrival.header.rounds_base_tick_ns.has_value());
        if (s.arrival.header.base_tick_ns) ++deltas;
        EXPECT_EQ(s.arrival.decoded.world.agents.size(),
                  history.at(s.arrival.tickNs()).agents.size());
    }
    EXPECT_GE(deltas, 8);
}

// --- Smoke ----------------------------------------------------------------------------------

/// \brief A spawn of `loadout` grounded at `x_mm` with full magazines.
PlayerState spawnFor(Loadout const& loadout, double x_mm) {
    PlayerState p = makeAgent(x_mm, 0.0, k_ego_agent_id, loadout.suit);
    p.live.body.grounded = true;
    p.spawn.loadout.weapons = loadout.weapons;
    p.spawn.arm_weapon = armWeapon(loadout);
    p.live.arm.item = armItemForWeapon(p.spawn.arm_weapon);
    p.live.arm.items_ready = armCapacity(loadout.suit, p.live.arm.item);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        p.live.slots.magazine_rounds[s] = magazineRounds(loadout.weapons[s]);
    }
    return p;
}

/// \brief The first slot of `loadout` that fires projectiles.
std::optional<std::uint8_t> projectileSlot(Loadout const& loadout) {
    for (std::size_t s = 1; s < k_inventory_slot_count; ++s) {
        weapon::WeaponType const w = loadout.weapons[s];
        if (w != weapon::WeaponType::k_none && weapon::describe(w).firing.pellets > 0 &&
            weapon::projectile(w) != weapon::ProjectileType::k_none) {
            return static_cast<std::uint8_t>(s);
        }
    }
    return std::nullopt;
}

// End to end: the host's own agent keeps firing rounds while one joiner on a 60-80 ms, jittery,
// 1 % lossy link acks every snapshot it remembers for 6 s. Fulls name rounds bases, every applied
// snapshot is the host's world as the joiner's viewer sees it, and the joiner never stalls.
TEST(SnapshotRoundsBaseSmokeTest, AJoinerOnALossyLinkFollowsAFiringHostThroughRoundsBases) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    std::optional<std::uint8_t> const gun = projectileSlot(loadout);
    ASSERT_TRUE(gun.has_value());
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {spawnFor(loadout, 0.0)};
    LinkConditions conditions;
    conditions.latency_ticks = 3;
    conditions.jitter_ticks = 1;
    conditions.drop_probability = 0.01;
    LoopbackLink link(conditions);
    std::unique_ptr<GameHost> const owned = makeHost(map, initial, link);
    GameHost& host = *owned;
    Channel& channel = link.client();
    std::uint64_t const id = join(host, link, channel);
    ASSERT_NE(id, k_unspawned_agent_id);

    constexpr int k_ticks = 600;  // 6 s of host time
    constexpr int k_first_second = 100;
    constexpr int k_stall_window = 20;  // 200 ms
    TestSnapshotReceiver receiver;
    ReliableStream stream;  // acks the host's reliable traffic, as a real joiner does
    HostHistory history;
    int checked = 0;
    std::map<std::int64_t, SnapshotPartHeader> headers;
    std::vector<int> applied_at;
    int named = 0;
    std::size_t most_rounds = 0;
    for (int t = 0; t < k_ticks; ++t) {
        PlayerInputState in;
        in.controls.tick = tickFromNanos(toNanos(host.state().tick) + k_test_tick_ns);
        in.controls.aim_target = Vec3Point<ExactLength>{20'000 * mm, 0 * mm, 8000 * mm};
        if (t % 40 == 5) in.intents.select_slot = *gun;
        in.controls.fire_held = t % 40 > 10;
        in.intents.fire_pressed = t % 6 == 0;
        host.setLocalInput(in);
        link.advance();
        host.poll();
        host.tick();
        history[toNanos(host.state().tick)] = host.state();
        most_rounds = std::max(most_rounds, host.state().projectiles.size());
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : channel.receive()) stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte>& out : stream.drainOutgoing(t)) channel.send(std::move(out));
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_snapshot_part) {
                SnapshotPartHeader const h = decodeSnapshotPartHeader(dg);
                headers[h.tick_ns] = h;
            }
            std::optional<ReceivedSnapshot> const got = receiver.receive(dg);
            for (std::int64_t const tick : receiver.takeAcks()) {
                channel.send(encodeSnapshotAck(tick));
            }
            if (!got) continue;
            std::int64_t const tick_ns = toNanos(got->world.tick);
            SCOPED_TRACE(tick_ns);
            if (history.contains(tick_ns)) {  // ticks before the run are not recorded
                EXPECT_TRUE(decodesAsViewedBy(*got, history, id));
                ++checked;
            }
            if (headers.at(tick_ns).rounds_base_tick_ns) ++named;
            applied_at.push_back(t);
        }
    }

    EXPECT_GE(checked, 50);
    EXPECT_GT(most_rounds, 0U) << "setup: the host never had a round in flight";
    EXPECT_GE(named, 1) << "no full named a rounds base";
    for (int window = k_first_second; window + k_stall_window <= k_ticks;
         window += k_stall_window) {
        bool any = false;
        for (int const at : applied_at) any = any || (at >= window && at < window + k_stall_window);
        EXPECT_TRUE(any) << "no snapshot applied in ticks [" << window << ", "
                         << window + k_stall_window << ")";
    }
}

}  // namespace
}  // namespace unbound
