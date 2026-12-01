/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unbound::profile {

/// \brief Deepest nesting a frame records: a scope opened while k_max_depth scopes are open records
///   nothing (and its close changes nothing).
inline constexpr std::uint8_t k_max_depth = 16;
/// \brief How far back a live summary looks.
inline constexpr std::int64_t k_live_window_ns = 2'000'000'000;
/// \brief How often a thread republishes its live summary.
inline constexpr std::int64_t k_live_publish_period_ns = 500'000'000;
/// \brief How many recent frame durations a live summary carries for the plot.
inline constexpr std::size_t k_live_history_frames = 240;
/// \brief How much a capturing client keeps per thread.
inline constexpr std::int64_t k_capture_retain_ns = 60'000'000'000;
/// \brief How long after a thread's first frame its frames stay out of a capture.
inline constexpr std::int64_t k_capture_warmup_ns = 2'000'000'000;
/// \brief The main thread's budget: one 60 Hz frame.
inline constexpr std::int64_t k_main_frame_budget_ns = 16'666'667;
/// \brief A frame longer than this many times the median frame is a slow frame.
inline constexpr std::int64_t k_slow_frame_factor = 2;

/// \brief One closed scope: its name, start (steady clock ns since epoch), duration and depth
///   (0 = directly in the frame, 1 = inside a depth-0 scope, ...).
struct ScopeEvent {
    std::string_view name;
    std::int64_t start_ns = 0;
    std::int64_t duration_ns = 0;
    std::uint8_t depth = 0;
};

/// \brief One frame of one thread: its start, duration and its scopes in open order.
struct FrameRecord {
    std::int64_t start_ns = 0;
    std::int64_t duration_ns = 0;
    std::vector<ScopeEvent> scopes;
};

/// \brief The frames one thread hands to a writer, with its name and frame budget.
struct ThreadCapture {
    std::string thread_name;
    std::optional<std::int64_t> budget_ns;
    std::vector<FrameRecord> frames;
};

/// \brief Mean, nearest-rank p50/p95/p99 and max of a set of durations, in microseconds.
struct DurationStats {
    double mean_us = 0.0;
    double p50_us = 0.0;
    double p95_us = 0.0;
    double p99_us = 0.0;
    double max_us = 0.0;
};

/// \brief One scope name's cost over a set of frames (see `summarize`).
struct ScopeSummary {
    std::string name;
    std::uint8_t depth = 0;
    std::int64_t calls = 0;
    std::int64_t frames_with = 0;
    std::int64_t total_ns = 0;
    double share = 0.0;
    DurationStats per_frame;
};

/// \brief One thread's cost over a set of frames (see `summarize`).
struct ThreadSummary {
    std::string thread_name;
    std::int64_t frames = 0;
    std::optional<std::int64_t> budget_ns;
    std::int64_t over_budget = 0;
    std::int64_t slow_frames = 0;
    DurationStats frame;
    std::vector<ScopeSummary> scopes;
};

/// \brief What the HUD shows of one thread: the summary of the live window and the most recent
///   frame durations in ms, oldest first.
struct LiveProfile {
    ThreadSummary summary;
    std::vector<float> recent_frame_ms;
};

}  // namespace unbound::profile
