/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/tick_load.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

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

std::string tickLoadLine(TickLoadReport const& report, std::size_t players) {
    std::array<char, 160> line{};
    std::snprintf(line.data(), line.size(),
                  "tick avg=%.2fms max=%.2fms over=%d/%d late=%d backlog=%lld players=%zu",
                  static_cast<double>(report.work_avg_ns) / 1e6,
                  static_cast<double>(report.work_max_ns) / 1e6, report.over_budget, report.ticks,
                  report.late, static_cast<long long>(report.worst_backlog_ticks), players);
    return line.data();
}

}  // namespace unbound
