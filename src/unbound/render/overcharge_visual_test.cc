#include "src/unbound/render/overcharge_visual.hpp"

#include <gtest/gtest.h>

#include "src/unbound/core/units.hpp"
#include "src/unbound/render/visuals.hpp"

// overchargeBlinkOn (PLAN-overcharge-visuals): isOvercharged(state) gated to the odd half-period
// of the shield-regen blink's own clock, so the two indicators are never lit on the same tick.

namespace unbound::render {
namespace {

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
    constexpr std::int64_t k_tick_ns = 10'000'000;
    for (int tick = 0; tick < 100; ++tick) {
        state.timestamp = tickFromNanos(tick * k_tick_ns);
        bool const shield_phase_on =
            (toNanos(state.timestamp) / k_shield_blink_half_period_ns) % 2 == 0;
        EXPECT_FALSE(overchargeBlinkOn(state) && shield_phase_on) << "tick=" << tick;
    }
}

}  // namespace
}  // namespace unbound::render
