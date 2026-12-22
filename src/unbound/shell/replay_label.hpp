/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/status.hpp"
#include "src/unbound/shell/session_datums.hpp"

namespace unbound::app {

/// \brief The label under the time-scale label: "SAVED <status.last_saved>"
///   when `show_saved`; otherwise "REC low" / "REC high" while `status.recording` is set;
///   otherwise "". Pure.
[[nodiscard]] inline std::string replayLabel(replay::Status const& status, bool show_saved) {
    if (show_saved) return "SAVED " + status.last_saved;
    if (status.recording) return "REC " + std::string(replay::fidelityName(*status.recording));
    return {};
}

/// \brief The replay playback label.
/// \detail "" when `!view.active`. A file replay (`!view.live`): "REPLAY <position> / <end>
///   <percent> %" with position and end as "m:ss" of (position_ns - start_ns) and
///   (end_ns - start_ns). A live buffer at live (`view.live && view.at_live`): "LIVE" alone (no
///   percent, no PAUSED). A live buffer behind live (`view.live && !view.at_live`):
///   "LIVE -<delay>  <percent> %" with the delay as "m:ss" of (end_ns - position_ns), its minus
///   sign (ASCII '-') always written. Every "m:ss" is `render::playbackClockText` of its duration
///   (whole minutes unpadded, whole seconds rounded down as two digits; a negative duration shows
///   as 0:00). The percent is a plain integer
///   (a minus sign only when negative). "  PAUSED" is appended when paused, except at live. E.g.
///   "REPLAY 1:05 / 12:00  -25 %  PAUSED", "LIVE -0:07  95 %  PAUSED". Pure.
[[nodiscard]] inline std::string playbackLabel(PlaybackView const& view) {
    if (!view.active) return {};
    if (view.live && view.at_live) return "LIVE";
    std::string label =
        view.live ? "LIVE -" + render::playbackClockText(view.end_ns - view.position_ns) + "  " +
                        std::to_string(view.percent) + " %"
                  : "REPLAY " + render::playbackClockText(view.position_ns - view.start_ns) +
                        " / " + render::playbackClockText(view.end_ns - view.start_ns) + "  " +
                        std::to_string(view.percent) + " %";
    if (view.paused) label += "  PAUSED";
    return label;
}

/// \brief The label of a delayed viewer; "" when `!delay.delayed`.
/// \detail With starts_at_ns: "match starts in <n> s", n the seconds left at `now_ns` rounded up,
///   at least 0. Else at the head (`!playback.active || playback.at_live`): "DELAYED <delay_s> s".
///   Else "DELAYED <delay_s> s  -<m:ss>  <percent> %" with m:ss of end_ns - position_ns
///   (render::playbackClockText), and "  PAUSED" when paused. Pure.
[[nodiscard]] inline std::string delayLabel(DelayView const& delay, PlaybackView const& playback,
                                            std::int64_t now_ns) {
    if (!delay.delayed) return {};
    if (delay.starts_at_ns) {
        constexpr std::int64_t k_second_ns = 1'000'000'000;
        std::int64_t const left_ns = std::max<std::int64_t>(0, *delay.starts_at_ns - now_ns);
        return "match starts in " + std::to_string((left_ns + k_second_ns - 1) / k_second_ns) +
               " s";
    }
    std::string label = "DELAYED " + std::to_string(delay.delay_s) + " s";
    if (!playback.active || playback.at_live) return label;
    label += "  -" + render::playbackClockText(playback.end_ns - playback.position_ns) + "  " +
             std::to_string(playback.percent) + " %";
    if (playback.paused) label += "  PAUSED";
    return label;
}

}  // namespace unbound::app
