/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/late_window.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_tick = k_physics_tick_ns;
constexpr std::int64_t k_window = k_action_late_window_ticks;
constexpr std::int64_t k_world = 3 * k_window + 7;

TickPoint atTicks(std::int64_t ticks) { return tickFromNanos(ticks * k_tick); }

TEST(ActionPastLateWindow, LatenessOfExactlyTheWindowIsPast) {
    EXPECT_TRUE(actionPastLateWindow(atTicks(k_world - k_window), atTicks(k_world)));
}

TEST(ActionPastLateWindow, OneTickLessLateIsNotPast) {
    EXPECT_FALSE(actionPastLateWindow(atTicks(k_world - k_window + 1), atTicks(k_world)));
}

TEST(ActionPastLateWindow, LaterThanTheWindowIsPast) {
    EXPECT_TRUE(actionPastLateWindow(atTicks(k_world - k_window - 1), atTicks(k_world)));
}

TEST(ActionPastLateWindow, ActionAtOrAfterTheWorldTickIsNotPast) {
    EXPECT_FALSE(actionPastLateWindow(atTicks(k_world), atTicks(k_world)));
    EXPECT_FALSE(actionPastLateWindow(atTicks(k_world + 5), atTicks(k_world)));
}

TEST(ActionPastLateWindow, ExtremeActionTicksDoNotOverflow) {
    TickPoint const world = atTicks(k_world);
    EXPECT_TRUE(
        actionPastLateWindow(tickFromNanos(std::numeric_limits<std::int64_t>::min()), world));
    EXPECT_FALSE(
        actionPastLateWindow(tickFromNanos(std::numeric_limits<std::int64_t>::max()), world));
}

TEST(ActionPastLateWindow, WorldZeroBoundaryLiesAtNegativeTicks) {
    EXPECT_TRUE(actionPastLateWindow(atTicks(-k_window), atTicks(0)));
    EXPECT_FALSE(actionPastLateWindow(atTicks(-k_window + 1), atTicks(0)));
}

TEST(ActionPastLateWindow, OneNanosecondInsideTheWindowIsNotPast) {
    EXPECT_FALSE(
        actionPastLateWindow(tickFromNanos((k_world - k_window) * k_tick + 1), atTicks(k_world)));
}

TEST(ActionPastLateWindow, IsUsableInConstantExpressions) {
    static_assert(actionPastLateWindow(tickFromNanos(0), tickFromNanos(k_window * k_tick)));
    static_assert(!actionPastLateWindow(tickFromNanos(1), tickFromNanos(k_window * k_tick)));
}

}  // namespace
}  // namespace unbound
