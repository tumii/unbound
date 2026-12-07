/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/render/timeline_marker.hpp"
#include "src/unbound/replay/highlights.hpp"

namespace unbound::session {

/// \brief The hover text of `h`, names from `names` (agent id -> name; an id `names` lacks
///   prints as "#<id>"), D = round(h.distance_mm / 1000) metres (halves away from zero), T =
///   "m:ss" of `start_offset_ns` (the caller passes h.start minus the recording's start):
///   - k_midair_kill      "midair kill  <subject> -> <other>  <D> m  @T"
///   - k_midair_candidate "midair?  <subject> -> <other>  <D> m  @T"
///   - k_capture          "capture  <subject>  @T"
///   - k_multi_kill       "<count>x kill  <subject>  @T"
///   - k_long_pass        "pass  <subject>  <D> m  @T"
///   - k_flag_denial      "denied  <subject> -> <other>  <M> ms  @T"
///   - k_clutch_return    "clutch return  <subject> -> <other>  <M> ms  @T"
///   with M = h.margin_ms;
///   Fields are separated by two spaces; "m:ss" is whole minutes unpadded and seconds two
///   digits, truncated (0 ns -> "0:00", 59'999'000'000 ns -> "0:59", 61'999'000'000 ns ->
///   "1:01"); a negative offset prints "0:00". Pure.
[[nodiscard]] std::string timelineMarkerLabel(replay::Highlight const& h,
                                              std::map<std::uint64_t, std::string> const& names,
                                              std::int64_t start_offset_ns);

/// \brief One marker per highlight, in order: time_ns = h.time, start_ns = h.start (both in
///   ns), kind (both midair kinds -> k_midair, capture -> k_capture, multi-kill ->
///   k_multi_kill, long pass -> k_long_pass, both flag denial kinds -> k_flag_denial), exact =
///   h.exact, label = timelineMarkerLabel(h, names, h.start - recording_start_ns). Pure.
[[nodiscard]] std::vector<TimelineMarker> timelineMarkersFor(
    std::span<replay::Highlight const> highlights,
    std::map<std::uint64_t, std::string> const& names, std::int64_t recording_start_ns);

}  // namespace unbound::session
