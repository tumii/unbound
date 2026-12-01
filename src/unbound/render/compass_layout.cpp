/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/compass_layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace unbound::render {

namespace {

/// \brief `angle` folded into `(-pi, pi]`, for any real input (any number of full turns off).
double wrapToPi(double angle) {
    double const two_pi = 2.0 * std::numbers::pi;
    double wrapped = std::fmod(angle + std::numbers::pi, two_pi);
    if (wrapped < 0.0) wrapped += two_pi;
    return wrapped - std::numbers::pi;
}

struct HeadingTick {
    double bearing_rad = 0.0;
    CompassMarkKind kind = CompassMarkKind::k_minor;
    char const* label = "";
};

/// \brief The 24 fixed heading ticks every 15 degrees, E at bearing 0 (index 0), going
///   counter-clockwise -- index `3*n` is the n-th major (E, NE, N, NW, W, SW, S, SE).
std::array<HeadingTick, 24> const& headingTicks() {
    static std::array<char const*, 8> const k_major_labels{"E", "NE", "N", "NW",
                                                           "W", "SW", "S", "SE"};
    static std::array<HeadingTick, 24> const k_ticks = [] {
        std::array<HeadingTick, 24> t{};
        for (int k = 0; k < 24; ++k) {
            double const bearing = static_cast<double>(k) * (std::numbers::pi / 12.0);
            bool const major = k % 3 == 0;
            t[static_cast<std::size_t>(k)] =
                HeadingTick{bearing, major ? CompassMarkKind::k_major : CompassMarkKind::k_minor,
                            major ? k_major_labels[static_cast<std::size_t>(k / 3)] : ""};
        }
        return t;
    }();
    return k_ticks;
}

}  // namespace

std::vector<CompassMark> compassMarks(double view_yaw_rad, double fov_rad,
                                      std::span<CompassTarget const> targets) {
    double const half_fov = fov_rad * 0.5;
    std::vector<CompassMark> marks;
    for (HeadingTick const& tick : headingTicks()) {
        double const delta = wrapToPi(tick.bearing_rad - view_yaw_rad);
        if (std::abs(delta) > half_fov) continue;
        CompassMark mark;
        mark.kind = tick.kind;
        mark.x_frac = static_cast<float>(0.5 - delta / fov_rad);
        mark.label = tick.label;
        marks.push_back(mark);
    }
    std::stable_sort(marks.begin(), marks.end(), [](CompassMark const& a, CompassMark const& b) {
        return a.x_frac < b.x_frac;
    });
    for (CompassTarget const& target : targets) {
        double const delta = wrapToPi(target.bearing_rad - view_yaw_rad);
        CompassMark mark;
        mark.kind = CompassMarkKind::k_target;
        mark.team_id = target.team_id;
        if (std::abs(delta) <= half_fov) {
            mark.x_frac = static_cast<float>(0.5 - delta / fov_rad);
        } else {
            mark.side = delta > 0.0 ? -1 : 1;
        }
        marks.push_back(mark);
    }
    return marks;
}

}  // namespace unbound::render
