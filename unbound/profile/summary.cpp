/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/profile/summary.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <string>
#include <string_view>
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
    /// The name as the first event of it spelled it (its characters' address included).
    std::string_view first_name;
};

}  // namespace

namespace {

/// \brief durationStats of `sorted_ns`.
/// \pre `sorted_ns` is sorted ascending.
DurationStats sortedDurationStats(std::vector<std::int64_t> const& sorted_ns) {
    if (sorted_ns.empty()) {
        return {};
    }
    long double const sum = std::accumulate(sorted_ns.begin(), sorted_ns.end(), 0.0L);
    return DurationStats{
        .mean_us = static_cast<double>(sum / static_cast<long double>(sorted_ns.size()) / 1000.0L),
        .p50_us = microseconds(nearestRank(sorted_ns, 50)),
        .p95_us = microseconds(nearestRank(sorted_ns, 95)),
        .p99_us = microseconds(nearestRank(sorted_ns, 99)),
        .max_us = microseconds(sorted_ns.back()),
    };
}

/// \brief The accumulator of `name` in `accumulators`, nullptr when none.
/// \detail Scope names are mostly string literals, so the same name usually shares its
///   characters' address; that cheap match is tried before comparing the text.
ScopeAccumulator* accumulatorOf(std::vector<ScopeAccumulator>& accumulators,
                                std::string_view name) {
    for (ScopeAccumulator& entry : accumulators) {
        if (entry.first_name.data() == name.data() && entry.first_name.size() == name.size()) {
            return &entry;
        }
    }
    for (ScopeAccumulator& entry : accumulators) {
        if (entry.summary.name == name) {
            return &entry;
        }
    }
    return nullptr;
}

/// \brief summarize over `frames`, each element reached through `frameOf`.
template <typename Frames, typename FrameOf>
ThreadSummary summarizeFrames(std::string_view thread_name, Frames const& frames,
                              FrameOf const& frame_of, std::optional<std::int64_t> budget_ns) {
    ThreadSummary result;
    result.thread_name = std::string(thread_name);
    result.budget_ns = budget_ns;
    result.frames = static_cast<std::int64_t>(frames.size());

    std::vector<std::int64_t> frame_durations;
    frame_durations.reserve(frames.size());
    std::int64_t frame_total_ns = 0;
    for (auto const& element : frames) {
        FrameRecord const& frame = frame_of(element);
        frame_durations.push_back(frame.duration_ns);
        frame_total_ns += frame.duration_ns;
        if (budget_ns.has_value() && frame.duration_ns > *budget_ns) {
            ++result.over_budget;
        }
    }
    if (!frame_durations.empty()) {
        std::vector<std::int64_t> sorted = frame_durations;
        std::ranges::sort(sorted);
        result.frame = sortedDurationStats(sorted);
        std::int64_t const slow_threshold_ns = k_slow_frame_factor * nearestRank(sorted, 50);
        result.slow_frames = std::ranges::count_if(
            frame_durations,
            [slow_threshold_ns](std::int64_t duration) { return duration > slow_threshold_ns; });
    }

    std::vector<ScopeAccumulator> accumulators;
    std::vector<std::size_t> touched;
    for (auto const& element : frames) {
        FrameRecord const& frame = frame_of(element);
        touched.clear();
        for (ScopeEvent const& event : frame.scopes) {
            ScopeAccumulator* found = accumulatorOf(accumulators, event.name);
            if (found == nullptr) {
                ScopeAccumulator entry;
                entry.summary.name = std::string(event.name);
                entry.summary.depth = event.depth;
                entry.first_name = event.name;
                accumulators.push_back(std::move(entry));
                found = &accumulators.back();
            }
            ScopeAccumulator& entry = *found;
            ++entry.summary.calls;
            entry.summary.total_ns += event.duration_ns;
            entry.frame_sum_ns += event.duration_ns;
            if (!entry.in_frame) {
                entry.in_frame = true;
                touched.push_back(static_cast<std::size_t>(found - accumulators.data()));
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

}  // namespace

DurationStats durationStats(std::vector<std::int64_t> durations_ns) {
    std::ranges::sort(durations_ns);
    return sortedDurationStats(durations_ns);
}

ThreadSummary summarize(std::string_view thread_name, std::span<FrameRecord const> frames,
                        std::optional<std::int64_t> budget_ns) {
    return summarizeFrames(
        thread_name, frames, [](FrameRecord const& frame) -> FrameRecord const& { return frame; },
        budget_ns);
}

ThreadSummary summarize(std::string_view thread_name, std::span<FrameRecord const* const> frames,
                        std::optional<std::int64_t> budget_ns) {
    return summarizeFrames(
        thread_name, frames, [](FrameRecord const* frame) -> FrameRecord const& { return *frame; },
        budget_ns);
}

}  // namespace unbound::profile
