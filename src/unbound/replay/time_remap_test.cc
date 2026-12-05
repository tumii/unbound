/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/time_remap.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace unbound::replay {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_from = 2'000 * k_ms;

// floor(a / b) toward negative infinity, b > 0.
std::int64_t floorDiv(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    if ((a % b != 0) && (a < 0)) {
        --q;
    }
    return q;
}

// The remap classes the contract names, each with a from_ns.
struct RemapCase {
    std::vector<SpeedKey> keys;
    int base = 100;
};

std::vector<RemapCase> allClasses() {
    return {
        {{}, 100},
        {{{k_from + 500 * k_ms, 25, 0}}, 100},
        {{{k_from - 5 * k_ms, 25, 0}}, 100},
        {{{k_from + 500 * k_ms, 25, 300 * k_ms}}, 100},
        {{{k_from - 100 * k_ms, 25, 300 * k_ms}}, 100},
        {{{k_from + 500 * k_ms, 25, 300 * k_ms}, {k_from + 800 * k_ms, 200, 200 * k_ms}}, 50},
    };
}

TEST(TimeRemapTest, FromNsIsAsConstructed) {
    EXPECT_EQ(TimeRemap({}, k_from, 100).fromNs(), k_from);
    EXPECT_EQ(TimeRemap({{k_from + k_ms, 50, 0}}, -7, 25).fromNs(), -7);
}

TEST(TimeRemapTest, WithoutKeysVideoTimeIsTheBaseFormulaBeforeAtAndAfterFrom) {
    for (int const base : {5, 25, 100, 400}) {
        TimeRemap const remap({}, k_from, base);
        for (std::int64_t const t : {k_from - 123'456'789, k_from - 1, k_from, k_from + 1,
                                     k_from + 7, k_from + 987'654'321}) {
            EXPECT_EQ(remap.videoNsAt(t), floorDiv((t - k_from) * 100, base))
                << "base " << base << " t " << t;
        }
    }
}

TEST(TimeRemapTest, WithoutKeysRecordingTimeIsTheBaseFormula) {
    for (int const base : {5, 25, 100, 400}) {
        TimeRemap const remap({}, k_from, base);
        for (std::int64_t const v : {std::int64_t{0}, std::int64_t{1}, std::int64_t{3},
                                     std::int64_t{19}, std::int64_t{123'456'789}}) {
            EXPECT_EQ(remap.recordingNsAt(v), k_from + (v * base / 100))
                << "base " << base << " v " << v;
        }
    }
}

TEST(TimeRemapTest, WithoutKeysTheSpeedIsTheBaseEverywhere) {
    TimeRemap const remap({}, k_from, 25);
    for (std::int64_t const t : {k_from - k_ms, k_from, k_from + 10 * k_ms}) {
        EXPECT_DOUBLE_EQ(remap.percentAt(t), 25.0);
    }
}

TEST(TimeRemapTest, AStepKeyChangesTheVideoRateFromItsTimeOn) {
    std::int64_t const big_t = k_from + 500 * k_ms;
    int const base = 100;
    int const percent = 25;
    TimeRemap const remap({{big_t, percent, 0}}, k_from, base);
    for (std::int64_t const t : {k_from - 1, k_from, k_from + 1, big_t - 1}) {
        EXPECT_EQ(remap.videoNsAt(t), floorDiv((t - k_from) * 100, base)) << t;
    }
    std::int64_t const v_big_t = remap.videoNsAt(big_t);
    EXPECT_EQ(v_big_t, floorDiv((big_t - k_from) * 100, base));
    for (std::int64_t const t : {big_t, big_t + 1, big_t + 3, big_t + 1'000 * k_ms}) {
        EXPECT_EQ(remap.videoNsAt(t), v_big_t + floorDiv((t - big_t) * 100, percent)) << t;
    }
    EXPECT_DOUBLE_EQ(remap.percentAt(big_t - 1), base);
    EXPECT_DOUBLE_EQ(remap.percentAt(big_t), percent);
    EXPECT_DOUBLE_EQ(remap.percentAt(big_t + 1), percent);
}

TEST(TimeRemapTest, AStepKeyMakesRecordingTimePiecewiseToo) {
    std::int64_t const big_t = k_from + 500 * k_ms;
    TimeRemap const remap({{big_t, 25, 0}}, k_from, 100);
    std::int64_t const v_big_t = remap.videoNsAt(big_t);
    for (std::int64_t const v : {std::int64_t{0}, std::int64_t{1}, v_big_t - 1}) {
        EXPECT_EQ(remap.recordingNsAt(v), k_from + (v * 100 / 100)) << v;
    }
    for (std::int64_t const v : {v_big_t, v_big_t + 1, v_big_t + 7, v_big_t + 1'000 * k_ms}) {
        EXPECT_EQ(remap.recordingNsAt(v), big_t + ((v - v_big_t) * 25 / 100)) << v;
    }
}

TEST(TimeRemapTest, AKeyBeforeFromSetsTheSpeedFromFromOn) {
    TimeRemap const remap({{k_from - 5 * k_ms, 25, 0}}, k_from, 100);
    EXPECT_DOUBLE_EQ(remap.percentAt(k_from), 25.0);
    for (std::int64_t const t :
         {k_from - 3 * k_ms, k_from - 1, k_from, k_from + 1, k_from + k_ms}) {
        EXPECT_EQ(remap.videoNsAt(t), floorDiv((t - k_from) * 100, 25)) << t;
    }
    EXPECT_EQ(remap.recordingNsAt(400), k_from + 100);
}

TEST(TimeRemapTest, ARampRunsFromThePreviousSpeedToTheKeysSpeed) {
    std::int64_t const big_t = k_from + 500 * k_ms;
    std::int64_t const len = 300 * k_ms;
    for (auto const [p, q] : {std::pair{100, 25}, std::pair{25, 100}, std::pair{50, 400}}) {
        TimeRemap const remap({{big_t, q, len}}, k_from, p);
        EXPECT_DOUBLE_EQ(remap.percentAt(big_t - 1), p);
        EXPECT_DOUBLE_EQ(remap.percentAt(big_t), p);
        EXPECT_DOUBLE_EQ(remap.percentAt(big_t + (len / 2)), (p + q) / 2.0);
        // S has zero slope at its end, so 1 ns before it is not distinguishable in double.
        EXPECT_NE(remap.percentAt(big_t + len - k_ms), q);
        EXPECT_NEAR(remap.percentAt(big_t + len - 1), q, 1e-6);
        EXPECT_DOUBLE_EQ(remap.percentAt(big_t + len), q);
        EXPECT_DOUBLE_EQ(remap.percentAt(big_t + len + 1), q);
        double prev = remap.percentAt(big_t);
        for (std::int64_t t = big_t; t <= big_t + len; t += 7 * k_ms + 3) {
            double const s = remap.percentAt(t);
            if (q > p) {
                EXPECT_GE(s, prev) << t;
            } else {
                EXPECT_LE(s, prev) << t;
            }
            prev = s;
        }
    }
}

TEST(TimeRemapTest, ARampsVideoSpanLiesBetweenItsEndSpeedsSpans) {
    std::int64_t const big_t = k_from + 500 * k_ms;
    std::int64_t const len = 300 * k_ms;
    for (auto const [p, q] : {std::pair{100, 25}, std::pair{25, 100}, std::pair{5, 400}}) {
        TimeRemap const remap({{big_t, q, len}}, k_from, p);
        std::int64_t const span = remap.videoNsAt(big_t + len) - remap.videoNsAt(big_t);
        EXPECT_GE(span, (len * 100 / std::max(p, q)) - 1);
        EXPECT_LE(span, (len * 100 / std::min(p, q)) + 1);
    }
}

TEST(TimeRemapTest, AfterARampVideoTimeRunsAtTheKeysSpeedFromTheRampsEnd) {
    std::int64_t const big_t = k_from + 500 * k_ms;
    std::int64_t const len = 300 * k_ms;
    TimeRemap const remap({{big_t, 25, len}}, k_from, 100);
    std::int64_t const end = big_t + len;
    std::int64_t const v_end = remap.videoNsAt(end);
    EXPECT_LE(remap.videoNsAt(end - 1), v_end);
    for (std::int64_t const t : {end, end + 1, end + 3, end + 50 * k_ms}) {
        EXPECT_EQ(remap.videoNsAt(t), v_end + floorDiv((t - end) * 100, 25)) << t;
    }
    for (std::int64_t const v : {v_end, v_end + 1, v_end + 9}) {
        EXPECT_EQ(remap.recordingNsAt(v), end + ((v - v_end) * 25 / 100)) << v;
    }
}

TEST(TimeRemapTest, SlowingDownAndSpeedingUpOverTheSameRampTakeTheSameVideoTime) {
    std::int64_t const big_t = k_from + 500 * k_ms;
    std::int64_t const len = 300 * k_ms;
    TimeRemap const down({{big_t, 25, len}}, k_from, 100);
    TimeRemap const up({{big_t, 100, len}}, k_from, 25);
    std::int64_t const down_span = down.videoNsAt(big_t + len) - down.videoNsAt(big_t);
    std::int64_t const up_span = up.videoNsAt(big_t + len) - up.videoNsAt(big_t);
    EXPECT_NEAR(static_cast<double>(down_span), static_cast<double>(up_span), 1.0);
}

TEST(TimeRemapTest, ARampsVideoSpanMatchesAFineMidpointSum) {
    std::int64_t const big_t = k_from + 500 * k_ms;
    std::int64_t const len = 300 * k_ms;
    std::vector<SpeedKey> const keys = {{big_t, 25, len}};
    TimeRemap const remap(keys, k_from, 100);
    constexpr std::int64_t k_step = 1'000;
    double reference = 0.0;
    for (std::int64_t t = big_t; t < big_t + len; t += k_step) {
        reference +=
            static_cast<double>(k_step) * 100.0 / speedPercentAt(keys, 100, t + (k_step / 2));
    }
    std::int64_t const span = remap.videoNsAt(big_t + len) - remap.videoNsAt(big_t);
    EXPECT_NEAR(static_cast<double>(span), reference, 1'000.0);
}

TEST(TimeRemapTest, ARampThatFromFallsInsideStartsAtTheSpeedAtFrom) {
    std::int64_t const big_t = k_from - 100 * k_ms;
    std::int64_t const len = 300 * k_ms;
    TimeRemap const remap({{big_t, 25, len}}, k_from, 100);
    double const s_from = remap.percentAt(k_from);
    EXPECT_LT(s_from, 100.0);
    EXPECT_GT(s_from, 25.0);
    EXPECT_EQ(remap.videoNsAt(k_from), 0);
    EXPECT_EQ(remap.recordingNsAt(0), k_from);
    for (std::int64_t const t : {k_from - 1, k_from - 1'000, k_from - 50 * k_ms}) {
        auto const expected =
            static_cast<std::int64_t>(std::floor(static_cast<double>(t - k_from) * 100.0 / s_from));
        EXPECT_NEAR(static_cast<double>(remap.videoNsAt(t)), static_cast<double>(expected), 1.0)
            << t;
        EXPECT_LT(remap.videoNsAt(t), 0) << t;
    }
    std::int64_t const end = big_t + len;
    std::int64_t const span = remap.videoNsAt(end);
    EXPECT_GE(span, ((end - k_from) * 100 / 100) - 1);
    EXPECT_LE(span, ((end - k_from) * 100 / 25) + 1);
    std::int64_t const v_end = remap.videoNsAt(end);
    EXPECT_EQ(remap.videoNsAt(end + 1), v_end + floorDiv(100, 25));
}

TEST(TimeRemapTest, TwoRampsMeetingExactlyAreContinuous) {
    std::int64_t const t1 = k_from + 500 * k_ms;
    std::int64_t const len1 = 300 * k_ms;
    std::int64_t const t2 = t1 + len1;
    std::int64_t const len2 = 200 * k_ms;
    TimeRemap const remap({{t1, 25, len1}, {t2, 200, len2}}, k_from, 50);
    EXPECT_DOUBLE_EQ(remap.percentAt(t1), 50.0);
    EXPECT_DOUBLE_EQ(remap.percentAt(t2), 25.0);
    EXPECT_DOUBLE_EQ(remap.percentAt(t2 + (len2 / 2)), (25.0 + 200.0) / 2.0);
    EXPECT_DOUBLE_EQ(remap.percentAt(t2 + len2), 200.0);
    EXPECT_NEAR(remap.percentAt(t2 - 1), 25.0, 1e-6);
    std::int64_t const s1 = remap.videoNsAt(t2) - remap.videoNsAt(t1);
    std::int64_t const s2 = remap.videoNsAt(t2 + len2) - remap.videoNsAt(t2);
    EXPECT_GE(s1, (len1 * 100 / 50) - 1);
    EXPECT_LE(s1, (len1 * 100 / 25) + 1);
    EXPECT_GE(s2, (len2 * 100 / 200) - 1);
    EXPECT_LE(s2, (len2 * 100 / 25) + 1);
    for (std::int64_t const t : {t2 - 1, t2, t2 + 1}) {
        EXPECT_LE(remap.videoNsAt(t - 1), remap.videoNsAt(t)) << t;
    }
}

TEST(TimeRemapTest, SpeedPercentAtMatchesPercentAtForEveryClassAndAnyFrom) {
    for (RemapCase const& c : allClasses()) {
        for (std::int64_t const from : {k_from, std::int64_t{0}, k_from + 650 * k_ms}) {
            TimeRemap const remap(c.keys, from, c.base);
            for (std::int64_t t = k_from - 200 * k_ms; t <= k_from + 1'200 * k_ms;
                 t += 13 * k_ms + 1) {
                EXPECT_DOUBLE_EQ(speedPercentAt(c.keys, c.base, t), remap.percentAt(t)) << t;
            }
        }
    }
}

TEST(TimeRemapTest, VideoAndRecordingTimeAreNonDecreasingAndRecordingNeverOvershoots) {
    std::mt19937_64 rng(0x5eed);
    for (RemapCase const& c : allClasses()) {
        TimeRemap const remap(c.keys, k_from, c.base);
        std::uniform_int_distribution<std::int64_t> t_dist(k_from - 100 * k_ms,
                                                           k_from + 1'500 * k_ms);
        std::vector<std::int64_t> ts(400);
        for (std::int64_t& t : ts) {
            t = t_dist(rng);
        }
        std::ranges::sort(ts);
        for (std::size_t i = 1; i < ts.size(); ++i) {
            EXPECT_LE(remap.videoNsAt(ts[i - 1]), remap.videoNsAt(ts[i])) << ts[i];
        }
        std::uniform_int_distribution<std::int64_t> v_dist(0, 6'000 * k_ms);
        std::vector<std::int64_t> vs(400);
        for (std::int64_t& v : vs) {
            v = v_dist(rng);
        }
        vs.push_back(0);
        std::ranges::sort(vs);
        for (std::size_t i = 0; i < vs.size(); ++i) {
            if (i > 0) {
                EXPECT_LE(remap.recordingNsAt(vs[i - 1]), remap.recordingNsAt(vs[i])) << vs[i];
            }
            EXPECT_LE(remap.videoNsAt(remap.recordingNsAt(vs[i])), vs[i]) << vs[i];
        }
    }
}

TEST(TimeRemapTest, RecordingOfVideoIsJustBelowTheTimeOnAConstantStretch) {
    std::int64_t const big_t = k_from + 500 * k_ms;
    TimeRemap const remap({{big_t, 400, 0}}, k_from, 5);
    for (std::int64_t const t :
         {k_from, k_from + 1, k_from + 777, big_t - 3, big_t, big_t + 1, big_t + 12'345}) {
        double const s = remap.percentAt(t);
        std::int64_t const back = remap.recordingNsAt(remap.videoNsAt(t));
        EXPECT_LE(back, t) << t;
        EXPECT_LE(static_cast<double>(t - back), std::ceil(s / 100.0)) << t;
    }
}

TEST(TimeRemapTest, ACopyMapsLikeTheOriginal) {
    TimeRemap const original({{k_from + 500 * k_ms, 25, 300 * k_ms}}, k_from, 100);
    TimeRemap const copy = original;
    for (std::int64_t const t : {k_from - 1, k_from + 600 * k_ms, k_from + 900 * k_ms}) {
        EXPECT_EQ(copy.videoNsAt(t), original.videoNsAt(t));
        EXPECT_DOUBLE_EQ(copy.percentAt(t), original.percentAt(t));
    }
    EXPECT_EQ(copy.recordingNsAt(123'456'789), original.recordingNsAt(123'456'789));
    EXPECT_EQ(copy.fromNs(), original.fromNs());
}

}  // namespace
}  // namespace unbound::replay
