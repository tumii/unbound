/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/catch_up_clock.hpp"

#include <array>
#include <cstdint>

#include "gtest/gtest.h"
#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

NanosecondI64 const k_ms = 1'000'000 * ns;

// One lag of each caught-up class: small (below half the min window), mid (window 2 * lag), large
// (the max window), and exactly the largest caught-up lag.
std::array<NanosecondI64, 4> caughtUpLags() {
    return {k_catch_up_min_window / 2 - k_ms, (k_catch_up_min_window + k_catch_up_max_window) / 4,
            k_catch_up_max_window, k_catch_up_max_lag};
}

TEST(CatchUpWindow, IsTheMinWindowUpToHalfOfIt) {
    EXPECT_QUANTITY_EQ(catchUpWindow(-50 * k_ms), k_catch_up_min_window);
    EXPECT_QUANTITY_EQ(catchUpWindow(0 * ns), k_catch_up_min_window);
    EXPECT_QUANTITY_EQ(catchUpWindow(k_catch_up_min_window / 2 - k_ms), k_catch_up_min_window);
    EXPECT_QUANTITY_EQ(catchUpWindow(k_catch_up_min_window / 2), k_catch_up_min_window);
}

TEST(CatchUpWindow, IsTwiceTheLagBetweenTheBounds) {
    NanosecondI64 const mid = (k_catch_up_min_window + k_catch_up_max_window) / 4;
    EXPECT_QUANTITY_EQ(catchUpWindow(mid), 2 * mid);
    EXPECT_QUANTITY_EQ(catchUpWindow(k_catch_up_max_window / 2), k_catch_up_max_window);
}

TEST(CatchUpWindow, IsTheMaxWindowFromHalfOfItOn) {
    EXPECT_QUANTITY_EQ(catchUpWindow(k_catch_up_max_window / 2 + k_ms), k_catch_up_max_window);
    EXPECT_QUANTITY_EQ(catchUpWindow(k_catch_up_max_lag), k_catch_up_max_window);
    EXPECT_QUANTITY_EQ(catchUpWindow(2 * k_catch_up_max_lag), k_catch_up_max_window);
}

TEST(PresentedAge, IsZeroWhenFirstShownForACaughtUpLag) {
    for (NanosecondI64 const lag : caughtUpLags()) {
        EXPECT_QUANTITY_EQ(presentedAge(lag, 0 * ns), 0 * ns) << toNanos(lag);
    }
}

TEST(PresentedAge, IsTheTrueAgeFromTheWindowOn) {
    for (NanosecondI64 const lag : caughtUpLags()) {
        NanosecondI64 const w = catchUpWindow(lag);
        EXPECT_QUANTITY_EQ(presentedAge(lag, w), w + lag) << toNanos(lag);
        EXPECT_QUANTITY_EQ(presentedAge(lag, w + 1 * ns), w + 1 * ns + lag) << toNanos(lag);
        EXPECT_QUANTITY_EQ(presentedAge(lag, w + 3 * k_catch_up_max_lag),
                           w + 3 * k_catch_up_max_lag + lag)
            << toNanos(lag);
    }
}

TEST(PresentedAge, InsideTheWindowLiesBetweenSinceAndTheTrueAge) {
    for (NanosecondI64 const lag : caughtUpLags()) {
        NanosecondI64 const w = catchUpWindow(lag);
        NanosecondI64 const since = w / 2;
        NanosecondI64 const age = presentedAge(lag, since);
        EXPECT_GT(toNanos(age), toNanos(since)) << toNanos(lag);
        EXPECT_LT(toNanos(age), toNanos(since + lag)) << toNanos(lag);
    }
}

TEST(PresentedAge, IsNonDecreasingAndBoundedOverAFineSweep) {
    for (NanosecondI64 const lag : caughtUpLags()) {
        NanosecondI64 const w = catchUpWindow(lag);
        NanosecondI64 previous = presentedAge(lag, 0 * ns);
        for (NanosecondI64 since = 0 * ns; since <= w + 10 * k_ms; since += 100'000 * ns) {
            NanosecondI64 const age = presentedAge(lag, since);
            EXPECT_GE(toNanos(age), toNanos(previous)) << toNanos(lag) << " " << toNanos(since);
            EXPECT_GE(toNanos(age), toNanos(since)) << toNanos(lag) << " " << toNanos(since);
            EXPECT_LE(toNanos(age), toNanos(since + lag)) << toNanos(lag) << " " << toNanos(since);
            previous = age;
        }
    }
}

TEST(PresentedAge, StartSpeedIsBoundedByOnePlusTwiceTheLagOverTheWindow) {
    for (NanosecondI64 const lag : caughtUpLags()) {
        double const w = static_cast<double>(toNanos(catchUpWindow(lag)));
        double const bound = 1e6 * (1.0 + 2.0 * static_cast<double>(toNanos(lag)) / w) + 1.0;
        EXPECT_LE(static_cast<double>(toNanos(presentedAge(lag, k_ms))), bound) << toNanos(lag);
    }
}

TEST(PresentedAge, ALagOfZeroOrLessIsTheTrueAge) {
    for (NanosecondI64 const lag : std::array<NanosecondI64, 3>{0 * ns, -1 * ns, -40 * k_ms}) {
        for (NanosecondI64 const since :
             std::array<NanosecondI64, 4>{0 * ns, 5 * k_ms, 30 * k_ms, k_catch_up_max_window}) {
            EXPECT_QUANTITY_EQ(presentedAge(lag, since), since + lag);
        }
    }
}

TEST(PresentedAge, ALagJustAboveTheMaxLagIsTheTrueAge) {
    NanosecondI64 const lag = k_catch_up_max_lag + 1 * ns;
    for (NanosecondI64 const since :
         std::array<NanosecondI64, 3>{0 * ns, 5 * k_ms, k_catch_up_max_window - 1 * ns}) {
        EXPECT_QUANTITY_EQ(presentedAge(lag, since), since + lag);
    }
}

TEST(PresentedAge, ExactlyTheMaxLagIsStillWarped) {
    EXPECT_QUANTITY_EQ(presentedAge(k_catch_up_max_lag, 0 * ns), 0 * ns);
    NanosecondI64 const half = catchUpWindow(k_catch_up_max_lag) / 2;
    EXPECT_LT(toNanos(presentedAge(k_catch_up_max_lag, half)), toNanos(half + k_catch_up_max_lag));
}

TEST(PresentedAge, ANegativeSinceIsTheTrueAge) {
    for (NanosecondI64 const lag : caughtUpLags()) {
        EXPECT_QUANTITY_EQ(presentedAge(lag, -1 * ns), lag - 1 * ns);
        EXPECT_QUANTITY_EQ(presentedAge(lag, -20 * k_ms), lag - 20 * k_ms);
    }
}

// ---- presentedTick ----------------------------------------------------------------------------

TickPoint const k_origin = tickFromNanos(1'000'000'000);

TEST(PresentedTick, TheIdentityClockShowsNow) {
    CatchUpClock const identity{k_origin, k_origin};
    for (NanosecondI64 const d : std::array<NanosecondI64, 5>{
             -30 * k_ms, 0 * ns, 5 * k_ms, k_catch_up_max_window, 2 * k_catch_up_max_lag}) {
        EXPECT_EQ(presentedTick(identity, k_origin + d), k_origin + d) << toNanos(d);
    }
}

TEST(PresentedTick, ACaughtUpLagStartsAtTheOriginAndShowsNowFromTheWindowEndOn) {
    for (NanosecondI64 const lag : caughtUpLags()) {
        CatchUpClock const clock{k_origin, k_origin + lag};
        NanosecondI64 const w = catchUpWindow(lag);
        EXPECT_EQ(presentedTick(clock, clock.first_shown), k_origin) << toNanos(lag);
        TickPoint const inside = clock.first_shown + w / 2;
        EXPECT_GT(presentedTick(clock, inside), k_origin) << toNanos(lag);
        EXPECT_LT(presentedTick(clock, inside), inside) << toNanos(lag);
        EXPECT_EQ(presentedTick(clock, clock.first_shown + w), clock.first_shown + w);
        TickPoint const after = clock.first_shown + w + 7 * k_ms;
        EXPECT_EQ(presentedTick(clock, after), after) << toNanos(lag);
    }
}

TEST(PresentedTick, ALagJustAboveTheMaxLagShowsNow) {
    CatchUpClock const clock{k_origin, k_origin + k_catch_up_max_lag + 1 * ns};
    for (NanosecondI64 const since :
         std::array<NanosecondI64, 3>{0 * ns, 5 * k_ms, k_catch_up_max_window / 2}) {
        TickPoint const now = clock.first_shown + since;
        EXPECT_EQ(presentedTick(clock, now), now) << toNanos(since);
    }
}

TEST(PresentedTick, BeforeFirstShownItShowsNow) {
    for (NanosecondI64 const lag : caughtUpLags()) {
        CatchUpClock const clock{k_origin, k_origin + lag};
        TickPoint const before = clock.first_shown - 1 * ns;
        EXPECT_EQ(presentedTick(clock, before), before) << toNanos(lag);
        TickPoint const well_before = clock.first_shown - 40 * k_ms;
        EXPECT_EQ(presentedTick(clock, well_before), well_before) << toNanos(lag);
    }
}

// From first_shown on: before it the clock shows now (BeforeFirstShownItShowsNow), which is later
// than the origin it shows at first_shown.
TEST(PresentedTick, IsNeverAfterNowAndNonDecreasingFromFirstShownOverAFineSweep) {
    for (NanosecondI64 const lag : caughtUpLags()) {
        CatchUpClock const clock{k_origin, k_origin + lag};
        NanosecondI64 const w = catchUpWindow(lag);
        TickPoint previous = presentedTick(clock, clock.first_shown);
        for (TickPoint now = clock.first_shown; now <= clock.first_shown + w + 10 * k_ms;
             now = now + 100'000 * ns) {
            TickPoint const shown = presentedTick(clock, now);
            EXPECT_LE(shown, now) << toNanos(lag);
            EXPECT_GE(shown, previous) << toNanos(lag);
            previous = shown;
        }
    }
}

}  // namespace
}  // namespace unbound
