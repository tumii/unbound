/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "unbound/profile/profile_data.hpp"

namespace unbound::profile {

/// \brief Mean and nearest-rank percentiles of `durations_ns`, in microseconds (ns / 1000.0).
/// \detail Sorted ascending as v[0..n-1]: p-th percentile (p = 50, 95, 99) =
///   v[ceil(p * n / 100) - 1], max = v[n-1], mean = sum / n. An empty set gives all zeros. Pure.
[[nodiscard]] DurationStats durationStats(std::vector<std::int64_t> durations_ns);

/// \brief The cost of `frames` for one thread.
/// \detail `thread_name` and `budget_ns` are copied into the result. `frames` = frame count;
///   `frame` = durationStats of the frame durations; `over_budget` = frames with duration >
///   *budget_ns (strict; 0 without a budget); `slow_frames` = frames with duration >
///   k_slow_frame_factor * (frame p50 in ns) (strict; 0 for no frames). One ScopeSummary per
///   distinct scope name, in order of first appearance (frames in order, scopes in recorded
///   order); `depth` is that first occurrence's depth; `calls` counts every event of the name;
///   `frames_with` counts frames with at least one; `total_ns` sums their durations; `per_frame` =
///   durationStats of the per-frame sums over the `frames_with` frames only (a scope that runs
///   every tenth frame shows its cost when it runs); `share` = total_ns / the sum of all frame
///   durations (0 when that sum is 0). A nested scope's time also counts in its parent's. Pure.
[[nodiscard]] ThreadSummary summarize(std::string_view thread_name,
                                      std::span<FrameRecord const> frames,
                                      std::optional<std::int64_t> budget_ns);

/// \brief summarize over the frames `frames` points to, in that order (a window of frames kept
///   elsewhere, summarized without copying them).
/// \pre Every pointer in `frames` is non-null.
[[nodiscard]] ThreadSummary summarize(std::string_view thread_name,
                                      std::span<FrameRecord const* const> frames,
                                      std::optional<std::int64_t> budget_ns);

}  // namespace unbound::profile
