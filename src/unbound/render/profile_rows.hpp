/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>
#include <vector>

#include "unbound/profile/profile_data.hpp"

namespace unbound::render {

/// \brief One table row of the Profile window.
struct ProfileRow {
    std::string label;
    double mean_ms = 0.0;
    double p99_ms = 0.0;
    double max_ms = 0.0;
    double in_percent = 0.0;
};

/// \brief One row per scope of `summary`, in its order: label = 2 * depth spaces + name; mean, p99,
///   max = per_frame's µs / 1000; in_percent = 100 * frames_with / frames (0 when frames is 0).
///   Pure.
[[nodiscard]] std::vector<ProfileRow> profileRows(profile::ThreadSummary const& summary);

/// \brief std::format("{}: mean {:.2f} ms, p99 {:.2f} ms, max {:.2f} ms, slow {}, over budget {}",
///   thread_name, frame.mean_us / 1000, frame.p99_us / 1000, frame.max_us / 1000, slow_frames,
///   over_budget). Pure.
[[nodiscard]] std::string profileHeader(profile::ThreadSummary const& summary);

/// \brief The Profile window's default rectangle in pixels.
struct ProfileWindowRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

/// \brief x = max(0, display_w - 476), y = 16, w = 460, h = max(0, min(640, display_h - 32)).
///   Pure.
[[nodiscard]] ProfileWindowRect profileWindowRect(int display_w, int display_h);

}  // namespace unbound::render
