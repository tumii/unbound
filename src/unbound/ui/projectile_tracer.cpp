/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/projectile_tracer.hpp"

#include <algorithm>
#include <cmath>

namespace unbound::ui {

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

namespace {

/// \brief `t` (an age/window fraction) clamped to the domain the radius/alpha ramps below assume.
[[nodiscard]] double clampUnit(double t) { return std::clamp(t, 0.0, 1.0); }

/// \brief `buildTracerCones`'s own radius ramp at fraction `t` (0 at the head, 1 at the window
///   edge) -- the same `base * lerp(1, tail_radius_scale, t)` shape `buildTracerStreak` uses.
[[nodiscard]] double coneRadiusAtT(TracerParams const& params, double t) {
    return params.base_radius_mm * (1.0 + (params.tail_radius_scale - 1.0) * t);
}

/// \brief `buildTracerCones`'s own alpha ramp at fraction `t`: full `head_alpha` at the head,
///   0 at the window edge.
[[nodiscard]] float coneAlphaAtT(TracerParams const& params, double t) {
    return params.head_alpha * static_cast<float>(1.0 - t);
}

}  // namespace

std::vector<TracerCone> buildTracerCones(std::span<TracerPathPoint const> path_head_first,
                                         TracerParams const& params, std::int64_t window_ns,
                                         std::int64_t now_ns) {
    std::vector<TracerCone> cones;
    if (path_head_first.size() < 2 || window_ns <= 0) return cones;

    double const window_ns_d = static_cast<double>(window_ns);
    for (std::size_t i = 0; i + 1 < path_head_first.size(); ++i) {
        TracerPathPoint const& a = path_head_first[i];      // newer endpoint
        TracerPathPoint const& b = path_head_first[i + 1];  // older endpoint
        double const age_a_ns = static_cast<double>(now_ns - a.timestamp_ns);
        double const age_b_ns = static_cast<double>(now_ns - b.timestamp_ns);
        // Ages are non-decreasing along the path (non-increasing timestamps), so once the newer
        // endpoint itself is past the window every remaining pair is too -- stop rather than skip.
        if (age_a_ns >= window_ns_d) break;

        double const t_a = clampUnit(age_a_ns / window_ns_d);
        double const start_radius_mm = coneRadiusAtT(params, t_a);
        float const start_alpha = coneAlphaAtT(params, t_a);

        render3d::Vec3 end_position = b.position;
        double end_radius_mm;
        float end_alpha;
        bool const straddles_edge = age_b_ns > window_ns_d;
        if (straddles_edge) {
            // Cut the segment where its age crosses the window edge, linear in time.
            double const clip_t = (window_ns_d - age_a_ns) / (age_b_ns - age_a_ns);
            end_position = lerpVec3(a.position, b.position, clip_t);
            end_radius_mm = coneRadiusAtT(params, 1.0);
            end_alpha = coneAlphaAtT(params, 1.0);
        } else {
            double const t_b = clampUnit(age_b_ns / window_ns_d);
            end_radius_mm = coneRadiusAtT(params, t_b);
            end_alpha = coneAlphaAtT(params, t_b);
        }

        if (render3d::length(end_position - a.position) > 0.0) {
            cones.push_back(TracerCone{a.position, end_position, start_radius_mm, end_radius_mm,
                                       start_alpha, end_alpha});
        }
        if (straddles_edge) break;
    }
    return cones;
}

}  // namespace unbound::ui
