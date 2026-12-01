/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/profile/summary.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <string>
#include <utility>

namespace unbound::profile {

namespace {

/// \brief v[ceil(percent * n / 100) - 1] of `sorted_ns`.
/// \pre `sorted_ns` is non-empty and sorted ascending; `percent` is in 1..100.
std::int64_t nearestRank(std::vector<std::int64_t> const& sorted_ns, std::size_t percent) {
    std::size_t const rank = (percent * sorted_ns.size() + 99) / 100;
    return sorted_ns[std::max<std::size_t>(rank, 1) - 1];
}

/// \brief `ns` in microseconds.
double microseconds(std::int64_t ns) { return static_cast<double>(ns) / 1000.0; }

/// \brief One scope name's running totals while summarize walks the frames.
struct ScopeAccumulator {
    ScopeSummary summary;
    std::vector<std::int64_t> per_frame_ns;
    std::int64_t frame_sum_ns = 0;
    bool in_frame = false;
};

}  // namespace

DurationStats durationStats(std::vector<std::int64_t> durations_ns) {
    if (durations_ns.empty()) {
        return {};
    }
    std::ranges::sort(durations_ns);
    long double const sum = std::accumulate(durations_ns.begin(), durations_ns.end(), 0.0L);
    return DurationStats{
        .mean_us =
            static_cast<double>(sum / static_cast<long double>(durations_ns.size()) / 1000.0L),
        .p50_us = microseconds(nearestRank(durations_ns, 50)),
        .p95_us = microseconds(nearestRank(durations_ns, 95)),
        .p99_us = microseconds(nearestRank(durations_ns, 99)),
        .max_us = microseconds(durations_ns.back()),
    };
}

ThreadSummary summarize(std::string_view thread_name, std::span<FrameRecord const> frames,
                        std::optional<std::int64_t> budget_ns) {
    ThreadSummary result;
    result.thread_name = std::string(thread_name);
    result.budget_ns = budget_ns;
    result.frames = static_cast<std::int64_t>(frames.size());

    std::vector<std::int64_t> frame_durations;
    frame_durations.reserve(frames.size());
    std::int64_t frame_total_ns = 0;
    for (FrameRecord const& frame : frames) {
        frame_durations.push_back(frame.duration_ns);
        frame_total_ns += frame.duration_ns;
        if (budget_ns.has_value() && frame.duration_ns > *budget_ns) {
            ++result.over_budget;
        }
    }
    result.frame = durationStats(frame_durations);
    if (!frames.empty()) {
        std::vector<std::int64_t> sorted = frame_durations;
        std::ranges::sort(sorted);
        std::int64_t const slow_threshold_ns = k_slow_frame_factor * nearestRank(sorted, 50);
        result.slow_frames = std::ranges::count_if(
            frame_durations,
            [slow_threshold_ns](std::int64_t duration) { return duration > slow_threshold_ns; });
    }

    std::vector<ScopeAccumulator> accumulators;
    std::vector<std::size_t> touched;
    for (FrameRecord const& frame : frames) {
        touched.clear();
        for (ScopeEvent const& event : frame.scopes) {
            auto found = std::ranges::find_if(accumulators, [&](ScopeAccumulator const& entry) {
                return entry.summary.name == event.name;
            });
            if (found == accumulators.end()) {
                ScopeAccumulator entry;
                entry.summary.name = std::string(event.name);
                entry.summary.depth = event.depth;
                accumulators.push_back(std::move(entry));
                found = std::prev(accumulators.end());
            }
            ScopeAccumulator& entry = *found;
            ++entry.summary.calls;
            entry.summary.total_ns += event.duration_ns;
            entry.frame_sum_ns += event.duration_ns;
            if (!entry.in_frame) {
                entry.in_frame = true;
                touched.push_back(
                    static_cast<std::size_t>(std::distance(accumulators.begin(), found)));
            }
        }
        for (std::size_t const index : touched) {
            ScopeAccumulator& entry = accumulators[index];
            ++entry.summary.frames_with;
            entry.per_frame_ns.push_back(entry.frame_sum_ns);
            entry.frame_sum_ns = 0;
            entry.in_frame = false;
        }
    }

    result.scopes.reserve(accumulators.size());
    for (ScopeAccumulator& entry : accumulators) {
        entry.summary.per_frame = durationStats(std::move(entry.per_frame_ns));
        entry.summary.share = frame_total_ns == 0 ? 0.0
                                                  : static_cast<double>(entry.summary.total_ns) /
                                                        static_cast<double>(frame_total_ns);
        result.scopes.push_back(std::move(entry.summary));
    }
    return result;
}

}  // namespace unbound::profile
