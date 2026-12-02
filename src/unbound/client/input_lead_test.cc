/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/input_lead.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_ms = 1'000'000;

TEST(NextRttEwmaNs, NoSampleYetReturnsTheSample) {
    EXPECT_DOUBLE_EQ(nextRttEwmaNs(-1.0, 40 * k_ms), 40.0 * k_ms);
}

TEST(NextRttEwmaNs, BlendsAnEighthOfTheSample) {
    EXPECT_DOUBLE_EQ(nextRttEwmaNs(80.0 * k_ms, 40 * k_ms), 75.0 * k_ms);
}

TEST(NextRttEwmaNs, ConstantSampleIsAFixedPoint) {
    double const ewma = 55.0 * k_ms;
    EXPECT_DOUBLE_EQ(nextRttEwmaNs(ewma, 55 * k_ms), ewma);
}

TEST(InputLeadTicks, NoSampleGivesInitialLead) {
    EXPECT_EQ(inputLeadTicks(-1.0), k_initial_lead_ticks);
}

TEST(InputLeadTicks, ZeroRoundTripGivesMarginClampedToMin) {
    EXPECT_EQ(inputLeadTicks(0.0),
              std::clamp(k_lead_margin_ticks, k_min_lead_ticks, k_lead_cap_ticks));
}

// Half the round trip rounded up to whole ticks: exactly on a tick boundary, then half a
// millisecond past it.
TEST(InputLeadTicks, HalfRoundTripRoundsUpToWholeTicks) {
    std::int64_t const on = 6 * k_physics_tick_ns;  // half = 3 ticks exactly
    EXPECT_EQ(inputLeadTicks(static_cast<double>(on)), 3 + k_lead_margin_ticks);
    EXPECT_EQ(inputLeadTicks(static_cast<double>(on + k_ms)), 4 + k_lead_margin_ticks);
}

TEST(InputLeadTicks, LongRoundTripIsCapped) {
    EXPECT_EQ(inputLeadTicks(1000.0 * k_ms), k_lead_cap_ticks);
}

TEST(InputLeadTicks, MonotonicAndBoundedOverASweep) {
    std::int64_t prev = inputLeadTicks(0.0);
    for (std::int64_t ns = 0; ns <= 1000 * k_ms; ns += k_ms / 4) {
        std::int64_t const lead = inputLeadTicks(static_cast<double>(ns));
        EXPECT_GE(lead, prev) << ns;
        EXPECT_GE(lead, k_min_lead_ticks);
        EXPECT_LE(lead, k_lead_cap_ticks);
        prev = lead;
    }
}

constexpr std::int64_t k_tick = k_physics_tick_ns;
/// The plan's sweep: 0 to 2·(cap + 5) ticks in 1 ms steps, past the lead cap.
constexpr std::int64_t k_sweep_end_ns = 2 * (k_lead_cap_ticks + 5) * k_tick;

double asNs(std::int64_t ns) { return static_cast<double>(ns); }

TEST(SnapshotAgeTicks, NoSampleGivesZero) { EXPECT_EQ(snapshotAgeTicks(-1.0), 0); }

TEST(SnapshotAgeTicks, ZeroRoundTripGivesZero) { EXPECT_EQ(snapshotAgeTicks(0.0), 0); }

TEST(SnapshotAgeTicks, HalfRoundTripOnATickIsExactAndTwoNsPastRoundsUp) {
    std::int64_t const k = 3;
    EXPECT_EQ(snapshotAgeTicks(asNs(2 * k * k_tick)), k);
    EXPECT_EQ(snapshotAgeTicks(asNs(2 * k * k_tick + 2)), k + 1);
}

TEST(SnapshotAgeTicks, NonDecreasingAndUncappedOverASweep) {
    std::int64_t prev = snapshotAgeTicks(0.0);
    for (std::int64_t ns = 0; ns <= k_sweep_end_ns; ns += k_ms) {
        std::int64_t const age = snapshotAgeTicks(asNs(ns));
        EXPECT_GE(age, prev) << ns;
        prev = age;
    }
    EXPECT_GT(prev, k_lead_cap_ticks) << "the age is not capped";
}

TEST(InputLeadTicks, IsTheSnapshotAgePlusMarginClampedOverASweep) {
    for (std::int64_t ns = 0; ns <= k_sweep_end_ns; ns += k_ms) {
        EXPECT_EQ(inputLeadTicks(asNs(ns)),
                  std::clamp(snapshotAgeTicks(asNs(ns)) + k_lead_margin_ticks, k_min_lead_ticks,
                             k_lead_cap_ticks))
            << ns;
    }
}

TEST(StampTicksAfterSnapshot, NoSampleGivesInitialLead) {
    EXPECT_EQ(stampTicksAfterSnapshot(-1.0), k_initial_lead_ticks);
}

TEST(StampTicksAfterSnapshot, IsSnapshotAgePlusInputLeadOverASweep) {
    for (std::int64_t ns = 0; ns <= k_sweep_end_ns; ns += k_ms) {
        EXPECT_EQ(stampTicksAfterSnapshot(asNs(ns)),
                  snapshotAgeTicks(asNs(ns)) + inputLeadTicks(asNs(ns)))
            << ns;
    }
}

// The sweep's values are whole even ns, so the truncated round trip r equals the sample itself.
TEST(StampTicksAfterSnapshot, CoversTheRoundTripPlusMarginUpToTheMarginBound) {
    std::int64_t const bound = 2 * (k_lead_cap_ticks - k_lead_margin_ticks) * k_tick;
    for (std::int64_t ns = 0; ns <= bound; ns += k_ms) {
        EXPECT_GE(stampTicksAfterSnapshot(asNs(ns)) * k_tick, ns + k_lead_margin_ticks * k_tick)
            << ns;
    }
}

TEST(StampTicksAfterSnapshot, CoversTheRoundTripUpToTwiceTheCap) {
    std::int64_t const bound = 2 * k_lead_cap_ticks * k_tick;
    for (std::int64_t ns = 0; ns <= bound; ns += k_ms) {
        EXPECT_GE(stampTicksAfterSnapshot(asNs(ns)) * k_tick, ns) << ns;
    }
}

// An odd sample truncates to the even ns below it; the margin is promised against that.
TEST(StampTicksAfterSnapshot, OddSampleIsCoveredAgainstItsTruncatedRoundTrip) {
    std::int64_t const e = 2 * 3 * k_tick + 1;
    EXPECT_GE(stampTicksAfterSnapshot(asNs(e)) * k_tick, (e - 1) + k_lead_margin_ticks * k_tick);
}

TEST(StampTicksAfterSnapshot, FallsShortOfTheRoundTripPastTwiceTheCap) {
    std::int64_t const e = 2 * (k_lead_cap_ticks + 1) * k_tick;
    EXPECT_LT(stampTicksAfterSnapshot(asNs(e)) * k_tick, e);
}

TEST(StampTicksAfterSnapshot, NonDecreasingOverASweep) {
    std::int64_t prev = stampTicksAfterSnapshot(0.0);
    for (std::int64_t ns = 0; ns <= k_sweep_end_ns; ns += k_ms) {
        std::int64_t const stamp = stampTicksAfterSnapshot(asNs(ns));
        EXPECT_GE(stamp, prev) << ns;
        prev = stamp;
    }
}

}  // namespace
}  // namespace unbound
