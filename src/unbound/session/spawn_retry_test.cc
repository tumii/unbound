/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/spawn_retry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_host.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_ms = 1'000'000;

SpawnRequestData sampleRequest() {
    SpawnRequestData r;
    r.loadout.suit = suit::SuitType::k_medium;
    r.x_mm = 12'345;
    r.y_mm = -678;
    r.dir_x_milli = 0;
    r.dir_y_milli = -1000;
    r.reserve_only = false;
    r.hold_until_release = true;
    return r;
}

void expectSameRequest(SpawnRequestData const& a, SpawnRequestData const& b) {
    EXPECT_EQ(a.loadout.suit, b.loadout.suit);
    EXPECT_EQ(a.loadout.weapons, b.loadout.weapons);
    EXPECT_EQ(a.x_mm, b.x_mm);
    EXPECT_EQ(a.y_mm, b.y_mm);
    EXPECT_EQ(a.dir_x_milli, b.dir_x_milli);
    EXPECT_EQ(a.dir_y_milli, b.dir_y_milli);
    EXPECT_EQ(a.reserve_only, b.reserve_only);
    EXPECT_EQ(a.hold_until_release, b.hold_until_release);
}

TEST(SpawnRetryTest, ADisarmedRetryNeverReturnsARequest) {
    SpawnRetry retry;
    EXPECT_FALSE(retry.armed());
    EXPECT_FALSE(retry.poll(0, true).has_value());
    EXPECT_FALSE(retry.poll(1'000'000 * k_ms, true).has_value());
    EXPECT_FALSE(retry.armed());
}

TEST(SpawnRetryTest, TheFirstResendFallsDueOneRtoAfterArming) {
    SpawnRetry retry;
    std::int64_t const t0 = 5'000 * k_ms;
    std::int64_t const rto = 100 * k_ms;
    retry.arm(sampleRequest(), t0, rto);
    EXPECT_TRUE(retry.armed());
    EXPECT_FALSE(retry.poll(t0, true).has_value());
    EXPECT_FALSE(retry.poll(t0 + rto - 1, true).has_value());
    std::optional<SpawnRequestData> const sent = retry.poll(t0 + rto, true);
    ASSERT_TRUE(sent.has_value());
    expectSameRequest(*sent, sampleRequest());
}

TEST(SpawnRetryTest, LaterResendsDoubleTheWaitFromEachActualPoll) {
    SpawnRetry retry;
    std::int64_t const rto = 100 * k_ms;
    retry.arm(sampleRequest(), 0, rto);
    std::int64_t now = rto + 7 * k_ms;  // polled late: the schedule follows the actual time
    for (int k = 1; k < k_spawn_retry_max_resends; ++k) {
        ASSERT_TRUE(retry.poll(now, true).has_value()) << "re-send " << k;
        std::int64_t const next = now + (rto << k);
        EXPECT_FALSE(retry.poll(next - 1, true).has_value()) << "early before re-send " << k + 1;
        now = next + 3 * k_ms;
    }
}

TEST(SpawnRetryTest, TheDocumentedScheduleUnderTenMsPolling) {
    SpawnRetry retry;
    std::int64_t const rto = 100 * k_ms;
    retry.arm(sampleRequest(), 0, rto);
    std::vector<std::int64_t> sent_at;
    for (std::int64_t t = 0; t <= 20'000 * k_ms; t += 10 * k_ms) {
        if (retry.poll(t, true).has_value()) sent_at.push_back(t);
    }
    ASSERT_EQ(sent_at.size(), static_cast<std::size_t>(k_spawn_retry_max_resends));
    std::int64_t expected = rto;
    for (int k = 1; k <= k_spawn_retry_max_resends; ++k) {
        EXPECT_EQ(sent_at[static_cast<std::size_t>(k - 1)], expected) << "re-send " << k;
        expected += rto << k;
    }
}

TEST(SpawnRetryTest, GivesUpAfterTheMaxResends) {
    SpawnRetry retry;
    std::int64_t const rto = 10 * k_ms;
    retry.arm(sampleRequest(), 0, rto);
    int resends = 0;
    std::int64_t now = 0;
    for (int i = 0; i < 4 * k_spawn_retry_max_resends; ++i) {
        now += rto << 20;  // always due
        if (retry.poll(now, true).has_value()) ++resends;
    }
    EXPECT_EQ(resends, k_spawn_retry_max_resends);
    EXPECT_FALSE(retry.armed());
}

TEST(SpawnRetryTest, MayRetryFalseDisarmsEvenWhenDue) {
    SpawnRetry retry;
    std::int64_t const rto = 100 * k_ms;
    retry.arm(sampleRequest(), 0, rto);
    EXPECT_FALSE(retry.poll(10 * rto, false).has_value());
    EXPECT_FALSE(retry.armed());
    EXPECT_FALSE(retry.poll(20 * rto, true).has_value());
}

TEST(SpawnRetryTest, MayRetryFalseDisarmsBeforeDueToo) {
    SpawnRetry retry;
    retry.arm(sampleRequest(), 0, 100 * k_ms);
    EXPECT_FALSE(retry.poll(1, false).has_value());
    EXPECT_FALSE(retry.armed());
}

TEST(SpawnRetryTest, ClearDisarms) {
    SpawnRetry retry;
    std::int64_t const rto = 100 * k_ms;
    retry.arm(sampleRequest(), 0, rto);
    retry.clear();
    EXPECT_FALSE(retry.armed());
    EXPECT_FALSE(retry.poll(10 * rto, true).has_value());
}

TEST(SpawnRetryTest, RearmingMidScheduleRestartsTheCountAndTheWait) {
    SpawnRetry retry;
    std::int64_t const rto = 100 * k_ms;
    retry.arm(sampleRequest(), 0, rto);
    std::int64_t now = 0;
    for (int k = 1; k < k_spawn_retry_max_resends; ++k) {
        now += rto << 20;
        ASSERT_TRUE(retry.poll(now, true).has_value());
    }
    SpawnRequestData other = sampleRequest();
    other.x_mm = -99'000;
    other.hold_until_release = false;
    std::int64_t const t1 = now + 1;
    retry.arm(other, t1, rto);
    EXPECT_FALSE(retry.poll(t1 + rto - 1, true).has_value()) << "the wait restarted at rto";
    std::optional<SpawnRequestData> const first = retry.poll(t1 + rto, true);
    ASSERT_TRUE(first.has_value());
    expectSameRequest(*first, other);
    int resends = 1;
    now = t1 + rto;
    for (int i = 0; i < 4 * k_spawn_retry_max_resends; ++i) {
        now += rto << 20;
        if (retry.poll(now, true).has_value()) ++resends;
    }
    EXPECT_EQ(resends, k_spawn_retry_max_resends) << "the count restarted";
}

TEST(SpawnRetryTest, EveryResendEqualsTheArmedRequestFieldForField) {
    SpawnRetry retry;
    retry.arm(sampleRequest(), 0, k_ms);
    std::int64_t now = 0;
    for (int k = 1; k <= k_spawn_retry_max_resends; ++k) {
        now += k_ms << 20;
        std::optional<SpawnRequestData> const sent = retry.poll(now, true);
        ASSERT_TRUE(sent.has_value()) << "re-send " << k;
        expectSameRequest(*sent, sampleRequest());
    }
}

// The documented formula at interval 0: the floor or the scaled product, whichever is larger.
std::int64_t baseRto(std::int64_t ticks) {
    return std::max(
        k_spawn_retry_min_rto_ns,
        k_spawn_retry_rto_factor * std::max<std::int64_t>(0, ticks) * k_physics_tick_ns);
}

std::int64_t ticksAboveTheFloor() {
    std::int64_t const per_tick = k_spawn_retry_rto_factor * k_physics_tick_ns;
    return k_spawn_retry_min_rto_ns / per_tick + 3;
}

TEST(SpawnRetryRtoNsTest, ZeroIntervalZeroTicksGiveTheFloor) {
    EXPECT_EQ(spawnRetryRtoNs(0, 0), k_spawn_retry_min_rto_ns);
}

TEST(SpawnRetryRtoNsTest, ZeroIntervalAProductAboveTheFloorGivesTheProduct) {
    std::int64_t const ticks = ticksAboveTheFloor();
    std::int64_t const product = k_spawn_retry_rto_factor * ticks * k_physics_tick_ns;
    ASSERT_GT(product, k_spawn_retry_min_rto_ns);
    EXPECT_EQ(spawnRetryRtoNs(ticks, 0), product);
}

TEST(SpawnRetryRtoNsTest, ZeroIntervalIsTheFloorOrTheProductForEveryTickCount) {
    for (std::int64_t ticks = 0; ticks < 200; ++ticks) {
        EXPECT_GE(spawnRetryRtoNs(ticks, 0), k_spawn_retry_min_rto_ns) << ticks;
        EXPECT_EQ(spawnRetryRtoNs(ticks, 0), baseRto(ticks)) << ticks;
    }
}

TEST(SpawnRetryRtoNsTest, ZeroIntervalANegativeTickCountGivesTheFloor) {
    EXPECT_EQ(spawnRetryRtoNs(-1, 0), k_spawn_retry_min_rto_ns);
    EXPECT_EQ(spawnRetryRtoNs(-1'000'000, 0), k_spawn_retry_min_rto_ns);
}

TEST(SpawnRetryRtoNsTest, APositiveIntervalAddsToTheFloor) {
    std::int64_t const interval = 37 * k_ms;
    EXPECT_EQ(spawnRetryRtoNs(0, interval), spawnRetryRtoNs(0, 0) + interval);
}

TEST(SpawnRetryRtoNsTest, APositiveIntervalAddsToTheProduct) {
    std::int64_t const ticks = ticksAboveTheFloor();
    std::int64_t const interval = 37 * k_ms;
    EXPECT_EQ(spawnRetryRtoNs(ticks, interval), spawnRetryRtoNs(ticks, 0) + interval);
}

TEST(SpawnRetryRtoNsTest, TheHostsSpawnRequestIntervalAddsInFull) {
    std::int64_t const interval = k_spawn_request_min_interval_ns;
    ASSERT_GT(interval, 0);
    for (std::int64_t const ticks : {std::int64_t{0}, ticksAboveTheFloor()}) {
        EXPECT_EQ(spawnRetryRtoNs(ticks, interval), spawnRetryRtoNs(ticks, 0) + interval) << ticks;
        EXPECT_GT(spawnRetryRtoNs(ticks, interval), interval) << "the wait outlasts the interval";
    }
}

TEST(SpawnRetryRtoNsTest, ANegativeIntervalCountsAsZero) {
    for (std::int64_t const ticks : {std::int64_t{-5}, std::int64_t{0}, ticksAboveTheFloor()}) {
        EXPECT_EQ(spawnRetryRtoNs(ticks, -1), spawnRetryRtoNs(ticks, 0)) << ticks;
        EXPECT_EQ(spawnRetryRtoNs(ticks, -k_spawn_request_min_interval_ns),
                  spawnRetryRtoNs(ticks, 0))
            << ticks;
    }
}

TEST(SpawnRetryRtoNsTest, MonotonicNonDecreasingInEachArgument) {
    std::vector<std::int64_t> const ticks_grid = {
        -3, 0, 1, 5, ticksAboveTheFloor() - 1, ticksAboveTheFloor(), ticksAboveTheFloor() + 40};
    std::vector<std::int64_t> const interval_grid = {-k_ms,
                                                     0,
                                                     1,
                                                     10 * k_ms,
                                                     k_spawn_request_min_interval_ns,
                                                     2 * k_spawn_request_min_interval_ns};
    for (std::size_t i = 0; i < ticks_grid.size(); ++i) {
        for (std::size_t j = 0; j < interval_grid.size(); ++j) {
            std::int64_t const here = spawnRetryRtoNs(ticks_grid[i], interval_grid[j]);
            if (i + 1 < ticks_grid.size()) {
                EXPECT_LE(here, spawnRetryRtoNs(ticks_grid[i + 1], interval_grid[j]))
                    << ticks_grid[i] << " " << interval_grid[j];
            }
            if (j + 1 < interval_grid.size()) {
                EXPECT_LE(here, spawnRetryRtoNs(ticks_grid[i], interval_grid[j + 1]))
                    << ticks_grid[i] << " " << interval_grid[j];
            }
        }
    }
}

PlayerState agentWithHold(std::uint64_t id, std::int64_t hold_ns) {
    PlayerState a;
    a.spawn.agent_id = id;
    a.live.vitals.spawn_hold_remaining_ns = hold_ns * ns;
    return a;
}

TEST(SpawnRetryAllowedTest, TrueWhileUnspawned) {
    WorldState world;
    world.agents = {agentWithHold(7, 0)};
    EXPECT_TRUE(spawnRetryAllowed(world, k_unspawned_agent_id));
}

TEST(SpawnRetryAllowedTest, TrueForAnIdAbsentFromTheWorld) {
    WorldState world;
    world.agents = {agentWithHold(7, 0)};
    EXPECT_TRUE(spawnRetryAllowed(world, 8));
    EXPECT_TRUE(spawnRetryAllowed(WorldState{}, 8));
}

TEST(SpawnRetryAllowedTest, TrueForAHeldBody) {
    WorldState world;
    world.agents = {agentWithHold(7, 1)};
    EXPECT_TRUE(spawnRetryAllowed(world, 7));
}

TEST(SpawnRetryAllowedTest, FalseForABodyWithHoldZero) {
    WorldState world;
    world.agents = {agentWithHold(7, 0)};
    EXPECT_FALSE(spawnRetryAllowed(world, 7));
}

TEST(SpawnRetryAllowedTest, AnotherAgentsHoldDoesNotCount) {
    WorldState world;
    world.agents = {agentWithHold(3, 500 * k_ms), agentWithHold(7, 0)};
    EXPECT_FALSE(spawnRetryAllowed(world, 7));
}

}  // namespace
}  // namespace unbound
