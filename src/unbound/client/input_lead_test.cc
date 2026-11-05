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

}  // namespace
}  // namespace unbound
