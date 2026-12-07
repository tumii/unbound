/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace unbound {

/// \brief What a timeline marker marks (mirrors replay::HighlightKind, both midair kinds in one,
///   both flag denial kinds in one;
///   render:api may not depend on replay).
enum class TimelineMarkerKind : std::uint8_t {
    k_midair,
    k_capture,
    k_multi_kill,
    k_long_pass,
    k_flag_denial
};  ///< k_flag_denial: both denial kinds

/// \brief One highlight on the replay timeline. Times are recording ns, the clock of
///   PlaybackView::position_ns.
struct TimelineMarker {
    std::int64_t time_ns = 0;   ///< where the tick stands
    std::int64_t start_ns = 0;  ///< where watching it starts (shown in the label)
    TimelineMarkerKind kind = TimelineMarkerKind::k_capture;
    bool exact = true;  ///< false: a rebuilt midair candidate, drawn hollow
    std::string label;  ///< the hover text
    bool operator==(TimelineMarker const&) const = default;
};

/// \brief How far (px) from a marker's x the cursor still hovers it.
inline constexpr float k_marker_hit_px = 6.0F;

/// \brief The index of the marker of `markers` whose x on a bar from `bar_x` of width `bar_w`
///   is nearest to `cursor_x`, when that distance is <= k_marker_hit_px; nullopt otherwise, for
///   an empty `markers`, or when `end_ns <= start_ns`. A marker's x is bar_x + clamp((time_ns -
///   start_ns) / (end_ns - start_ns), 0, 1) * bar_w, so markers before start or after end sit
///   at the bar's ends and with `bar_w` 0 every marker sits at bar_x. Ties go to the lower
///   index. Pure.
/// \pre bar_w >= 0.
[[nodiscard]] inline std::optional<std::size_t> markerUnderCursor(
    std::span<TimelineMarker const> markers, std::int64_t start_ns, std::int64_t end_ns,
    float bar_x, float bar_w, float cursor_x) {
    if (end_ns <= start_ns) return std::nullopt;
    double const span = static_cast<double>(end_ns - start_ns);
    std::optional<std::size_t> best;
    double best_distance = 0.0;
    for (std::size_t i = 0; i < markers.size(); ++i) {
        double const fraction =
            std::clamp(static_cast<double>(markers[i].time_ns - start_ns) / span, 0.0, 1.0);
        double const x = static_cast<double>(bar_x) + fraction * static_cast<double>(bar_w);
        double const distance = std::abs(x - static_cast<double>(cursor_x));
        if (distance > static_cast<double>(k_marker_hit_px)) continue;
        if (!best || distance < best_distance) {
            best = i;
            best_distance = distance;
        }
    }
    return best;
}

}  // namespace unbound
