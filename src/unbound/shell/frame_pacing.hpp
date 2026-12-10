/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>

#include "src/unbound/config/game_config.hpp"

namespace unbound::shell {

/// \brief How long to wait, ns, after a frame that took `elapsed_ns` so frames start no more
///   often than `max_render_fps` per second.
/// \detail Target frame time = 1e9 / max_render_fps + 0.5 truncated to whole ns (round half
///   up); returns target - elapsed_ns when positive, else 0 (a slow frame never waits).
///   `max_render_fps` outside k_min_render_fps..k_max_render_fps (30..360) is clamped into it
///   first, and a non-finite cap (nan, inf) counts as k_max_render_fps (the shortest wait); the
///   config parser already rejects such values, this keeps a hand-built config safe. Pure,
///   constexpr.
/// \pre elapsed_ns >= 0.
[[nodiscard]] constexpr std::int64_t frameWaitNs(double max_render_fps, std::int64_t elapsed_ns) {
    double const cap =
        (max_render_fps - max_render_fps == 0.0)
            ? std::clamp(max_render_fps, unbound::k_min_render_fps, unbound::k_max_render_fps)
            : unbound::k_max_render_fps;
    auto const target = static_cast<std::int64_t>((1e9 / cap) + 0.5);
    return std::max<std::int64_t>(target - elapsed_ns, 0);
}

/// \brief The frame-rate cap to pace this frame with: k_min_render_fps while the window shows
///   nothing (`window_shows_nothing`: minimized or occluded), else `max_render_fps`.
/// \detail A hidden window still runs its frames so restore and quit arrive, only at the lowest
///   cap; the sim and session threads do not depend on the frame rate. Pure, constexpr.
[[nodiscard]] constexpr double frameRateCap(double max_render_fps, bool window_shows_nothing) {
    return window_shows_nothing ? unbound::k_min_render_fps : max_render_fps;
}

}  // namespace unbound::shell
