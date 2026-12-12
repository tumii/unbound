/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The dedicated server's tick-load telemetry: how long each loop iteration worked and how far
// behind its fixed tick deadline the loop ran, summed over a window of ticks.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "src/unbound/server/input_timing.hpp"

namespace unbound {

/// \brief How many server loop iterations one TickLoadReport covers: 10 s at 100 Hz.
inline constexpr int k_tick_load_window_ticks = 1000;

/// \brief One window of server loop iterations.
/// \detail `ticks` iterations were recorded; `work_avg_ns` and `work_max_ns` are the mean (rounded
///   down) and largest work time; `over_budget` counts the iterations whose work took longer than
///   one physics tick (k_physics_tick_ns); `late` counts the iterations that ended past the next
///   tick's deadline (a backlog above 0: the loop then runs the next tick without sleeping);
///   `worst_backlog_ticks` is the largest backlog in whole ticks (rounded down).
struct TickLoadReport {
    int ticks = 0;
    std::int64_t work_avg_ns = 0;
    std::int64_t work_max_ns = 0;
    int over_budget = 0;
    int late = 0;
    std::int64_t worst_backlog_ticks = 0;
};

/// \brief Sums server loop iterations into one TickLoadReport per `window_ticks` iterations.
class TickLoadMeter {
   public:
    /// \brief A meter reporting every `window_ticks` iterations.
    /// \pre `window_ticks > 0`.
    explicit TickLoadMeter(int window_ticks = k_tick_load_window_ticks);

    /// \brief Records one iteration: `work_ns` its work time (negative counts as 0), `backlog_ns`
    ///   how far the loop is past the next tick's deadline when it is about to sleep (0 or less
    ///   when on time).
    /// \return The window's report on the iteration that completes the window, after which the
    ///   next window starts empty; nullopt on every other iteration.
    [[nodiscard]] std::optional<TickLoadReport> record(std::int64_t work_ns,
                                                       std::int64_t backlog_ns);

   private:
    int m_window_ticks;
    TickLoadReport m_window;
    std::int64_t m_work_sum_ns = 0;
};

/// \brief Whether `report` shows a server that cannot hold its tick rate: at least a tenth of its
///   iterations ran late. False for an empty report. Pure.
[[nodiscard]] bool sustainedOverrun(TickLoadReport const& report);

/// \brief "tick avg=<a>ms max=<m>ms over=<o>/<ticks> late=<l> backlog=<b> players=<players>", the
///   times in ms with two decimals, `backlog` the worst backlog in ticks; when `joiner_rtt_ms` is
///   non-empty, followed by " rtt p50=<p>ms p95=<q>ms" with no decimals. Pure.
/// \detail p50 and p95 are nearest-rank percentiles of `joiner_rtt_ms`: sorted ascending, the
///   element at index `ceil(q * n) - 1` for q = 0.5 and 0.95 (n = 1: both the one value; n = 2:
///   p50 the smaller, p95 the larger). Order of `joiner_rtt_ms` does not matter.
///   When `pooled_slack.count > 0`, the line then ends with " slack p5=<a>ms p50=<b>ms"
///   (slackPercentileTicks at 0.05 and 0.5, times the tick length in whole ms), after the rtt
///   suffix when there is one. With an empty `pooled_slack` the line is exactly the one without it.
/// \pre Every value in `joiner_rtt_ms` is finite and non-negative.
[[nodiscard]] std::string tickLoadLine(TickLoadReport const& report, std::size_t players,
                                       std::span<double const> joiner_rtt_ms = {},
                                       InputSlackStats const& pooled_slack = {});

/// \brief "input agent=<id> coast=<c> late_inputs=<l>/<n> late_actions=<a> refused_late=<r>",
///   then " slack p50=<p>ms min=<m>ms" when `window.slack.count > 0` (p50 by
///   slackPercentileTicks, min the true minimum, both times the tick length in whole ms), then
///   " rtt=<x>ms" (no decimals) when `rtt_ms` holds a value. `l` is slack.late, `n` slack.count.
///   Pure.
/// \pre `rtt_ms`, when set, is finite and non-negative.
[[nodiscard]] std::string inputTimingLine(std::uint64_t agent_id, InputTimingWindow const& window,
                                          std::optional<double> rtt_ms);

}  // namespace unbound
