/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/input_lead.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_tick = k_physics_tick_ns;

RoundTripNs rt(double srtt_ns, double rttvar_ns) { return RoundTripNs{srtt_ns, rttvar_ns}; }

// --- nextRoundTripNs ---

TEST(NextRoundTripNs, FirstSampleIsTheSrttWithZeroVariance) {
    for (std::int64_t const s : {std::int64_t{0}, k_tick, std::int64_t{1'000'000'000}}) {
        RoundTripNs const r = nextRoundTripNs(std::nullopt, s);
        EXPECT_DOUBLE_EQ(r.srtt_ns, static_cast<double>(s));
        EXPECT_DOUBLE_EQ(r.rttvar_ns, 0.0);
    }
}

TEST(NextRoundTripNs, BlendsSrttAndVarianceAgainstThePreviousSrtt) {
    RoundTripNs const r = nextRoundTripNs(rt(100.0 * k_ms, 0.0), 140 * k_ms);
    EXPECT_DOUBLE_EQ(r.srtt_ns, 105.0 * k_ms);
    EXPECT_DOUBLE_EQ(r.rttvar_ns, 10.0 * k_ms);
}

TEST(NextRoundTripNs, VarianceUsesTheOldSrttAndDecaysThePreviousVariance) {
    RoundTripNs const r = nextRoundTripNs(rt(100.0 * k_ms, 8.0 * k_ms), 60 * k_ms);
    EXPECT_DOUBLE_EQ(r.srtt_ns, 0.875 * 100.0 * k_ms + 0.125 * 60.0 * k_ms);
    EXPECT_DOUBLE_EQ(r.rttvar_ns, 0.75 * 8.0 * k_ms + 0.25 * 40.0 * k_ms);
}

TEST(NextRoundTripNs, ConstantSampleFixesSrttAndDrivesVarianceDown) {
    RoundTripNs r = rt(50.0 * k_ms, 20.0 * k_ms);
    for (int i = 0; i < 50; ++i) {
        RoundTripNs const next = nextRoundTripNs(r, 50 * k_ms);
        EXPECT_DOUBLE_EQ(next.srtt_ns, 50.0 * k_ms);
        if (r.rttvar_ns > 0.0) EXPECT_LT(next.rttvar_ns, r.rttvar_ns);
        r = next;
    }
    EXPECT_LT(r.rttvar_ns, 1.0 * k_ms);
}

// --- leadMarginTicks ---

TEST(LeadMarginTicks, BoundaryRows) {
    double const t = static_cast<double>(k_tick);
    EXPECT_EQ(leadMarginTicks(rt(0, 0.0)), k_min_lead_margin_ticks);
    EXPECT_EQ(leadMarginTicks(rt(0, t / 2)), k_min_lead_margin_ticks);  // 1 before the clamp
    EXPECT_EQ(leadMarginTicks(rt(0, t)), 2);
    EXPECT_EQ(leadMarginTicks(rt(0, t + 1)), 3);
    EXPECT_EQ(leadMarginTicks(rt(0, 1e18)), k_max_lead_margin_ticks);
}

TEST(LeadMarginTicks, PlanRowsAtTheTenMsTick) {
    if (k_tick != 10 * k_ms) GTEST_SKIP() << "rows are stated for a 10 ms tick";
    EXPECT_EQ(leadMarginTicks(rt(0, 5.0 * k_ms)), 2);
    EXPECT_EQ(leadMarginTicks(rt(0, 10.0 * k_ms)), 2);
    EXPECT_EQ(leadMarginTicks(rt(0, 10.0 * k_ms + 1)), 3);
    EXPECT_EQ(leadMarginTicks(rt(0, 25.0 * k_ms)), 5);
    EXPECT_EQ(leadMarginTicks(rt(0, 25.0 * k_ms + 1)),
              std::min<std::int64_t>(6, k_max_lead_margin_ticks));
    EXPECT_EQ(leadMarginTicks(rt(0, 30.0 * k_ms)),
              std::min<std::int64_t>(6, k_max_lead_margin_ticks));
}

TEST(LeadMarginTicks, NonDecreasingAndWithinTheClampOverASweep) {
    std::int64_t prev = leadMarginTicks(rt(0, 0.0));
    for (std::int64_t v = 0; v <= 50 * k_tick; v += k_tick / 7 + 1) {
        std::int64_t const m = leadMarginTicks(rt(0, static_cast<double>(v)));
        EXPECT_GE(m, prev) << v;
        EXPECT_GE(m, k_min_lead_margin_ticks);
        EXPECT_LE(m, k_max_lead_margin_ticks);
        prev = m;
    }
}

// --- stampTicksAfterSnapshot ---

TEST(StampTicksAfterSnapshot, NoSampleGivesInitialLead) {
    EXPECT_EQ(stampTicksAfterSnapshot(std::nullopt), k_initial_lead_ticks);
}

TEST(StampTicksAfterSnapshot, RoundTripRoundsUpToWholeTicksOnce) {
    EXPECT_EQ(stampTicksAfterSnapshot(rt(0.0, 0.0)), 2);
    EXPECT_EQ(stampTicksAfterSnapshot(rt(1.0, 0.0)), 3);
    for (std::int64_t const k : {1, 10, 37}) {
        double const exact = static_cast<double>(k * k_tick);
        EXPECT_EQ(stampTicksAfterSnapshot(rt(exact, 0.0)), k + 2) << k;
        EXPECT_EQ(stampTicksAfterSnapshot(rt(exact + 1.0, 0.0)), k + 3) << k;
    }
}

TEST(StampTicksAfterSnapshot, IsCappedAtTwiceTheLeadCap) {
    double const t = static_cast<double>(k_tick);
    EXPECT_EQ(stampTicksAfterSnapshot(rt(38 * t, 0.0)), 2 * k_lead_cap_ticks);
    EXPECT_EQ(stampTicksAfterSnapshot(rt(38 * t + 1.0, 0.0)), 2 * k_lead_cap_ticks);
    EXPECT_EQ(stampTicksAfterSnapshot(rt(1e18, 0.0)), 2 * k_lead_cap_ticks);
}

// ISSUE 26-12-12-04 input_lead tests carry inline comments and margin-factor literals
TEST(StampTicksAfterSnapshot, VarianceWidensTheMargin) {
    double const t = static_cast<double>(k_tick);
    RoundTripNs const jittery = rt(0.0, 2 * t);  // margin 4
    ASSERT_EQ(leadMarginTicks(jittery), 4);
    EXPECT_EQ(stampTicksAfterSnapshot(rt(10 * t, 2 * t)), 14);
    EXPECT_EQ(stampTicksAfterSnapshot(rt(36 * t, 2 * t)), 2 * k_lead_cap_ticks);
    EXPECT_EQ(stampTicksAfterSnapshot(rt(35 * t + 1.0, 2 * t)), 2 * k_lead_cap_ticks);
}

TEST(StampTicksAfterSnapshot, RelationsOverASweep) {
    double const t = static_cast<double>(k_tick);
    for (std::int64_t s = 0; s <= 60 * k_tick; s += k_tick / 3 + 1) {
        std::int64_t prev_in_var = -1;
        for (double v = 0.0; v <= 8 * t; v += t / 4 + 1) {
            RoundTripNs const r = rt(static_cast<double>(s), v);
            std::int64_t const lead = stampTicksAfterSnapshot(r);
            EXPECT_GE(lead, k_min_lead_margin_ticks);
            EXPECT_LE(lead, 2 * k_lead_cap_ticks);
            EXPECT_GE(lead, prev_in_var) << s << " " << v;
            prev_in_var = lead;
            if (s + 1 <= 60 * k_tick) {
                EXPECT_LE(lead,
                          stampTicksAfterSnapshot(rt(static_cast<double>(s + k_tick / 3 + 1), v)));
            }
            std::int64_t const m = leadMarginTicks(r);
            std::int64_t const uncapped = (s + k_tick - 1) / k_tick + m;
            if (uncapped <= 2 * k_lead_cap_ticks) EXPECT_GE(lead * k_tick, s + m * k_tick);
            if (s <= 2 * k_lead_cap_ticks * k_tick) EXPECT_GE(lead * k_tick, s);
        }
    }
}

TEST(StampTicksAfterSnapshot, FallsShortOfTheRoundTripPastTwiceTheCap) {
    double const r = static_cast<double>((2 * k_lead_cap_ticks + 5) * k_tick);
    EXPECT_LT(stampTicksAfterSnapshot(rt(r, 0.0)) * k_tick, static_cast<std::int64_t>(r));
}

// --- anchoredLeadTargetNs ---

constexpr std::int64_t k_snap = 1'000 * k_tick;

TEST(AnchoredLeadTargetNs, TargetBelowTheFloorIsRaisedToIt) {
    std::int64_t const floor = k_snap + 5 * k_tick;
    EXPECT_EQ(anchoredLeadTargetNs(k_snap, k_snap, 5), floor);
    EXPECT_EQ(anchoredLeadTargetNs(floor - 1, k_snap, 5), floor);
    EXPECT_EQ(anchoredLeadTargetNs(floor, k_snap, 5), floor);
}

TEST(AnchoredLeadTargetNs, TargetBetweenFloorAndCeilingIsKept) {
    std::int64_t const ceiling = k_snap + k_max_lead_ticks * k_tick;
    for (std::int64_t t = k_snap + 5 * k_tick; t <= ceiling; t += k_tick / 3 + 1) {
        EXPECT_EQ(anchoredLeadTargetNs(t, k_snap, 5), t);
    }
    EXPECT_EQ(anchoredLeadTargetNs(ceiling, k_snap, 5), ceiling);
}

TEST(AnchoredLeadTargetNs, TargetAboveTheCeilingIsLoweredToIt) {
    std::int64_t const ceiling = k_snap + k_max_lead_ticks * k_tick;
    EXPECT_EQ(anchoredLeadTargetNs(ceiling + 1, k_snap, 5), ceiling);
    EXPECT_EQ(anchoredLeadTargetNs(ceiling + 100 * k_tick, k_snap, 5), ceiling);
}

TEST(AnchoredLeadTargetNs, StampAboveTheMaxLeadPinsTheTarget) {
    std::int64_t const s = k_max_lead_ticks + 4;
    std::int64_t const pinned = k_snap + s * k_tick;
    EXPECT_EQ(anchoredLeadTargetNs(k_snap, k_snap, s), pinned);
    EXPECT_EQ(anchoredLeadTargetNs(pinned, k_snap, s), pinned);
    EXPECT_EQ(anchoredLeadTargetNs(pinned + 50 * k_tick, k_snap, s), pinned);
}

TEST(AnchoredLeadTargetNs, TheLatestSnapshotAndTheLongestStampBoundAnyTarget) {
    constexpr std::int64_t k_latest = std::int64_t{1} << 62;
    constexpr std::int64_t k_stamp = 2 * k_lead_cap_ticks;
    static_assert(k_stamp >= k_max_lead_ticks);
    for (std::int64_t const target : {std::numeric_limits<std::int64_t>::min(), std::int64_t{0},
                                      std::numeric_limits<std::int64_t>::max()}) {
        EXPECT_EQ(anchoredLeadTargetNs(target, k_latest, k_stamp), k_latest + k_stamp * k_tick)
            << target;
    }
}

}  // namespace
}  // namespace unbound
