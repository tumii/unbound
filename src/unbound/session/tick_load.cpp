/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/tick_load.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

TickLoadMeter::TickLoadMeter(int window_ticks) : m_window_ticks(window_ticks) {}

std::optional<TickLoadReport> TickLoadMeter::record(std::int64_t work_ns, std::int64_t backlog_ns) {
    std::int64_t const work = std::max<std::int64_t>(work_ns, 0);
    ++m_window.ticks;
    m_work_sum_ns += work;
    m_window.work_max_ns = std::max(m_window.work_max_ns, work);
    if (work > k_physics_tick_ns) ++m_window.over_budget;
    if (backlog_ns > 0) {
        ++m_window.late;
        m_window.worst_backlog_ticks =
            std::max(m_window.worst_backlog_ticks, backlog_ns / k_physics_tick_ns);
    }
    if (m_window.ticks < m_window_ticks) return std::nullopt;
    TickLoadReport report = m_window;
    report.work_avg_ns = m_work_sum_ns / report.ticks;
    m_window = TickLoadReport{};
    m_work_sum_ns = 0;
    return report;
}

bool sustainedOverrun(TickLoadReport const& report) {
    return report.ticks > 0 && report.late * 10 >= report.ticks;
}

namespace {

/// \brief The nearest-rank `q` percentile of the ascending `sorted`: the element at index
///   `ceil(q * n) - 1`.
/// \pre `sorted` is non-empty and ascending; `0 < q <= 1`.
double nearestRank(std::vector<double> const& sorted, double q) {
    auto const rank = static_cast<std::size_t>(std::ceil(q * static_cast<double>(sorted.size())));
    return sorted[std::max<std::size_t>(rank, 1) - 1];
}

}  // namespace

std::string tickLoadLine(TickLoadReport const& report, std::size_t players,
                         std::span<double const> joiner_rtt_ms) {
    std::array<char, 200> line{};
    int const written = std::snprintf(
        line.data(), line.size(),
        "tick avg=%.2fms max=%.2fms over=%d/%d late=%d backlog=%lld players=%zu",
        static_cast<double>(report.work_avg_ns) / 1e6,
        static_cast<double>(report.work_max_ns) / 1e6, report.over_budget, report.ticks,
        report.late, static_cast<long long>(report.worst_backlog_ticks), players);
    if (!joiner_rtt_ms.empty() && written > 0 && static_cast<std::size_t>(written) < line.size()) {
        std::vector<double> sorted(joiner_rtt_ms.begin(), joiner_rtt_ms.end());
        std::ranges::sort(sorted);
        std::snprintf(line.data() + written, line.size() - static_cast<std::size_t>(written),
                      " rtt p50=%.0fms p95=%.0fms", nearestRank(sorted, 0.5),
                      nearestRank(sorted, 0.95));
    }
    return line.data();
}

}  // namespace unbound
