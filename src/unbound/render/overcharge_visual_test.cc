#include "src/unbound/render/overcharge_visual.hpp"

#include <gtest/gtest.h>

#include "src/unbound/core/units.hpp"
#include "src/unbound/render/visuals.hpp"
#include "unbound/common/suit/suit_type.hpp"

// overchargeBlinkOn (PLAN-overcharge-visuals): isOvercharged(state) gated to the odd half-period
// of the shield-regen blink's own clock, so the two indicators are never lit on the same tick.

namespace unbound::render {
namespace {

// k_overcharge_color's own doc (PLAN-night2-color-redesign): "derived from world/
// projectile_palette.hpp's k_shock_hue -- one literal for 'shock/overcharge' everywhere, never a
// second one here." Asserts the documented derivation formula itself, not a pinned byte triple.
TEST(OverchargeColorTest, DerivedFromTheSharedShockHueRatherThanASecondLiteral) {
    EXPECT_EQ(k_overcharge_color[0], static_cast<std::uint8_t>(k_shock_hue.r * 255.0f + 0.5f));
    EXPECT_EQ(k_overcharge_color[1], static_cast<std::uint8_t>(k_shock_hue.g * 255.0f + 0.5f));
    EXPECT_EQ(k_overcharge_color[2], static_cast<std::uint8_t>(k_shock_hue.b * 255.0f + 0.5f));
}

TEST(OverchargeVisualTest, NotOverchargedIsAlwaysFalseRegardlessOfTimestamp) {
    PlayerState state;
    state.overcharge_remaining_ns = 0 * ns;
    for (std::int64_t const ns_value :
         {std::int64_t{0}, k_shield_blink_half_period_ns, 2 * k_shield_blink_half_period_ns,
          k_shield_blink_half_period_ns / 2, 7 * k_shield_blink_half_period_ns + 1}) {
        state.timestamp = tickFromNanos(ns_value);
        EXPECT_FALSE(overchargeBlinkOn(state)) << "ns=" << ns_value;
    }
}

TEST(OverchargeVisualTest, OverchargedAtTimestampZeroIsOffTheEvenHalfPeriod) {
    PlayerState state;
    state.overcharge_remaining_ns = 1'000'000 * ns;
    state.timestamp = tickFromNanos(0);
    EXPECT_FALSE(overchargeBlinkOn(state));
}

TEST(OverchargeVisualTest, OverchargedBlinksOnExactlyTheOddHalfPeriods) {
    PlayerState state;
    state.overcharge_remaining_ns = 1'000'000 * ns;

    state.timestamp = tickFromNanos(k_shield_blink_half_period_ns);  // n=1, odd
    EXPECT_TRUE(overchargeBlinkOn(state));

    state.timestamp = tickFromNanos(2 * k_shield_blink_half_period_ns);  // n=2, even
    EXPECT_FALSE(overchargeBlinkOn(state));

    state.timestamp = tickFromNanos(3 * k_shield_blink_half_period_ns);  // n=3, odd
    EXPECT_TRUE(overchargeBlinkOn(state));

    state.timestamp = tickFromNanos(k_shield_blink_half_period_ns +
                                    k_shield_blink_half_period_ns / 2);  // mid-odd-window
    EXPECT_TRUE(overchargeBlinkOn(state));
}

// The whole point of the opposite-half-period design: an agent that is regenerating shield AND
// overcharged (both gates open) must never show both the shield's blink-on and the overcharge's
// blink-on for the same tick, across a full second of 10ms ticks (100 ticks, PlayerState's own
// tick cadence).
TEST(OverchargeVisualTest, NeverCoincidesWithTheShieldBlinkPhaseAcross100ConsecutiveTicks) {
    PlayerState state;
    state.overcharge_remaining_ns = 1'000'000'000 * ns;
    state.shield = 1;
    state.last_damage = std::nullopt;
    for (int tick = 0; tick < 100; ++tick) {
        state.timestamp = tickFromNanos(tick * k_physics_tick_ns);
        bool const shield_phase_on =
            (toNanos(state.timestamp) / k_shield_blink_half_period_ns) % 2 == 0;
        EXPECT_FALSE(overchargeBlinkOn(state) && shield_phase_on) << "tick=" << tick;
    }
}

// The last tick still counted as overcharged (overcharge_remaining_ns still positive, however
// briefly) still blinks on an odd half-period; the very next tick, once it has decayed to exactly
// 0 (isOvercharged now false), the indicator turns off immediately -- no one-tick lag either way.
TEST(OverchargeVisualTest, LastOverchargedTickBlinksOddWindowFirstTickAfterExpiryDoesNot) {
    PlayerState state;
    state.timestamp = tickFromNanos(k_shield_blink_half_period_ns);  // n=1, odd half-period

    state.overcharge_remaining_ns = 1 * ns;  // still overcharged, however briefly
    EXPECT_TRUE(overchargeBlinkOn(state));

    state.overcharge_remaining_ns = 0 * ns;  // decayed to exactly 0: isOvercharged now false
    EXPECT_FALSE(overchargeBlinkOn(state));
}

// One nanosecond before an odd-half-period boundary is still inside the preceding EVEN
// half-period -- the indicator must not fire one tick early.
TEST(OverchargeVisualTest, OneNanosecondBeforeAnOddBoundaryIsStillOff) {
    PlayerState state;
    state.overcharge_remaining_ns = 1'000'000 * ns;
    state.timestamp = tickFromNanos(k_shield_blink_half_period_ns - 1);  // n=0, even
    EXPECT_FALSE(overchargeBlinkOn(state));
}

// Far into simulated time (billions of half-periods, still well inside int64 nanoseconds' range,
// ~9.2e18): the odd/even parity rule keeps holding exactly, with no overflow-induced drift.
TEST(OverchargeVisualTest, ParityHoldsAtALargeTimestampWithNoOverflowOrDrift) {
    PlayerState state;
    state.overcharge_remaining_ns = 1'000'000 * ns;
    // Odd; the resulting timestamp is ~4.5e17 ns (~14 years of sim time), far below int64's range.
    constexpr std::int64_t k_large_odd_multiplier = 3'000'000'001;

    state.timestamp = tickFromNanos(k_large_odd_multiplier * k_shield_blink_half_period_ns);
    EXPECT_TRUE(overchargeBlinkOn(state));

    state.timestamp = tickFromNanos((k_large_odd_multiplier + 1) * k_shield_blink_half_period_ns);
    EXPECT_FALSE(overchargeBlinkOn(state));
}

// overchargeBlinkOn's own \detail states an "iff" over isOvercharged(state) and state.timestamp
// alone -- every other field of PlayerState (shield, armor, energy, suit, last_damage, grapple,
// ...) must be irrelevant to the result, including the shield fields the shield-regen blink itself
// reads.
TEST(OverchargeVisualTest, ResultDependsOnlyOnOverchargeAndTimestampNotOnAnyOtherField) {
    PlayerState baseline;
    baseline.overcharge_remaining_ns = 1'000'000 * ns;
    baseline.timestamp = tickFromNanos(k_shield_blink_half_period_ns);  // odd -> on
    ASSERT_TRUE(overchargeBlinkOn(baseline));

    PlayerState varied = baseline;
    varied.shield = 0;
    varied.armor = 0;
    varied.energy = -500;
    varied.last_damage = baseline.timestamp;
    varied.suit_type = suit::SuitType::k_heavy;
    varied.grapple_target = GrappleTargetKind::k_agent;
    EXPECT_TRUE(overchargeBlinkOn(varied));
}

}  // namespace
}  // namespace unbound::render
