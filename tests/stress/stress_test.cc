/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/host_tag.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/input_timing.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "tests/stress/stress_client.hpp"
#include "tests/stress/traffic_tally.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

constexpr int k_tick_ns = 10'000'000;
constexpr int k_snapshot_period = 5;

/// \brief The host's spawn factory: `makeSpawnStateOnSurface`'s state for `loadout` (its suit,
///   weapons, spawn slot and full magazines, as the real host spawns it), standing on the flat
///   map's ground where `makeAgent(x, y)` stands instead of at the flying-start height.
PlayerState groundSpawn(Loadout const& loadout, double x, double y) {
    PlayerState p = makeSpawnStateOnSurface(x, y, 0.0, loadout, 0 * ns);
    PlayerState const ground = makeAgent(x, y);
    p.live.body.position = ground.live.body.position;
    p.live.body.prev_position = ground.live.body.prev_position;
    return p;
}

struct TestHarness {
    std::optional<UdpChannel> host_link;
    std::unique_ptr<GameHost> host;
    std::uint16_t port = 0;

    bool init(suit::SuitType suit = suit::SuitType::k_light) {
        try {
            host_link.emplace(0);
        } catch (std::exception const&) {
            return false;
        }
        port = host_link->localPort();
        host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
        host_link->setHostTags(k_untagged_host_messages);

        GameMap const map = makeFlatMap();
        WorldState world;
        world.rules.slice = Slice{};
        world.rules.constraint = freeHeading();

        host = std::make_unique<GameHost>(map, std::move(world), &*host_link, groundSpawn, 256,
                                          k_snapshot_period);

        ModeRules rules;
        rules.team_count = 2;
        rules.friendly_fire = true;
        host->setModeRules(rules);
        host->setRespawnDelay(0.0);
        return true;
    }

    StressClientConfig clientConfig(suit::SuitType suit, int index = 0) {
        StressClientConfig cfg;
        cfg.map = std::make_shared<GameMap const>(makeFlatMap());
        cfg.host_address = "127.0.0.1";
        cfg.port = port;
        cfg.team_id = 1;
        cfg.suit = suit;
        cfg.input_seed = static_cast<std::uint32_t>(index * 1000);
        cfg.player_name = "test_" + std::to_string(index);
        cfg.client_index = index;
        cfg.duration_ticks = 10000;
        return cfg;
    }

    void tick() {
        host->poll();
        host->tick();
    }

    void tickFor(int n) {
        auto next = std::chrono::steady_clock::now();
        constexpr auto k_period = std::chrono::nanoseconds(k_tick_ns);
        for (int i = 0; i < n; ++i) {
            tick();
            next += k_period;
            std::this_thread::sleep_until(next);
        }
    }

    PlayerState const* findAgent(std::uint64_t id) const {
        for (PlayerState const& a : host->state().agents) {
            if (a.spawn.agent_id == id) return &a;
        }
        return nullptr;
    }
};

// --- Test 1: Fire mechanism ---
// Verify that a single stress client actually fires its weapon and projectiles
// appear in the world state.

TEST(StressClient, FireProducesProjectiles) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_light)) GTEST_SKIP() << "no loopback UDP";

    StressClient client(h.clientConfig(suit::SuitType::k_light));
    std::atomic<bool> stop{false};
    std::thread t([&] { client.run(stop); });

    // Let the client connect and spawn (~100 ticks = 1s).
    h.tickFor(100);

    ASSERT_EQ(h.host->state().agents.size(), 1u) << "client did not spawn";

    // Run long enough for multiple disc shots (cooldown ~67 ticks).
    int max_projectiles_seen = 0;
    int fire_events = 0;
    for (int i = 0; i < 400; ++i) {
        h.tick();
        auto const& state = h.host->state();
        auto const proj_count = static_cast<int>(state.projectiles.size());
        if (proj_count > max_projectiles_seen) max_projectiles_seen = proj_count;
        for (FireEvent const& f : h.host->events().fires) {
            if (!state.agents.empty() && f.owner == state.agents[0].spawn.agent_id) {
                ++fire_events;
            }
        }
        auto next = std::chrono::steady_clock::now() + std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next);
    }

    stop.store(true);
    t.join();

    std::printf("[fire_test] max_projectiles_seen=%d fire_events=%d client_events=%d\n",
                max_projectiles_seen, fire_events, client.metrics().events_received);

    EXPECT_GT(max_projectiles_seen, 0) << "no projectiles ever appeared in the world state";
    EXPECT_GT(fire_events, 1) << "expected multiple fire events over 400 ticks";
    EXPECT_GT(client.metrics().events_received, 0) << "client never received any events";
}

// --- Test 2: Energy cycling (jet → ski → jet) ---
// Verify that a single client jets until energy empties, skis to recharge
// past the point jetting is available again, then jets (and empties) again.
//
// The "refilled" milestone is deliberately the fresh-jet INITIATE threshold
// (physics_world.hpp's step(): `k_energy_drain_per_second * (k_jet_initiate_ms
// / 1000)`), not the literal energy cap. This client has no local prediction:
// it mirrors its energy from periodic snapshots and gates jet_held on that
// lagged mirror, sent as a tick-tagged, redundantly-resent batch (see
// GameServer::queueControls/tick()'s coast-on-the-last-matched-tick behavior,
// which is deliberate dead-reckoning for every OTHER held button). Once
// energy re-crosses the initiate threshold while a stale, already-queued
// jet_held=true from just before the ski transition is still coasting
// server-side, step()'s own documented gate legitimately re-fires a full
// k_jet_initiate_ms burn (physics_world.hpp's step() doc) -- exactly the
// same "held jet at a partially-recharged pool" case the initiate/continue
// split accepts by design, just reached here through redundant/coasted
// delivery instead of a human actually holding the button. That can repeat
// indefinitely well under the literal cap, so demanding the cap would flake
// on a legitimate outcome; demanding the initiate threshold does not, and
// still fails outright if ski recharge is broken (energy would never leave
// 0) or if the second drain never happens (jet→ski→jet broken).
TEST(StressClient, EnergyCyclesJetSkiJet) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_light)) GTEST_SKIP() << "no loopback UDP";

    StressClient client(h.clientConfig(suit::SuitType::k_light));
    std::atomic<bool> stop{false};
    std::thread t([&] { client.run(stop); });

    // Connect + spawn.
    h.tickFor(100);
    ASSERT_EQ(h.host->state().agents.size(), 1u) << "client did not spawn";

    // Track energy over time. Light suit: 1000 max, 1000 drain/s, 500 regen/s.
    // Expect: ~100 ticks to drain, then recharge past the fresh-jet threshold
    // well within 600 ticks, then empty again as jetting resumes.
    std::int32_t const jet_initiate_threshold =
        static_cast<std::int32_t>(k_energy_drain_per_second * (k_jet_initiate_ms / 1000.0));
    bool saw_empty = false;
    bool saw_refill_after_empty = false;
    bool saw_second_drain = false;

    auto next = std::chrono::steady_clock::now();
    constexpr auto k_period = std::chrono::nanoseconds(k_tick_ns);

    for (int i = 0; i < 600; ++i) {
        h.tick();
        auto const& state = h.host->state();
        if (!state.agents.empty()) {
            std::int32_t const e = state.agents[0].live.vitals.energy;
            if (e <= 0) saw_empty = true;
            if (saw_empty && e >= jet_initiate_threshold) saw_refill_after_empty = true;
            if (saw_refill_after_empty && e <= 0) saw_second_drain = true;
        }
        next += k_period;
        std::this_thread::sleep_until(next);
    }

    stop.store(true);
    t.join();

    std::printf("[energy_test] saw_empty=%d saw_refill=%d saw_second_drain=%d\n", saw_empty,
                saw_refill_after_empty, saw_second_drain);

    EXPECT_TRUE(saw_empty) << "energy never reached 0 — jetting not working";
    EXPECT_TRUE(saw_refill_after_empty)
        << "energy never recharged past the fresh-jet threshold after emptying — ski recharge "
           "not working";
    EXPECT_TRUE(saw_second_drain)
        << "energy did not empty a second time — jet→ski→jet cycle broken";
}

// --- Test 3: Circle movement ---
// Verify that an agent roughly maintains a circle of a given radius,
// not spiraling outward indefinitely.

class CircleMovementTest : public ::testing::TestWithParam<suit::SuitType> {};

TEST_P(CircleMovementTest, AgentStaysOnCircle) {
    suit::SuitType const suit = GetParam();
    TestHarness h;
    if (!h.init(suit)) GTEST_SKIP() << "no loopback UDP";

    StressClient client(h.clientConfig(suit));
    std::atomic<bool> stop{false};
    std::thread t([&] { client.run(stop); });

    // Connect + spawn.
    h.tickFor(100);
    ASSERT_EQ(h.host->state().agents.size(), 1u) << "client did not spawn";

    // Track radius from origin over 1000 ticks (10 seconds).
    // The agent should circle rather than spiral unboundedly.
    double max_radius_mm = 0.0;
    double sum_radius = 0.0;
    int radius_samples = 0;

    auto next = std::chrono::steady_clock::now();
    constexpr auto k_period = std::chrono::nanoseconds(k_tick_ns);

    for (int i = 0; i < 1000; ++i) {
        h.tick();
        auto const& state = h.host->state();
        if (!state.agents.empty()) {
            auto const& pos = state.agents[0].live.body.position;
            double const x = static_cast<double>(pos.x.numerical_value_in(mm));
            double const y = static_cast<double>(pos.y.numerical_value_in(mm));
            double const r = std::sqrt(x * x + y * y);
            if (r > max_radius_mm) max_radius_mm = r;
            sum_radius += r;
            ++radius_samples;
        }
        next += k_period;
        std::this_thread::sleep_until(next);
    }

    stop.store(true);
    t.join();

    double const avg_radius = radius_samples > 0 ? sum_radius / radius_samples : 0.0;
    std::printf("[circle_test] suit=%d avg_radius=%.0f mm  max_radius=%.0f mm\n",
                static_cast<int>(suit), avg_radius, max_radius_mm);

    // The spawn is at ~50-120m from origin. With circle-strafing the agent
    // should stay roughly bounded. Allow up to 300m max radius (cave map rim
    // is ~152m, but on flat map there's no wall to stop drift — we just
    // check it doesn't grow without bound).
    EXPECT_LT(max_radius_mm, 300'000.0) << "agent spiraled beyond 300m — circle movement is broken";
    // The average radius should be > 0 (agent actually moved from origin).
    EXPECT_GT(avg_radius, 10'000.0) << "agent barely moved from spawn";
}

INSTANTIATE_TEST_SUITE_P(AllSuits, CircleMovementTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

// --- Original 8-client integration test ---

TEST(StressTest, EightClientsConnectPlayAndRespawn) {
    constexpr int k_num_clients = 8;
    constexpr int k_duration_ticks = 500;

    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP: " << e.what();
    }
    std::uint16_t const port = host_link->localPort();
    host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
    host_link->setHostTags(k_untagged_host_messages);

    GameMap const map = makeFlatMap();
    WorldState world;
    world.rules.slice = Slice{};
    world.rules.constraint = freeHeading();

    GameHost host(map, std::move(world), &*host_link, groundSpawn, 256, k_snapshot_period);

    ModeRules rules;
    rules.team_count = 2;
    rules.friendly_fire = true;
    host.setModeRules(rules);
    host.setRespawnDelay(0.0);

    std::atomic<bool> stop{false};
    std::vector<StressClient> clients;
    clients.reserve(k_num_clients);
    for (int i = 0; i < k_num_clients; ++i) {
        StressClientConfig cfg;
        cfg.map = std::make_shared<GameMap const>(makeFlatMap());
        cfg.host_address = "127.0.0.1";
        cfg.port = port;
        cfg.team_id = static_cast<std::uint8_t>((i % 2) + 1);
        cfg.suit = suit::SuitType::k_medium;
        cfg.input_seed = static_cast<std::uint32_t>(i * 1000);
        cfg.player_name = "stress_" + std::to_string(i);
        cfg.client_index = i;
        cfg.duration_ticks = k_duration_ticks;
        clients.emplace_back(std::move(cfg));
    }

    std::vector<std::thread> threads;
    threads.reserve(k_num_clients);
    for (int i = 0; i < k_num_clients; ++i) {
        threads.emplace_back([&clients, i, &stop] { clients[i].run(stop); });
    }

    auto const start = std::chrono::steady_clock::now();
    auto next_tick = start;
    constexpr auto k_tick_period = std::chrono::nanoseconds(k_tick_ns);
    double total_tick_ms = 0.0;
    int tick_count = 0;

    for (int t = 0; t < k_duration_ticks + 200; ++t) {
        auto const t0 = std::chrono::steady_clock::now();
        host.poll();
        host.tick();
        auto const t1 = std::chrono::steady_clock::now();
        double const ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        total_tick_ms += ms;
        ++tick_count;

        next_tick += k_tick_period;
        std::this_thread::sleep_until(next_tick);
    }

    stop.store(true);
    for (auto& t : threads) t.join();

    double const avg_tick_ms = total_tick_ms / tick_count;
    std::printf("[stress_test] avg tick: %.2f ms\n", avg_tick_ms);

    int connected = 0;
    int total_snapshots = 0;
    int total_deaths = 0;
    for (int i = 0; i < k_num_clients; ++i) {
        auto const& m = clients[i].metrics();
        std::printf("[stress_test] client %d: ticks=%d snaps=%d deaths=%d connect=%.0f ms\n", i,
                    m.ticks_played, m.snapshots_received, m.deaths, m.connect_time_ms);
        if (m.ticks_played > 0) ++connected;
        total_snapshots += m.snapshots_received;
        total_deaths += m.deaths;
    }

    EXPECT_EQ(connected, k_num_clients) << "not all clients connected and played";
    EXPECT_GT(total_snapshots, 0) << "no client received any snapshots";
    EXPECT_LT(avg_tick_ms, 10.0) << "server tick budget exceeded";
    std::printf("[stress_test] total deaths: %d\n", total_deaths);
}

// --- Traffic metrics and link conditions ---

// Runs one client with `cfg` against a fresh host for `ticks` host ticks; nullopt without UDP.
std::optional<StressClientMetrics> runOneClient(StressClientConfig cfg, TestHarness& h, int ticks) {
    StressClient client(std::move(cfg));
    std::atomic<bool> stop{false};
    std::thread t([&] { client.run(stop); });
    h.tickFor(ticks);
    stop.store(true);
    t.join();
    return client.metrics();
}

std::int64_t snapshotBytes(TrafficTally const& traffic) {
    return traffic.by_type[static_cast<std::uint8_t>(MessageType::k_snapshot_part)].bytes;
}

TEST(StressClientTraffic, DefaultConditionsTallySnapshots) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    auto const m = runOneClient(h.clientConfig(suit::SuitType::k_medium), h, 300);
    ASSERT_TRUE(m.has_value());
    EXPECT_GT(snapshotBytes(m->traffic), 0);
    EXPECT_GT(m->traffic.snapshots_applied, 0);
    std::size_t sizes = 0;
    for (auto const& v : m->traffic.snapshot_sizes) sizes += v.size();
    EXPECT_EQ(sizes, static_cast<std::size_t>(m->snapshots_received));
    EXPECT_LE(m->traffic.snapshots_applied, m->snapshots_received);
    EXPECT_GE(m->bytes_received, snapshotBytes(m->traffic));
    EXPECT_GT(m->avg_rtt_ms, 0.0);
    EXPECT_GE(m->max_rtt_ms, m->avg_rtt_ms);
    // tally is false: the tally-only fields stay 0.
    for (std::int64_t const b : m->traffic.delta_part_bytes) EXPECT_EQ(b, 0);
    EXPECT_EQ(m->traffic.owner_entry_count, 0);
    EXPECT_EQ(m->traffic.owner_entry_bytes, 0);
    EXPECT_EQ(m->traffic.public_entry_count, 0);
    EXPECT_EQ(m->traffic.public_entry_bytes, 0);
}

// Two tallied clients: each sees the other's agent, so every tally field fills.
TEST(StressClientTraffic, TallyFillsPartsAndEntriesWithTwoClients) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    std::vector<StressClient> clients;
    for (int i = 0; i < 2; ++i) {
        StressClientConfig cfg = h.clientConfig(suit::SuitType::k_medium, i);
        cfg.team_id = static_cast<std::uint8_t>(i + 1);
        cfg.tally = true;
        clients.emplace_back(std::move(cfg));
    }
    std::atomic<bool> stop{false};
    std::vector<std::thread> threads;
    for (auto& c : clients) threads.emplace_back([&c, &stop] { c.run(stop); });
    h.tickFor(300);
    stop.store(true);
    for (auto& t : threads) t.join();

    for (auto const& c : clients) {
        auto const& m = c.metrics();
        std::int64_t datagrams = 0;
        for (std::int64_t const d : m.traffic.snapshot_datagrams) datagrams += d;
        std::int64_t parts = 0;
        for (std::int64_t const b : m.traffic.delta_part_bytes) parts += b;
        EXPECT_GE(datagrams, m.snapshots_received);
        EXPECT_GT(
            m.traffic.snapshot_datagrams[static_cast<std::size_t>(SnapshotKind::k_part_delta)], 0);
        EXPECT_GT(parts, 0);
        EXPECT_GT(m.traffic.owner_entry_count, 0);
        EXPECT_GT(m.traffic.owner_entry_bytes, 0);
        EXPECT_GT(m.traffic.public_entry_count, 0);
        EXPECT_GT(m.traffic.public_entry_bytes, 0);
    }
}

// Two clients on the default link: snapshots arrive only as parts, every part 0 names a part
// count, and the clients apply them.
TEST(StressClientTraffic, TwoClientsApplySnapshotPartsAndReceiveNoWholeSnapshots) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    std::vector<StressClient> clients;
    for (int i = 0; i < 2; ++i) {
        StressClientConfig cfg = h.clientConfig(suit::SuitType::k_medium, i);
        cfg.team_id = static_cast<std::uint8_t>(i + 1);
        clients.emplace_back(std::move(cfg));
    }
    std::atomic<bool> stop{false};
    std::vector<std::thread> threads;
    for (auto& c : clients) threads.emplace_back([&c, &stop] { c.run(stop); });
    h.tickFor(300);
    stop.store(true);
    for (auto& t : threads) t.join();

    for (auto const& c : clients) {
        auto const& m = c.metrics();
        TrafficTally const& tr = m.traffic;
        EXPECT_GT(tr.snapshots_applied, 0);
        EXPECT_GT(snapshotBytes(tr), 0);
        EXPECT_EQ(tr.by_type[static_cast<std::uint8_t>(MessageType::k_snapshot)].messages, 0);
        EXPECT_FALSE(tr.parts_per_tick.empty());
        for (std::size_t const n : tr.parts_per_tick) EXPECT_GE(n, 1U);
        EXPECT_LE(tr.partial_applied, tr.snapshots_applied);
    }
}

MessageTally sentOf(StressClientMetrics const& m, MessageType type) {
    return m.traffic.sent_by_type[static_cast<std::uint8_t>(type)];
}

// A playing client sends one k_inputs per loop, and those carry its acks: it sends far fewer
// bundles than it receives.
TEST(StressClientTraffic, SentMessagesAreCountedByTypeAndInputsCarryTheAcks) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    auto const m = runOneClient(h.clientConfig(suit::SuitType::k_medium), h, 400);
    ASSERT_TRUE(m.has_value());
    ASSERT_GT(m->ticks_played, 0);
    MessageTally const inputs = sentOf(*m, MessageType::k_inputs);
    EXPECT_GT(inputs.messages, 0);
    EXPECT_LE(inputs.messages, m->ticks_played);
    EXPECT_GT(inputs.bytes, inputs.messages) << "every message has a body";
    EXPECT_GT(sentOf(*m, MessageType::k_hello).messages, 0);
    std::int64_t bytes = 0;
    for (MessageTally const& t : m->traffic.sent_by_type) bytes += t.bytes;
    EXPECT_LE(bytes, m->bytes_sent) << "the socket's count includes the transport's token";

    std::int64_t const received =
        m->traffic.by_type[static_cast<std::uint8_t>(MessageType::k_reliable)].messages;
    ASSERT_GT(received, 30) << "test setup: the firing client got bundles";
    EXPECT_LT(sentOf(*m, MessageType::k_reliable).messages, received / 2);
}

// Nothing gets through a 100 % lossy link: no pong, so the RTT stays 0.
TEST(StressClientTraffic, NoPongMeansZeroRtt) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    StressClientConfig cfg = h.clientConfig(suit::SuitType::k_medium);
    cfg.link.loss_pct = 100.0;
    auto const m = runOneClient(std::move(cfg), h, 50);
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->avg_rtt_ms, 0.0);
    EXPECT_EQ(m->snapshots_received, 0);
    EXPECT_EQ(m->bytes_sent, 0);
    for (MessageTally const& t : m->traffic.sent_by_type) EXPECT_EQ(t.messages, 0);
}

TEST(StressClientTraffic, PingRaisesMeasuredRtt) {
    TestHarness plain;
    if (!plain.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    auto const fast = runOneClient(plain.clientConfig(suit::SuitType::k_medium), plain, 300);

    TestHarness slow_host;
    ASSERT_TRUE(slow_host.init(suit::SuitType::k_medium));
    StressClientConfig cfg = slow_host.clientConfig(suit::SuitType::k_medium);
    cfg.link.ping_ms = 200;
    auto const slow = runOneClient(std::move(cfg), slow_host, 300);

    ASSERT_TRUE(fast.has_value() && slow.has_value());
    EXPECT_LT(fast->avg_rtt_ms, 200.0);
    EXPECT_GE(slow->avg_rtt_ms, 200.0);
}

// A client on a lossy, delayed link still joins, plays and receives agent records.
TEST(StressClientTraffic, LossyLinkStillReceivesAgents) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    StressClientConfig cfg = h.clientConfig(suit::SuitType::k_medium);
    cfg.link = LinkConditions{.ping_ms = 60, .jitter_ms = 10, .loss_pct = 5.0};
    cfg.tally = true;
    auto const m = runOneClient(std::move(cfg), h, 500);
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(h.host->state().agents.size(), 1u) << "client did not spawn";
    EXPECT_GT(m->ticks_played, 0);
    EXPECT_GT(m->traffic.snapshots_applied, 0);
    EXPECT_GT(m->traffic.owner_entry_count, 0) << "no owner agent entry in any delta";
}

// Two clients behind 100 ms of round trip lead their inputs far enough that the server applies
// them: after warm-up each agent moves more than 1 m within 300 ticks.
TEST(StressClientTraffic, DelayedLinkInputsArriveInTimeAndAgentsMove) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    std::vector<StressClient> clients;
    for (int i = 0; i < 2; ++i) {
        StressClientConfig cfg = h.clientConfig(suit::SuitType::k_medium, i);
        cfg.team_id = static_cast<std::uint8_t>(i + 1);
        cfg.link = LinkConditions{.ping_ms = 100};
        clients.emplace_back(std::move(cfg));
    }
    std::atomic<bool> stop{false};
    std::vector<std::thread> threads;
    for (auto& c : clients) threads.emplace_back([&c, &stop] { c.run(stop); });
    h.tickFor(300);  // connect, spawn, first pongs
    ASSERT_EQ(h.host->state().agents.size(), 2u) << "clients did not spawn";

    struct Track {
        std::uint64_t id;
        double x0, y0, max_mm = 0.0;
    };
    std::vector<Track> tracks;
    for (PlayerState const& a : h.host->state().agents) {
        tracks.push_back({a.spawn.agent_id,
                          static_cast<double>(a.live.body.position.x.numerical_value_in(mm)),
                          static_cast<double>(a.live.body.position.y.numerical_value_in(mm))});
    }
    auto next = std::chrono::steady_clock::now();
    for (int i = 0; i < 300; ++i) {
        h.tick();
        for (Track& t : tracks) {
            if (PlayerState const* a = h.findAgent(t.id)) {
                double const dx =
                    static_cast<double>(a->live.body.position.x.numerical_value_in(mm)) - t.x0;
                double const dy =
                    static_cast<double>(a->live.body.position.y.numerical_value_in(mm)) - t.y0;
                t.max_mm = std::max(t.max_mm, std::hypot(dx, dy));
            }
        }
        next += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next);
    }
    stop.store(true);
    for (auto& t : threads) t.join();

    for (Track const& t : tracks) {
        EXPECT_GT(t.max_mm, 1000.0) << "agent " << t.id << " barely moved: inputs arrived late";
    }
}

// The agent the host's roster lists under `name`; nullopt when none.
std::optional<std::uint64_t> agentNamed(GameHost const& host, std::string const& name) {
    for (AgentIdentity const& entry : host.roster()) {
        if (entry.name == name) return entry.agent_id;
    }
    return std::nullopt;
}

// A light client among several full ones joins, plays, fires, moves and applies snapshots.
TEST(StressClientLight, PlaysAmongOthersLikeAFullClient) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    constexpr int k_clients = 4;
    constexpr int k_light = k_clients - 1;
    std::vector<StressClient> clients;
    std::string light_name;
    for (int i = 0; i < k_clients; ++i) {
        StressClientConfig cfg = h.clientConfig(suit::SuitType::k_medium, i);
        cfg.team_id = static_cast<std::uint8_t>((i % 2) + 1);
        cfg.light = i == k_light;
        if (cfg.light) light_name = cfg.player_name;
        clients.emplace_back(std::move(cfg));
    }
    std::atomic<bool> stop{false};
    std::vector<std::thread> threads;
    for (int i = 0; i < k_light; ++i) {
        threads.emplace_back([&c = clients[i], &stop] { c.run(stop); });
    }
    h.tickFor(100);  // the others are in the world the light client is welcomed with
    std::size_t const others = h.host->state().agents.size();
    threads.emplace_back([&c = clients[k_light], &stop] { c.run(stop); });

    int fires = 0;
    double path_mm = 0.0;
    auto next = std::chrono::steady_clock::now();
    for (int i = 0; i < 500; ++i) {
        h.tick();
        if (std::optional<std::uint64_t> const id = agentNamed(*h.host, light_name)) {
            for (FireEvent const& f : h.host->events().fires) fires += f.owner == *id ? 1 : 0;
            if (PlayerState const* a = h.findAgent(*id)) {
                // Per tick, so that a respawn elsewhere does not count.
                auto const& now = a->live.body.position;
                auto const& before = a->live.body.prev_position;
                path_mm +=
                    std::hypot(static_cast<double>((now.x - before.x).numerical_value_in(mm)),
                               static_cast<double>((now.y - before.y).numerical_value_in(mm)));
            }
        }
        next += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next);
    }
    stop.store(true);
    for (auto& t : threads) t.join();

    ASSERT_GT(others, 1u) << "setup: the light client joined an empty host";
    StressClientMetrics const& m = clients[k_light].metrics();
    EXPECT_GT(m.ticks_played, 0);
    EXPECT_GT(m.traffic.snapshots_applied, 0);
    EXPECT_GT(m.events_received, 0);
    EXPECT_GT(fires, 1) << "the host saw no rounds of the light client";
    EXPECT_GT(path_mm, 1000.0) << "the light client's agent barely moved";
}

// The client is stopped when the host gives it a body, half a round trip before it learns of it.
TEST(StressClientTraffic, PingsLeaveBeforeTheClientFirstPlays) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    StressClientConfig cfg = h.clientConfig(suit::SuitType::k_medium);
    cfg.link.ping_ms = 1000;
    StressClient client(std::move(cfg));
    std::atomic<bool> stop{false};
    std::thread t([&] { client.run(stop); });
    for (int i = 0; i < 1000 && h.host->state().agents.empty(); ++i) h.tickFor(1);
    bool const spawned = !h.host->state().agents.empty();
    stop.store(true);
    t.join();
    ASSERT_TRUE(spawned) << "setup: it never spawned";
    ASSERT_EQ(client.metrics().ticks_played, 0) << "setup: it plays already";
    EXPECT_GT(sentOf(client.metrics(), MessageType::k_ping).messages, 0);
}

// The longer run differs only in time spent playing; pings that stopped with the first body would
// leave both runs about as many.
TEST(StressClientTraffic, PingsGoOnWhileTheClientPlays) {
    std::int64_t pings[2] = {};
    int played[2] = {};
    constexpr int k_run_ticks[2] = {100, 500};
    for (int i = 0; i < 2; ++i) {
        TestHarness h;
        if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
        auto const m = runOneClient(h.clientConfig(suit::SuitType::k_medium), h, k_run_ticks[i]);
        ASSERT_TRUE(m.has_value());
        pings[i] = sentOf(*m, MessageType::k_ping).messages;
        played[i] = m->ticks_played;
    }
    std::printf("[ping_test] played=%d/%d pings=%lld/%lld\n", played[0], played[1],
                static_cast<long long>(pings[0]), static_cast<long long>(pings[1]));
    ASSERT_GT(played[0], 0) << "setup: the short run never played";
    ASSERT_GT(played[1], 2 * played[0]) << "setup: the long run hardly played longer";
    EXPECT_GT(pings[1], 2 * pings[0]);
}

// A client that learned the round trip only while it plays would send at least a whole round trip
// of late inputs.
TEST(StressClientTraffic, OnADelayedLinkFewInputsAreLateFromTheFirstPlayedTickOn) {
    TestHarness h;
    if (!h.init(suit::SuitType::k_medium)) GTEST_SKIP() << "no loopback UDP";
    StressClientConfig cfg = h.clientConfig(suit::SuitType::k_medium);
    cfg.link.ping_ms = 200;
    int const round_trip_ticks = cfg.link.ping_ms / (k_tick_ns / 1'000'000);
    auto const m = runOneClient(std::move(cfg), h, 400);
    ASSERT_TRUE(m.has_value());
    std::vector<JoinerInputTiming> const timings = h.host->takeJoinerInputTimings();
    ASSERT_EQ(timings.size(), 1u);
    InputSlackStats const& slack = timings[0].window.slack;
    std::printf("[late_test] ticks=%d inputs=%lld late=%lld min=%lld\n", m->ticks_played,
                static_cast<long long>(slack.count), static_cast<long long>(slack.late),
                static_cast<long long>(slack.min_ticks));
    ASSERT_GT(m->ticks_played, 5 * round_trip_ticks) << "setup: it hardly played";
    ASSERT_GT(slack.count, 5 * round_trip_ticks) << "setup: hardly an input arrived";
    EXPECT_LT(slack.late, round_trip_ticks);
}

}  // namespace
}  // namespace unbound
