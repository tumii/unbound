/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "unbound/common/units.hpp"

// The catch-up clock: an event the client first shows late is presented from its start and runs
// faster than real time on a quadratic ease until it is in sync with its true age. Pure.
namespace unbound {

/// \brief The shortest catch-up window: a lag up to half of it plays at most 2x at the start.
inline constexpr NanosecondI64 k_catch_up_min_window = 60'000'000 * ns;
/// \brief The longest catch-up window: a late event is in sync with real time at most this long
///   after it is first shown.
inline constexpr NanosecondI64 k_catch_up_max_window = 250'000'000 * ns;
/// \brief The largest lag that is caught up; a later event is shown at its true age at once.
inline constexpr NanosecondI64 k_catch_up_max_lag = 1'000'000'000 * ns;

/// \brief The time over which an event first shown `lag` late catches up with real time:
///   clamp(2 * lag, k_catch_up_min_window, k_catch_up_max_window).
/// \detail Any lag, negative included (then k_catch_up_min_window). Pure.
[[nodiscard]] inline NanosecondI64 catchUpWindow(NanosecondI64 lag) {
    return std::clamp(lag * 2, k_catch_up_min_window, k_catch_up_max_window);
}

/// \brief The age at which an event that happened `lag` before it was first shown is presented
///   `since` after it was first shown.
/// \detail With W = catchUpWindow(lag): for 0 < lag <= k_catch_up_max_lag and 0 <= since < W,
///   since + lag * (1 - (1 - since / W)^2), rounded to the nearest ns; in every other case
///   (lag <= 0, lag > k_catch_up_max_lag, since < 0, since >= W) exactly since + lag. So: 0 at
///   since == 0 for a caught-up lag; never below since and never above since + lag; non-decreasing
///   in since; equal to since + lag from W on; an event shown on time (lag 0) or too late to
///   catch up is presented at its true age. Pure.
[[nodiscard]] inline NanosecondI64 presentedAge(NanosecondI64 lag, NanosecondI64 since) {
    NanosecondI64 const window = catchUpWindow(lag);
    if (lag <= 0 * ns || lag > k_catch_up_max_lag || since < 0 * ns || since >= window) {
        return since + lag;
    }
    double const x = static_cast<double>(toNanos(since)) / static_cast<double>(toNanos(window));
    double const remaining = 1.0 - x;
    double const age = static_cast<double>(toNanos(since)) +
                       static_cast<double>(toNanos(lag)) * (1.0 - remaining * remaining);
    return fromNanos(std::llround(age));
}

/// \brief A presentation clock: what is shown at `first_shown` is what happened at `origin`, and
///   the shown time catches up with the present on presentedAge's curve.
/// \detail origin == first_shown is the identity clock (shown at the present).
struct CatchUpClock {
    TickPoint origin = tickFromNanos(0);
    TickPoint first_shown = tickFromNanos(0);
};

/// \brief The time shown at `now`: origin + presentedAge(first_shown - origin, now - first_shown).
/// \detail Equals `origin` at now == first_shown when 0 < first_shown - origin <=
///   k_catch_up_max_lag, equals `now` from first_shown + catchUpWindow(first_shown - origin) on,
///   and for the identity clock, a lag above k_catch_up_max_lag or now < first_shown, equals
///   `now`. Never after `now`; non-decreasing in `now` from `first_shown` on. Pure.
[[nodiscard]] inline TickPoint presentedTick(CatchUpClock const& clock, TickPoint now) {
    return clock.origin + presentedAge(clock.first_shown - clock.origin, now - clock.first_shown);
}

/// \brief One remote round's presentation clock, by its projectile id.
struct RoundClock {
    std::uint64_t projectile_id = 0;
    CatchUpClock clock;
};

}  // namespace unbound
