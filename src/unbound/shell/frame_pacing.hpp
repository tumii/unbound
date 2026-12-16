/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

#include "src/unbound/config/game_config.hpp"

namespace unbound::shell {

/// \brief The frame-rate cap to pace this frame with, or nullopt for none.
/// \detail k_min_render_fps while the window shows nothing (`window_shows_nothing`: minimized or
///   occluded), whatever `vsync` says (a hidden window may not block on present); else nullopt
///   when `vsync` (the display's refresh paces the frames through the blocking swapchain
///   acquire); else `max_render_fps`. A hidden window still runs its frames so restore and quit
///   arrive, only at the lowest cap; the sim and session threads do not depend on the frame rate.
///   Pure, constexpr.
[[nodiscard]] constexpr std::optional<double> frameRateCap(double max_render_fps, bool vsync,
                                                           bool window_shows_nothing) {
    if (window_shows_nothing) return unbound::k_min_render_fps;
    if (vsync) return std::nullopt;
    return max_render_fps;
}

/// \brief The frame schedule carried across frames.
struct FramePacer {
    std::int64_t planned_start_ns = -1;  ///< planned start of the current frame; -1 = none yet
};

/// \brief The absolute time (same clock as `frame_start_ns`) the next frame may start at, so
///   frames start `period` apart on a fixed schedule.
/// \detail period = 1e9 / cap rounded half up to whole ns, cap = `max_render_fps` clamped to
///   [k_min_render_fps, k_max_render_fps] (non-finite counts as k_max_render_fps; the config
///   parser already rejects such values, this keeps a hand-built config safe). The anchor is
///   `frame_start_ns` when `pacer->planned_start_ns` is -1 or `frame_start_ns -
///   pacer->planned_start_ns > period` (more than one period late: re-anchor), else
///   `pacer->planned_start_ns` (on time or up to one period late: keep the schedule, so a late
///   wake-up shortens the next wait instead of stretching every period). Returns anchor + period
///   and stores it in `pacer->planned_start_ns`. The caller sleeps until the returned time when
///   it lies ahead. Over many frames the mean start-to-start time equals the period whenever the
///   work plus the sleep overshoot of one frame stays below the period.
/// \pre pacer != nullptr.
[[nodiscard]] inline std::int64_t frameDeadlineNs(FramePacer* pacer, double max_render_fps,
                                                  std::int64_t frame_start_ns) {
    double const cap =
        (max_render_fps - max_render_fps == 0.0)
            ? std::clamp(max_render_fps, unbound::k_min_render_fps, unbound::k_max_render_fps)
            : unbound::k_max_render_fps;
    auto const period = static_cast<std::int64_t>((1e9 / cap) + 0.5);
    bool const re_anchor =
        pacer->planned_start_ns < 0 || frame_start_ns - pacer->planned_start_ns > period;
    std::int64_t const anchor = re_anchor ? frame_start_ns : pacer->planned_start_ns;
    pacer->planned_start_ns = anchor + period;
    return pacer->planned_start_ns;
}

/// \brief The rate the HUD fps readout is coloured against: `display_refresh_hz` when `vsync`,
///   else `max_render_fps`. 0 (an unknown refresh) leaves the readout white. Pure, constexpr.
[[nodiscard]] constexpr double fpsReference(bool vsync, double max_render_fps,
                                            double display_refresh_hz) {
    return vsync ? display_refresh_hz : max_render_fps;
}

}  // namespace unbound::shell
