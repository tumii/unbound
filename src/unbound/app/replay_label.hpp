#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"

namespace unbound::app {

/// \brief The label under the time-scale label (PLAN-replay-recording): "SAVED <status.last_saved>"
///   when `show_saved`; otherwise "REC low" / "REC high" while `status.recording` is set;
///   otherwise "". Pure.
[[nodiscard]] inline std::string replayLabel(replay::Status const& status, bool show_saved) {
    if (show_saved) return "SAVED " + status.last_saved;
    if (status.recording) return "REC " + std::string(replay::fidelityName(*status.recording));
    return {};
}

/// \brief The replay playback label (PLAN-replay-playback, PLAN-live-spooling).
/// \detail "" when `!view.active`. A file replay (`!view.live`): "REPLAY <position> / <end>
///   <percent> %" with position and end as "m:ss" of (position_ns - start_ns) and
///   (end_ns - start_ns). A live buffer at live (`view.live && view.at_live`): "LIVE" alone (no
///   percent, no PAUSED). A live buffer behind live (`view.live && !view.at_live`):
///   "LIVE -<delay>  <percent> %" with the delay as "m:ss" of (end_ns - position_ns), its minus
///   sign (ASCII '-') always written. Every "m:ss" is whole minutes unpadded and whole seconds
///   rounded down as two digits; a negative duration shows as 0:00. The percent is a plain integer
///   (a minus sign only when negative). "  PAUSED" is appended when paused, except at live. E.g.
///   "REPLAY 1:05 / 12:00  -25 %  PAUSED", "LIVE -0:07  95 %  PAUSED". Pure.
[[nodiscard]] inline std::string playbackLabel(PlaybackView const& view) {
    if (!view.active) return {};
    if (view.live && view.at_live) return "LIVE";
    auto const minutes_seconds = [](std::int64_t duration_ns) {
        std::int64_t const total_s = std::max<std::int64_t>(duration_ns, 0) / 1'000'000'000;
        std::int64_t const seconds = total_s % 60;
        return std::to_string(total_s / 60) + ":" + (seconds < 10 ? "0" : "") +
               std::to_string(seconds);
    };
    std::string label = view.live ? "LIVE -" + minutes_seconds(view.end_ns - view.position_ns) +
                                        "  " + std::to_string(view.percent) + " %"
                                  : "REPLAY " + minutes_seconds(view.position_ns - view.start_ns) +
                                        " / " + minutes_seconds(view.end_ns - view.start_ns) +
                                        "  " + std::to_string(view.percent) + " %";
    if (view.paused) label += "  PAUSED";
    return label;
}

}  // namespace unbound::app
