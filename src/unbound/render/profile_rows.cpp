/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/profile_rows.hpp"

#include <algorithm>
#include <cstddef>
#include <format>

namespace unbound::render {

namespace {

constexpr int k_profile_window_margin_px = 16;
constexpr int k_profile_window_width_px = 460;
constexpr int k_profile_window_max_height_px = 640;

}  // namespace

std::vector<ProfileRow> profileRows(profile::ThreadSummary const& summary) {
    std::vector<ProfileRow> rows;
    rows.reserve(summary.scopes.size());
    for (profile::ScopeSummary const& scope : summary.scopes) {
        rows.push_back(ProfileRow{
            .label = std::string(static_cast<std::size_t>(scope.depth) * 2, ' ') + scope.name,
            .mean_ms = scope.per_frame.mean_us / 1000.0,
            .p99_ms = scope.per_frame.p99_us / 1000.0,
            .max_ms = scope.per_frame.max_us / 1000.0,
            .in_percent = summary.frames == 0 ? 0.0
                                              : 100.0 * static_cast<double>(scope.frames_with) /
                                                    static_cast<double>(summary.frames),
        });
    }
    return rows;
}

std::string profileHeader(profile::ThreadSummary const& summary) {
    return std::format("{}: mean {:.2f} ms, p99 {:.2f} ms, max {:.2f} ms, slow {}, over budget {}",
                       summary.thread_name, summary.frame.mean_us / 1000.0,
                       summary.frame.p99_us / 1000.0, summary.frame.max_us / 1000.0,
                       summary.slow_frames, summary.over_budget);
}

ProfileWindowRect profileWindowRect(int display_w, int display_h) {
    int const x = std::max(0, display_w - k_profile_window_width_px - k_profile_window_margin_px);
    int const h = std::max(
        0, std::min(k_profile_window_max_height_px, display_h - 2 * k_profile_window_margin_px));
    return ProfileWindowRect{
        .x = static_cast<float>(x),
        .y = static_cast<float>(k_profile_window_margin_px),
        .w = static_cast<float>(k_profile_window_width_px),
        .h = static_cast<float>(h),
    };
}

}  // namespace unbound::render
