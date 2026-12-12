/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/record_keys.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <set>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_p = k_spawn_key_period_ticks;
constexpr std::int64_t k_tick = k_physics_tick_ns;

/// The documented key of whole tick `s` with ordinal `n`.
std::uint64_t keyOf(std::int64_t s, std::uint64_t n) {
    std::int64_t const m = ((s % k_p) + k_p) % k_p;
    return static_cast<std::uint64_t>(m) + static_cast<std::uint64_t>(k_p) * n;
}

std::int64_t atTick(std::int64_t s) { return s * k_tick; }

/// A deterministic, random-looking input of `count` spawn times; `spread` bounds the ticks used, so
/// small spreads repeat ticks. Sub-tick offsets vary.
std::vector<std::int64_t> scrambled(std::size_t count, std::int64_t first_tick, std::int64_t spread,
                                    std::uint64_t seed) {
    std::vector<std::int64_t> out;
    std::uint64_t x = seed;
    for (std::size_t i = 0; i < count; ++i) {
        x = x * 6364136223846793005ULL + 1442695040888963407ULL;
        std::int64_t const tick = first_tick + static_cast<std::int64_t>((x >> 33) % spread);
        std::int64_t const sub = static_cast<std::int64_t>((x >> 13) % k_tick);
        out.push_back(atTick(tick) + sub);
    }
    return out;
}

std::vector<std::uint64_t> keys(std::vector<std::int64_t> const& ns) { return spawnRecordKeys(ns); }

TEST(SpawnRecordKeysTest, EmptyInputGivesNoKeys) { EXPECT_TRUE(keys({}).empty()); }

TEST(SpawnRecordKeysTest, OneKeyPerElement) {
    for (std::size_t n : {1U, 2U, 7U, 33U}) {
        EXPECT_EQ(keys(scrambled(n, 0, 5, n)).size(), n) << n;
    }
}

TEST(SpawnRecordKeysTest, OneElementInsideThePeriodIsKeyedByItsTick) {
    for (std::int64_t s : {std::int64_t{0}, std::int64_t{1}, k_p / 2, k_p - 1}) {
        EXPECT_EQ(keys({atTick(s)}), (std::vector<std::uint64_t>{static_cast<std::uint64_t>(s)}))
            << s;
    }
}

TEST(SpawnRecordKeysTest, OneElementBeyondThePeriodIsKeyedByItsTickModuloThePeriod) {
    EXPECT_EQ(keys({atTick(k_p)}), (std::vector<std::uint64_t>{0}));
    EXPECT_EQ(keys({atTick(k_p + 3)}), (std::vector<std::uint64_t>{3}));
    EXPECT_EQ(keys({atTick(5 * k_p + k_p - 1)}),
              (std::vector<std::uint64_t>{static_cast<std::uint64_t>(k_p - 1)}));
}

TEST(SpawnRecordKeysTest, DistinctTicksHaveOrdinalZero) {
    std::vector<std::int64_t> const ticks = {5, 2, k_p + 9, 0, 3 * k_p - 1};
    std::vector<std::int64_t> ns;
    std::vector<std::uint64_t> expected;
    for (std::int64_t s : ticks) {
        ns.push_back(atTick(s));
        expected.push_back(keyOf(s, 0));
    }
    EXPECT_EQ(keys(ns), expected);
}

TEST(SpawnRecordKeysTest, ARepeatedTickCountsUpItsOrdinal) {
    std::int64_t const s = k_p + 17;
    EXPECT_EQ(keys({atTick(s), atTick(s), atTick(s), atTick(s)}),
              (std::vector<std::uint64_t>{keyOf(s, 0), keyOf(s, 1), keyOf(s, 2), keyOf(s, 3)}));
}

TEST(SpawnRecordKeysTest, InterleavedTicksCountOnlyEarlierEqualTicks) {
    std::int64_t const s = 40;
    std::int64_t const t = 41;
    EXPECT_EQ(keys({atTick(s), atTick(t), atTick(s), atTick(t), atTick(s)}),
              (std::vector<std::uint64_t>{keyOf(s, 0), keyOf(t, 0), keyOf(s, 1), keyOf(t, 1),
                                          keyOf(s, 2)}));
}

TEST(SpawnRecordKeysTest, SubTickNanosecondsBelongToTheWholeTick) {
    std::int64_t const s = 123;
    std::uint64_t const whole = keys({atTick(s)}).front();
    EXPECT_EQ(keys({atTick(s) + 1}).front(), whole);
    EXPECT_EQ(keys({atTick(s) + k_tick - 1}).front(), whole);
    EXPECT_NE(keys({atTick(s) + k_tick}).front(), whole);
    EXPECT_EQ(keys({atTick(s) + 1, atTick(s) + k_tick - 1}),
              (std::vector<std::uint64_t>{keyOf(s, 0), keyOf(s, 1)}));
}

TEST(SpawnRecordKeysTest, NegativeTimesRoundTowardNegativeInfinity) {
    EXPECT_EQ(keys({-1}), (std::vector<std::uint64_t>{static_cast<std::uint64_t>(k_p - 1)}));
    EXPECT_EQ(keys({-k_tick}), (std::vector<std::uint64_t>{static_cast<std::uint64_t>(k_p - 1)}));
    EXPECT_EQ(keys({-k_tick - 1}),
              (std::vector<std::uint64_t>{static_cast<std::uint64_t>(k_p - 2)}));
    EXPECT_EQ(keys({-1, -k_tick}), (std::vector<std::uint64_t>{keyOf(-1, 0), keyOf(-1, 1)}));
}

TEST(SpawnRecordKeysTest, Int64ExtremesGiveAKeyInsideThePeriod) {
    std::int64_t const lo = std::numeric_limits<std::int64_t>::min();
    std::int64_t const hi = std::numeric_limits<std::int64_t>::max();
    std::vector<std::uint64_t> const k = keys({lo, hi});
    ASSERT_EQ(k.size(), 2U);
    EXPECT_LT(k[0], static_cast<std::uint64_t>(k_p));
    EXPECT_LT(k[1], static_cast<std::uint64_t>(k_p));
    // floor(lo / tick) and floor(hi / tick) computed without overflow.
    std::int64_t const lo_tick = lo / k_tick - (lo % k_tick != 0 ? 1 : 0);
    EXPECT_EQ(k[0], keyOf(lo_tick, 0));
    EXPECT_EQ(k[1], keyOf(hi / k_tick, 0));
}

TEST(SpawnRecordKeysTest, AppendingAnElementLeavesEarlierKeysUnchanged) {
    for (std::uint64_t seed = 1; seed <= 4; ++seed) {
        std::vector<std::int64_t> ns = scrambled(20 + 7 * seed, 100, 15, seed);
        std::vector<std::uint64_t> const before = keys(ns);
        for (std::int64_t extra : {ns.front(), ns.back() + k_tick, std::int64_t{-5}}) {
            std::vector<std::int64_t> longer = ns;
            longer.push_back(extra);
            std::vector<std::uint64_t> const after = keys(longer);
            ASSERT_EQ(after.size(), before.size() + 1);
            EXPECT_EQ(std::vector<std::uint64_t>(after.begin(), after.end() - 1), before) << seed;
        }
    }
}

TEST(SpawnRecordKeysTest, ErasingEveryElementOfOneTickLeavesOtherKeysUnchanged) {
    for (std::uint64_t seed = 1; seed <= 4; ++seed) {
        std::vector<std::int64_t> const ns = scrambled(20 + 7 * seed, -50, 12, seed);
        std::vector<std::uint64_t> const before = keys(ns);
        auto tick_of = [](std::int64_t v) { return v / k_tick - ((v % k_tick < 0) ? 1 : 0); };
        std::int64_t const gone = tick_of(ns[ns.size() / 2]);
        std::vector<std::int64_t> kept;
        std::vector<std::uint64_t> expected;
        for (std::size_t i = 0; i < ns.size(); ++i) {
            if (tick_of(ns[i]) == gone) continue;
            kept.push_back(ns[i]);
            expected.push_back(before[i]);
        }
        ASSERT_LT(kept.size(), ns.size());
        EXPECT_EQ(keys(kept), expected) << seed;
    }
}

TEST(SpawnRecordKeysTest, KeysInsideOneWindowOfThePeriodArePairwiseDistinct) {
    for (std::uint64_t seed = 1; seed <= 4; ++seed) {
        // Windows that straddle a multiple of the period and include negative ticks.
        std::int64_t const first = (static_cast<std::int64_t>(seed) - 2) * k_p + k_p / 3;
        std::vector<std::int64_t> ns = scrambled(50, first, 30, seed);
        ns.push_back(atTick(first));
        ns.push_back(atTick(first + k_p - 1));
        std::vector<std::uint64_t> const k = keys(ns);
        EXPECT_EQ(std::set<std::uint64_t>(k.begin(), k.end()).size(), k.size()) << seed;
    }
}

TEST(SpawnRecordKeysTest, ElementsOnePeriodApartWithOrdinalZeroShareAKey) {
    std::vector<std::int64_t> ns = scrambled(30, 10, 20, 9);
    std::int64_t const late = 10 + 20 + k_p;  // beyond every scrambled tick
    ns.push_back(atTick(late));
    ns.push_back(atTick(late + k_p) + 1);
    std::vector<std::uint64_t> const k = keys(ns);
    EXPECT_EQ(k[k.size() - 2], k[k.size() - 1]);
}

TEST(SpawnRecordKeysTest, ATenThousandElementInputCompletes) {
    EXPECT_EQ(keys(scrambled(10'000, 0, 200, 3)).size(), 10'000U);
}

}  // namespace
}  // namespace unbound
