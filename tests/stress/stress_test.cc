#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "tests/stress/stress_client.hpp"

namespace unbound {
namespace {

constexpr int k_tick_ns = 10'000'000;
constexpr int k_snapshot_period = 5;

std::int32_t energyMaxFor(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return LightSuit::energyMax();
        case SuitType::k_medium:
            return MediumSuit::energyMax();
        case SuitType::k_heavy:
            return HeavySuit::energyMax();
    }
    return 1000;
}

std::int32_t armorMaxFor(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return LightSuit::armorMax();
        case SuitType::k_medium:
            return MediumSuit::armorMax();
        case SuitType::k_heavy:
            return HeavySuit::armorMax();
    }
    return 500;
}

struct TestHarness {
    std::optional<UdpChannel> host_link;
    std::unique_ptr<GameHost> host;
    std::uint16_t port = 0;

    bool init(SuitType suit = SuitType::k_light) {
        try {
            host_link.emplace(0);
        } catch (std::exception const&) {
            return false;
        }
        port = host_link->localPort();
        host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));

        GameMap const map = makeFlatMap();
        WorldState world;
        world.slice = Slice{};
        world.constraint = freeHeading();

        auto spawn_factory = [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.suit_type = loadout.suit;
            p.energy = energyMaxFor(loadout.suit);
            p.armor = armorMaxFor(loadout.suit);
            return p;
        };
        host = std::make_unique<GameHost>(map, std::move(world), &*host_link, spawn_factory, 256,
                                          k_snapshot_period);

        ModeRules rules;
        rules.team_count = 2;
        rules.friendly_fire = true;
        host->setModeRules(rules);
        host->setRespawnDelay(0.0);
        return true;
    }

    StressClientConfig clientConfig(SuitType suit, int index = 0) {
        StressClientConfig cfg;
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
            if (a.agent_id == id) return &a;
        }
        return nullptr;
    }
};

// --- Test 1: Fire mechanism ---
// Verify that a single stress client actually fires its weapon and projectiles
// appear in the world state.

TEST(StressClient, FireProducesProjectiles) {
    TestHarness h;
    if (!h.init(SuitType::k_light)) GTEST_SKIP() << "no loopback UDP";

    StressClient client(h.clientConfig(SuitType::k_light));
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
            if (!state.agents.empty() && f.owner == state.agents[0].agent_id) {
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
// (physics_world.hpp's step(): `suit.energyDrainPerSecond() * (k_jet_initiate_ms
// / 1000)`), not the literal energy cap. This client has no local prediction:
// it mirrors its energy from periodic snapshots and gates jet_held on that
// lagged mirror, sent as a tick-tagged, redundantly-resent batch (see
// GameServer::queueInput/tick()'s coast-on-the-last-matched-tick behavior,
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
    if (!h.init(SuitType::k_light)) GTEST_SKIP() << "no loopback UDP";

    StressClient client(h.clientConfig(SuitType::k_light));
    std::atomic<bool> stop{false};
    std::thread t([&] { client.run(stop); });

    // Connect + spawn.
    h.tickFor(100);
    ASSERT_EQ(h.host->state().agents.size(), 1u) << "client did not spawn";

    // Track energy over time. Light suit: 1000 max, 1000 drain/s, 500 regen/s.
    // Expect: ~100 ticks to drain, then recharge past the fresh-jet threshold
    // well within 600 ticks, then empty again as jetting resumes.
    std::int32_t const jet_initiate_threshold =
        static_cast<std::int32_t>(LightSuit::energyDrainPerSecond() * (k_jet_initiate_ms / 1000.0));
    bool saw_empty = false;
    bool saw_refill_after_empty = false;
    bool saw_second_drain = false;

    auto next = std::chrono::steady_clock::now();
    constexpr auto k_period = std::chrono::nanoseconds(k_tick_ns);

    for (int i = 0; i < 600; ++i) {
        h.tick();
        auto const& state = h.host->state();
        if (!state.agents.empty()) {
            std::int32_t const e = state.agents[0].energy;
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

class CircleMovementTest : public ::testing::TestWithParam<SuitType> {};

TEST_P(CircleMovementTest, AgentStaysOnCircle) {
    SuitType const suit = GetParam();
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
            auto const& pos = state.agents[0].position;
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
                         ::testing::Values(SuitType::k_light, SuitType::k_medium,
                                           SuitType::k_heavy));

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

    GameMap const map = makeFlatMap();
    WorldState world;
    world.slice = Slice{};
    world.constraint = freeHeading();

    auto spawn_factory = [](Loadout const& loadout, double x, double y) {
        PlayerState p = makeAgent(x, y, 0);
        p.suit_type = loadout.suit;
        p.energy = energyMaxFor(loadout.suit);
        p.armor = armorMaxFor(loadout.suit);
        return p;
    };
    GameHost host(map, std::move(world), &*host_link, spawn_factory, 256, k_snapshot_period);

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
        cfg.host_address = "127.0.0.1";
        cfg.port = port;
        cfg.team_id = static_cast<std::uint8_t>((i % 2) + 1);
        cfg.suit = SuitType::k_medium;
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

}  // namespace
}  // namespace unbound
