#include "src/unbound/app/projectile_tracer.hpp"

#include <algorithm>
#include <cmath>

namespace unbound::app {

render3d::Vec3 lerpVec3(render3d::Vec3 const& a, render3d::Vec3 const& b, double t) {
    return a + (b - a) * t;
}

std::vector<TracerSample> buildTracerStreak(std::span<TracerPathPoint const> path_head_first,
                                            TracerParams const& params, std::int64_t window_ns,
                                            std::int64_t now_ns) {
    std::vector<TracerSample> samples;
    if (path_head_first.size() < 2 || window_ns <= 0) return samples;

    double const window_ns_d = static_cast<double>(window_ns);
    double const fill_step_mm = std::max(params.fill_step_mm, 1.0);
    for (std::size_t i = 0; i + 1 < path_head_first.size(); ++i) {
        TracerPathPoint const& a = path_head_first[i];      // newer endpoint
        TracerPathPoint const& b = path_head_first[i + 1];  // older endpoint
        double const seg_len_mm = render3d::length(b.position - a.position);
        if (seg_len_mm <= 0.0) continue;

        int const fills = std::clamp(static_cast<int>(std::ceil(seg_len_mm / fill_step_mm)), 1,
                                     params.max_fill_per_segment);
        bool reached_tail = false;
        for (int j = 1; j <= fills; ++j) {
            double const along = static_cast<double>(j) / static_cast<double>(fills);
            // Interpolate the timestamp too, so the fade keys on age (b is
            // older, so age grows toward the tail).
            double const t_ns = static_cast<double>(a.timestamp_ns) +
                                static_cast<double>(b.timestamp_ns - a.timestamp_ns) * along;
            double const age_ns = static_cast<double>(now_ns) - t_ns;
            if (age_ns >= window_ns_d) {
                reached_tail = true;
                break;
            }
            double const remaining = 1.0 - age_ns / window_ns_d;  // 1 at head, 0 at window edge
            double const radius_scale =
                params.tail_radius_scale + (1.0 - params.tail_radius_scale) * remaining;
            samples.push_back(TracerSample{lerpVec3(a.position, b.position, along),
                                           params.base_radius_mm * radius_scale,
                                           params.head_alpha * static_cast<float>(remaining)});
        }
        if (reached_tail) break;
    }
    return samples;
}

}  // namespace unbound::app
