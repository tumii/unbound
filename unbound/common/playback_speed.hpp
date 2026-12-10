/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>

/// \file
/// \brief The playback speed range, as plain data plus its pure snapping: the replay clock
///   (src/unbound/replay/playback_clock.hpp) runs on it and the app maps the spectator HUD's
///   speed-bar fraction (src/unbound/render/spectator_hud_geometry.hpp) to a speed with it.
namespace unbound {
inline namespace common {

/// \brief One speed step, in percent: a speed key press or a speed-bar notch changes the playback
///   speed by this much (the dev time scale's step).
inline constexpr int k_playback_speed_step_percent = 5;
/// \brief The fastest playback speed, forward and in reverse, in percent.
inline constexpr int k_playback_speed_max_percent = 400;

/// \brief `speed_percent` as a valid playback speed: the nearest multiple of
///   `k_playback_speed_step_percent` (halves away from zero), clamped to
///   [-k_playback_speed_max_percent, k_playback_speed_max_percent]; a result of 0 becomes
///   `+k_playback_speed_step_percent` for `speed_percent >= 0` and `-k_playback_speed_step_percent`
///   for `speed_percent < 0` (0 is never a speed). So every valid speed maps to itself. Pure.
[[nodiscard]] constexpr int snappedPlaybackPercent(int speed_percent) {
    long long const step = k_playback_speed_step_percent;
    long long const wide = speed_percent;
    long long const magnitude = wide < 0 ? -wide : wide;
    long long const steps = (2 * magnitude + step) / (2 * step);
    int const snapped_magnitude = static_cast<int>(
        std::clamp(steps * step, step, static_cast<long long>(k_playback_speed_max_percent)));
    return speed_percent < 0 ? -snapped_magnitude : snapped_magnitude;
}

/// \brief The speed at `fraction` along a speed bar from `-k_playback_speed_max_percent` (0) to
///   `+k_playback_speed_max_percent` (1): `snappedPlaybackPercent` of the linear value
///   `-max + fraction * 2 * max` rounded to the nearest integer percent (halves away from zero),
///   `fraction` clamped to [0, 1] first (a NaN counts as 0). The centre (0.5) gives
///   `+k_playback_speed_step_percent`; a value just left of it rounds to 0 and gives it too, one
///   rounding to a negative integer gives `-k_playback_speed_step_percent`. Pure.
[[nodiscard]] inline int playbackPercentAtFraction(double fraction) {
    double const f = std::isnan(fraction) ? 0.0 : std::clamp(fraction, 0.0, 1.0);
    double const max = static_cast<double>(k_playback_speed_max_percent);
    return snappedPlaybackPercent(static_cast<int>(std::lround(-max + f * 2.0 * max)));
}

/// \brief Where speed `speed_percent` sits along the speed bar: `(speed_percent + max) / (2 * max)`
///   with `max = k_playback_speed_max_percent`, clamped to [0, 1]. Pure.
[[nodiscard]] constexpr double playbackFractionOfPercent(int speed_percent) {
    double const max = static_cast<double>(k_playback_speed_max_percent);
    return std::clamp((static_cast<double>(speed_percent) + max) / (2.0 * max), 0.0, 1.0);
}

}  // namespace common
}  // namespace unbound
