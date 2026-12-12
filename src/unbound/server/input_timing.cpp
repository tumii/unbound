/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/input_timing.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

std::int64_t inputArrivalSlackTicks(TickPoint newest_tag, TickPoint world_tick) {
    std::int64_t const tag_ns = toNanos(newest_tag);
    std::int64_t const next_ns = toNanos(world_tick) + k_physics_tick_ns;
    std::int64_t const span_ns = k_slack_clamp_ticks * k_physics_tick_ns;
    if (tag_ns >= next_ns + span_ns) return k_slack_clamp_ticks;
    if (tag_ns < next_ns - span_ns) return -k_slack_clamp_ticks;
    std::int64_t const diff_ns = tag_ns - next_ns;
    std::int64_t ticks = diff_ns / k_physics_tick_ns;
    if (diff_ns % k_physics_tick_ns < 0) --ticks;
    return ticks;
}

void addSlackSample(InputSlackStats* stats, std::int64_t slack_ticks) {
    if (stats->count == 0 || slack_ticks < stats->min_ticks) stats->min_ticks = slack_ticks;
    ++stats->count;
    if (slack_ticks < 0) ++stats->late;
    std::int64_t const bin = std::clamp(slack_ticks, k_slack_bin_min_ticks, k_slack_bin_max_ticks) -
                             k_slack_bin_min_ticks;
    ++stats->bins[static_cast<std::size_t>(bin)];
}

void mergeSlack(InputSlackStats* into, InputSlackStats const& from) {
    if (from.count == 0) return;
    into->min_ticks = into->count == 0 ? from.min_ticks : std::min(into->min_ticks, from.min_ticks);
    into->count += from.count;
    into->late += from.late;
    for (std::size_t i = 0; i < into->bins.size(); ++i) into->bins[i] += from.bins[i];
}

void mergeInputTiming(InputTimingWindow* into, InputTimingWindow const& from) {
    into->coasted_ticks += from.coasted_ticks;
    into->late_actions += from.late_actions;
    into->refused_late += from.refused_late;
    mergeSlack(&into->slack, from.slack);
}

std::optional<std::int64_t> slackPercentileTicks(InputSlackStats const& stats, double q) {
    if (stats.count == 0) return std::nullopt;
    auto const rank = std::max<std::int64_t>(
        1, static_cast<std::int64_t>(std::ceil(q * static_cast<double>(stats.count))));
    std::int64_t seen = 0;
    for (std::size_t i = 0; i < stats.bins.size(); ++i) {
        seen += stats.bins[i];
        if (seen >= rank) return k_slack_bin_min_ticks + static_cast<std::int64_t>(i);
    }
    return k_slack_bin_max_ticks;
}

bool inputTimingLate(InputTimingWindow const& window) {
    return window.coasted_ticks > 0 || window.late_actions > 0 || window.refused_late > 0 ||
           window.slack.late > 0;
}

void UplinkSlackWindow::observe(std::uint64_t host_tick, std::int64_t sample_ticks) {
    auto const value = static_cast<std::int8_t>(std::clamp(
        sample_ticks, -k_uplink_slack_wire_bound_ticks, k_uplink_slack_wire_bound_ticks));
    auto const window = static_cast<std::uint64_t>(k_uplink_slack_window_ticks);
    while (!m_per_tick.empty() && host_tick - m_per_tick.front().first >= window) {
        m_per_tick.pop_front();
    }
    if (!m_per_tick.empty() && m_per_tick.back().first == host_tick) {
        m_per_tick.back().second = std::min(m_per_tick.back().second, value);
        return;
    }
    m_per_tick.emplace_back(host_tick, value);
}

std::optional<std::int8_t> UplinkSlackWindow::minimum(std::uint64_t now_host_tick) const {
    auto const window = static_cast<std::uint64_t>(k_uplink_slack_window_ticks);
    std::optional<std::int8_t> smallest;
    for (auto const& [tick, value] : m_per_tick) {
        if (now_host_tick - tick >= window) continue;
        if (!smallest || value < *smallest) smallest = value;
    }
    return smallest;
}

void UplinkSlackWindow::reset() { m_per_tick.clear(); }

}  // namespace unbound
