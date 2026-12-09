/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

/// The development time scale: the local session's wall-clock pace. A
/// header-only, dependency-free leaf shared by main.cpp, the settings menu and the session thread.
namespace unbound::app {

inline constexpr int k_time_scale_step_percent = 5;
inline constexpr int k_time_scale_default_percent = 100;
inline constexpr int k_time_scale_min_percent = 5;
inline constexpr int k_time_scale_max_percent = 400;

/// \brief The local session's pace: `percent` of normal speed (a multiple of
///   `k_time_scale_step_percent` in [`k_time_scale_min_percent`, `k_time_scale_max_percent`]) and
///   whether time is stopped. The default value is 100 %, not paused. `percent` is kept while
///   paused, so resuming returns to it.
struct TimeScale {
    int percent = k_time_scale_default_percent;
    bool paused = false;
    constexpr bool operator==(TimeScale const&) const = default;
};

/// \brief The four key commands: faster, slower, reset to default, toggle pause.
enum class TimeScaleCommand : std::uint8_t { k_faster, k_slower, k_reset, k_toggle_pause };

/// \brief `scale` after `command`.
/// \detail `k_faster`: `percent + k_time_scale_step_percent`, clamped to
///   `k_time_scale_max_percent`. `k_slower`: `percent - k_time_scale_step_percent`, clamped to
///   `k_time_scale_min_percent`. Both keep `paused` as it was (the pace can be set while stopped).
///   `k_reset`: `TimeScale{}` (100 %, not paused), whatever `scale` was. `k_toggle_pause`: `paused`
///   flipped, `percent` unchanged. Pure, constexpr.
/// \pre `scale.percent` is a multiple of `k_time_scale_step_percent` in
///   [`k_time_scale_min_percent`, `k_time_scale_max_percent`] (every value this header produces).
[[nodiscard]] constexpr TimeScale applyTimeScaleCommand(TimeScale scale, TimeScaleCommand command) {
    switch (command) {
        case TimeScaleCommand::k_faster:
            scale.percent =
                std::min(scale.percent + k_time_scale_step_percent, k_time_scale_max_percent);
            return scale;
        case TimeScaleCommand::k_slower:
            scale.percent =
                std::max(scale.percent - k_time_scale_step_percent, k_time_scale_min_percent);
            return scale;
        case TimeScaleCommand::k_reset:
            return TimeScale{};
        case TimeScaleCommand::k_toggle_pause:
            scale.paused = !scale.paused;
            return scale;
    }
    return scale;
}

/// \brief `scale` with its percentage set from the menu slider: `requested` rounded to the nearest
///   multiple of `k_time_scale_step_percent` (ties cannot occur for an int: 2 rounds down to 0,
///   3 up to 5, 37 down to 35, 38 up to 40, -3 down to -5), then clamped to
///   [`k_time_scale_min_percent`, `k_time_scale_max_percent`]; `paused` unchanged. Any int is
///   accepted, negative included. Pure, constexpr.
[[nodiscard]] constexpr TimeScale withTimeScalePercent(TimeScale scale, int requested) {
    std::int64_t const step = k_time_scale_step_percent;
    std::int64_t const shifted = static_cast<std::int64_t>(requested) + step / 2;
    std::int64_t const floored = shifted >= 0 ? shifted / step : -((-shifted + step - 1) / step);
    std::int64_t const snapped = floored * step;
    scale.percent = static_cast<int>(
        std::clamp<std::int64_t>(snapped, k_time_scale_min_percent, k_time_scale_max_percent));
    return scale;
}

/// \brief Wall-clock nanoseconds between two ticks at `scale`: `tick_ns * 100 / scale.percent`
///   (integer division, truncating), so `tick_ns` at 100 %, `2 * tick_ns` at 50 %, `tick_ns / 2` at
///   200 %. Ignores `scale.paused` (what a pause does is the caller's: `runPhysicsThread` then
///   runs no tick and polls every `tick_ns`; the renderer's blend simply stays at the last tick).
///   Strictly decreasing in `percent` over the grid for `tick_ns = 10'000'000`. Pure, constexpr.
/// \pre `tick_ns > 0`; `scale.percent` as `applyTimeScaleCommand`.
[[nodiscard]] constexpr std::int64_t tickWallPeriodNs(TimeScale scale, std::int64_t tick_ns) {
    return tick_ns * k_time_scale_default_percent / scale.percent;
}

/// \brief The on-screen label: empty for the default (`TimeScale{}`); `"TIME <p>%"` when running
///   at another percentage (e.g. `"TIME 35%"`); `"TIME PAUSED (<p>%)"` when paused at any
///   percentage, 100 included (e.g. `"TIME PAUSED (100%)"`). `<p>` is `percent` in decimal, no
///   padding. Pure.
[[nodiscard]] inline std::string timeScaleLabel(TimeScale scale) {
    if (scale == TimeScale{}) {
        return {};
    }
    std::string const percent_text = std::to_string(scale.percent) + "%";
    if (scale.paused) {
        return "TIME PAUSED (" + percent_text + ")";
    }
    return "TIME " + percent_text;
}

}  // namespace unbound::app
