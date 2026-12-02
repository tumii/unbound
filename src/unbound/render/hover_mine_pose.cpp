/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hover_mine_pose.hpp"

#include <algorithm>
#include <numbers>

namespace unbound::render {

namespace {

std::int64_t phaseNs(std::uint64_t id, std::int64_t period_ns) {
    std::uint64_t const product = id * 0x9E3779B97F4A7C15ull;
    return static_cast<std::int64_t>(product % static_cast<std::uint64_t>(period_ns));
}

double angleForPeriod(std::int64_t clamped_t_ns, std::uint64_t id, std::int64_t period_ns) {
    std::int64_t const elapsed_ns = (clamped_t_ns + phaseNs(id, period_ns)) % period_ns;
    return 2.0 * std::numbers::pi * static_cast<double>(elapsed_ns) /
           static_cast<double>(period_ns);
}

}  // namespace

HoverMinePose hoverMinePose(std::int64_t t_ns, std::uint64_t id) {
    std::int64_t const clamped_t_ns = std::max<std::int64_t>(0, t_ns);
    HoverMinePose pose;
    pose.horizontal_pitch_rad = angleForPeriod(clamped_t_ns, id, k_hover_mine_pitch_period_ns);
    pose.vertical_yaw_rad = angleForPeriod(clamped_t_ns, id, k_hover_mine_yaw_period_ns);
    return pose;
}

}  // namespace unbound::render
