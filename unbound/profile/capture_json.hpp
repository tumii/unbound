/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <string_view>

#include "unbound/profile/profile_data.hpp"

namespace unbound::profile {

/// \brief `text` as the inside of a JSON string: `"` -> `\"`, `\` -> `\\`, bytes below 0x20 ->
///   `\u00xx` (lowercase hex), every other byte unchanged. Pure.
[[nodiscard]] std::string jsonEscaped(std::string_view text);

/// \brief The summary file: compact JSON, no whitespace, keys in exactly this order, then "\n":
///   {"source":S,"threads":[T,...]} with one T per capture, in order, each from
///   summarize(thread_name, frames, budget_ns):
///   {"name":S,"frames":I,"budget_us":N1|null,"over_budget":I,"slow_frames":I,"frame_us":D,
///    "scopes":[{"name":S,"depth":I,"calls":I,"frames_with":I,"total_us":N1,"share":N4,
///    "per_frame_us":D},...]}
/// \detail D = {"mean":N1,"p50":N1,"p95":N1,"p99":N1,"max":N1}. S = `"` + jsonEscaped + `"`; I = a
///   decimal integer; N1 = std::format("{:.1f}", microseconds); N4 = std::format("{:.4f}", share).
///   Pure.
[[nodiscard]] std::string summaryJson(std::string_view source,
                                      std::span<ThreadCapture const> threads);

/// \brief The Chrome trace-event file (Perfetto, chrome://tracing): compact JSON
///   {"displayTimeUnit":"ms","traceEvents":[E,...]} then "\n".
/// \detail For capture i (tid = i + 1, pid 1), in capture order: first
///   {"name":"thread_name","ph":"M","pid":1,"tid":i+1,"args":{"name":S}}, then per frame
///   {"name":"frame","ph":"X","pid":1,"tid":i+1,"ts":N3,"dur":N3} followed by one such event per
///   scope in recorded order with the scope's name. ts = (start_ns - t0) / 1000 and dur =
///   duration_ns / 1000, both std::format("{:.3f}"); t0 = the smallest frame start over all
///   captures (0 when none has a frame). A capture without frames gives only its metadata event.
///   Pure.
[[nodiscard]] std::string traceEventJson(std::span<ThreadCapture const> threads);

/// \brief Creates `dir` (and parents) and writes `dir/trace.json` (traceEventJson) and
///   `dir/summary.json` (summaryJson). Returns false, after one stderr line
///   "profile: cannot write '<path>'", when a directory or file cannot be created or written.
/// \detail `<path>` is the directory when it cannot be created, else the file that failed.
[[nodiscard]] bool writeCapture(std::filesystem::path const& dir, std::string_view source,
                                std::span<ThreadCapture const> threads);

}  // namespace unbound::profile
