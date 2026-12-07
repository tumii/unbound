/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/timeline_markers.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace unbound::session {

namespace {

/// \brief `names[id]`, or "#<id>" when `names` lacks it.
std::string nameOf(std::map<std::uint64_t, std::string> const& names, std::uint64_t id) {
    auto const it = names.find(id);
    if (it != names.end()) return it->second;
    return "#" + std::to_string(id);
}

/// \brief "m:ss" of `offset_ns`, truncated to whole seconds; negative prints "0:00".
std::string clockText(std::int64_t offset_ns) {
    std::int64_t const total_s = std::max<std::int64_t>(offset_ns, 0) / 1'000'000'000;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld:%02lld", static_cast<long long>(total_s / 60),
                  static_cast<long long>(total_s % 60));
    return std::string(buf);
}

/// \brief "<round(distance_mm / 1000)> m", halves away from zero.
std::string metresText(std::int32_t distance_mm) {
    return std::to_string(std::llround(static_cast<double>(distance_mm) / 1000.0)) + " m";
}

/// \brief The marker kind of a highlight kind (both midair kinds -> k_midair, both flag denial
///   kinds -> k_flag_denial).
TimelineMarkerKind markerKindOf(replay::HighlightKind kind) {
    switch (kind) {
        case replay::HighlightKind::k_midair_kill:
        case replay::HighlightKind::k_midair_candidate:
            return TimelineMarkerKind::k_midair;
        case replay::HighlightKind::k_capture:
            return TimelineMarkerKind::k_capture;
        case replay::HighlightKind::k_multi_kill:
            return TimelineMarkerKind::k_multi_kill;
        case replay::HighlightKind::k_long_pass:
            return TimelineMarkerKind::k_long_pass;
        case replay::HighlightKind::k_flag_denial:
        case replay::HighlightKind::k_clutch_return:
            return TimelineMarkerKind::k_flag_denial;
    }
    return TimelineMarkerKind::k_capture;
}

}  // namespace

std::string timelineMarkerLabel(replay::Highlight const& h,
                                std::map<std::uint64_t, std::string> const& names,
                                std::int64_t start_offset_ns) {
    std::string const subject = nameOf(names, h.subject);
    std::string const at = "@" + clockText(start_offset_ns);
    switch (h.kind) {
        case replay::HighlightKind::k_midair_kill:
            return "midair kill  " + subject + " -> " + nameOf(names, h.other) + "  " +
                   metresText(h.distance_mm) + "  " + at;
        case replay::HighlightKind::k_midair_candidate:
            return "midair?  " + subject + " -> " + nameOf(names, h.other) + "  " +
                   metresText(h.distance_mm) + "  " + at;
        case replay::HighlightKind::k_capture:
            return "capture  " + subject + "  " + at;
        case replay::HighlightKind::k_multi_kill:
            return std::to_string(h.count) + "x kill  " + subject + "  " + at;
        case replay::HighlightKind::k_long_pass:
            return "pass  " + subject + "  " + metresText(h.distance_mm) + "  " + at;
        case replay::HighlightKind::k_flag_denial:
            return "denied  " + subject + " -> " + nameOf(names, h.other) + "  " +
                   std::to_string(h.margin_ms) + " ms  " + at;
        case replay::HighlightKind::k_clutch_return:
            return "clutch return  " + subject + " -> " + nameOf(names, h.other) + "  " +
                   std::to_string(h.margin_ms) + " ms  " + at;
    }
    return at;
}

std::vector<TimelineMarker> timelineMarkersFor(std::span<replay::Highlight const> highlights,
                                               std::map<std::uint64_t, std::string> const& names,
                                               std::int64_t recording_start_ns) {
    std::vector<TimelineMarker> markers;
    markers.reserve(highlights.size());
    for (replay::Highlight const& h : highlights) {
        std::int64_t const time_ns = h.time.numerical_value_in(ns);
        std::int64_t const start_ns = h.start.numerical_value_in(ns);
        markers.push_back(
            TimelineMarker{time_ns, start_ns, markerKindOf(h.kind), h.exact,
                           timelineMarkerLabel(h, names, start_ns - recording_start_ns)});
    }
    return markers;
}

}  // namespace unbound::session
