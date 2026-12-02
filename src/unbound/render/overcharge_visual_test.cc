/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/overcharge_visual.hpp"

#include <gtest/gtest.h>

#include "src/unbound/render/visuals.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"

// overchargeBlinkOn: the caller's overcharged flag gated to the odd half-period of the shield-regen
// blink's own clock, so the two indicators are never lit on the same tick.

namespace unbound::render {
namespace {

// k_overcharge_color's own doc: exactly k_shock_hue, never a second literal.
// ISSUE 26-09-20-14 Define overcharge same-tick rule and fix visual test tautology
TEST(OverchargeColorTest, IsTheSharedShockHue) { EXPECT_EQ(k_overcharge_color, k_shock_hue); }

TEST(OverchargeVisualTest, NotOverchargedIsAlwaysFalseRegardlessOfTimestamp) {
    TickPoint now = tickFromNanos(0);
    bool const overcharged = false;
    for (std::int64_t const ns_value :
         {std::int64_t{0}, k_shield_blink_half_period_ns, 2 * k_shield_blink_half_period_ns,
          k_shield_blink_half_period_ns / 2, 7 * k_shield_blink_half_period_ns + 1,
          std::int64_t{3'000'000'001} * k_shield_blink_half_period_ns,
          std::int64_t{3'000'000'002} * k_shield_blink_half_period_ns}) {
        now = tickFromNanos(ns_value);
        EXPECT_FALSE(overchargeBlinkOn(overcharged, now)) << "ns=" << ns_value;
    }
}

TEST(OverchargeVisualTest, OverchargedAtTimestampZeroIsOffTheEvenHalfPeriod) {
    TickPoint now = tickFromNanos(0);
    bool const overcharged = true;
    now = tickFromNanos(0);
    EXPECT_FALSE(overchargeBlinkOn(overcharged, now));
}

TEST(OverchargeVisualTest, OverchargedBlinksOnExactlyTheOddHalfPeriods) {
    TickPoint now = tickFromNanos(0);
    bool const overcharged = true;

    now = tickFromNanos(k_shield_blink_half_period_ns);  // n=1, odd
    EXPECT_TRUE(overchargeBlinkOn(overcharged, now));

    now = tickFromNanos(2 * k_shield_blink_half_period_ns);  // n=2, even
    EXPECT_FALSE(overchargeBlinkOn(overcharged, now));

    now = tickFromNanos(3 * k_shield_blink_half_period_ns);  // n=3, odd
    EXPECT_TRUE(overchargeBlinkOn(overcharged, now));

    now = tickFromNanos(k_shield_blink_half_period_ns +
                        k_shield_blink_half_period_ns / 2);  // mid-odd-window
    EXPECT_TRUE(overchargeBlinkOn(overcharged, now));
}

// The whole point of the opposite-half-period design: an agent that is regenerating shield AND
// overcharged (both gates open) must never show both the shield's blink-on and the overcharge's
// blink-on for the same tick, across a full second of 10ms ticks (100 ticks, the sim's own tick
// cadence).
TEST(OverchargeVisualTest, NeverCoincidesWithTheShieldBlinkPhaseAcross100ConsecutiveTicks) {
    TickPoint now = tickFromNanos(0);
    bool const overcharged = true;
    for (int tick = 0; tick < 100; ++tick) {
        now = tickFromNanos(tick * k_physics_tick_ns);
        bool const shield_phase_on = (toNanos(now) / k_shield_blink_half_period_ns) % 2 == 0;
        EXPECT_FALSE(overchargeBlinkOn(overcharged, now) && shield_phase_on) << "tick=" << tick;
    }
}

// In the same odd half-period, the overcharged flag alone decides: on while overcharged, off the
// moment the caller's isOvercharged turns false -- no one-tick lag either way.
TEST(OverchargeVisualTest, LastOverchargedTickBlinksOddWindowFirstTickAfterExpiryDoesNot) {
    TickPoint now = tickFromNanos(0);
    now = tickFromNanos(k_shield_blink_half_period_ns);  // n=1, odd half-period

    EXPECT_TRUE(overchargeBlinkOn(true, now));
    EXPECT_FALSE(overchargeBlinkOn(false, now));
}

// One nanosecond before an odd-half-period boundary is still inside the preceding EVEN
// half-period -- the indicator must not fire one tick early.
TEST(OverchargeVisualTest, OneNanosecondBeforeAnOddBoundaryIsStillOff) {
    TickPoint now = tickFromNanos(0);
    bool const overcharged = true;
    now = tickFromNanos(k_shield_blink_half_period_ns - 1);  // n=0, even
    EXPECT_FALSE(overchargeBlinkOn(overcharged, now));
}

// Far into simulated time (billions of half-periods, still well inside int64 nanoseconds' range,
// ~9.2e18): the odd/even parity rule keeps holding exactly, with no overflow-induced drift.
TEST(OverchargeVisualTest, ParityHoldsAtALargeTimestampWithNoOverflowOrDrift) {
    TickPoint now = tickFromNanos(0);
    bool const overcharged = true;
    // Odd; the resulting timestamp is ~4.5e17 ns (~14 years of sim time), far below int64's range.
    constexpr std::int64_t k_large_odd_multiplier = 3'000'000'001;

    now = tickFromNanos(k_large_odd_multiplier * k_shield_blink_half_period_ns);
    EXPECT_TRUE(overchargeBlinkOn(overcharged, now));

    now = tickFromNanos((k_large_odd_multiplier + 1) * k_shield_blink_half_period_ns);
    EXPECT_FALSE(overchargeBlinkOn(overcharged, now));
}

}  // namespace
}  // namespace unbound::render
