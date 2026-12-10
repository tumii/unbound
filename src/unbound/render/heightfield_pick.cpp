/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/heightfield_pick.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/unbound/world/map_data.hpp"

namespace unbound::render3d {

namespace {

/// \brief Largest distance up to which sums of whole-millimetre steps stay exact in a double.
constexpr double k_exact_step_sum_limit_mm = 9'007'199'254'740'992.0;

}  // namespace

double heightfieldTopMm(GameMap const& map) {
    double top_mm = -std::numeric_limits<double>::infinity();
    if (map.layers.empty()) return std::numeric_limits<double>::infinity();
    for (float const height_m : map.layers[0].heights_m) {
        if (std::isfinite(height_m))
            top_mm = std::max(top_mm, static_cast<double>(height_m) * 1000.0);
    }
    return std::isfinite(top_mm) ? top_mm : std::numeric_limits<double>::infinity();
}

HeightfieldHit intersectRayWithHeightfield(Ray const& ray, GameMap const& map,
                                           double max_distance_mm, double step_mm,
                                           double ground_top_mm) {
    // Signed height of the ray above the ground at a world point (>0 above the
    // terrain, <=0 at/below it).
    auto const above_ground = [&](Vec3 const& p) {
        return p.z - toMillimetersF64(
                         sampleGround(map, milliMetersF64(p.x), milliMetersF64(p.y)).height_mm);
    };

    Vec3 const dir = normalized(ray.direction);

    // Origin already at/under the terrain: return it directly (see header).
    if (above_ground(ray.origin) <= 0.0) {
        return {ray.origin, true};
    }

    // Guard a zero/negative step from stalling.
    step_mm = std::max(step_mm, 1.0);
    double const top_mm = ground_top_mm + k_heightfield_top_slack_mm;
    // Last sample known to be ABOVE the terrain.
    double t_prev = 0.0;
    double t_first = step_mm;
    // A descending ray from above every corner: the samples before index first_index lie higher
    // than top_mm and cannot cross. Whole-millimetre steps make index * step_mm equal to the
    // running sum the loop would have reached.
    if (dir.z < 0.0 && ray.origin.z > top_mm && step_mm == std::floor(step_mm) &&
        max_distance_mm <= k_exact_step_sum_limit_mm) {
        double const first_index = std::floor((ray.origin.z - top_mm) / (-dir.z * step_mm));
        if (first_index > 1.0) {
            if (first_index * step_mm > max_distance_mm) return {};
            t_prev = (first_index - 1.0) * step_mm;
            t_first = first_index * step_mm;
        }
    }
    for (double t = t_first; t <= max_distance_mm; t += step_mm) {
        Vec3 const p = ray.origin + dir * t;
        // A level or rising ray above every corner stays above the terrain from here on.
        if (dir.z >= 0.0 && p.z > top_mm) return {};
        if (above_ground(p) <= 0.0) {
            // Crossing bracketed in (t_prev, t]: t_prev is above, t is at/below.
            double lo = t_prev;
            double hi = t;
            for (int i = 0; i < k_heightfield_refine_iterations; ++i) {
                double const mid = 0.5 * (lo + hi);
                if (above_ground(ray.origin + dir * mid) > 0.0) {
                    lo = mid;
                } else {
                    hi = mid;
                }
            }
            return {ray.origin + dir * (0.5 * (lo + hi)), true};
        }
        t_prev = t;
    }
    return {};  // never crossed below the terrain within max_distance_mm
}

Vec3 heightfieldHitOrFarPoint(Ray const& ray, GameMap const& map, double max_distance_mm,
                              double step_mm, double ground_top_mm) {
    HeightfieldHit const hit =
        intersectRayWithHeightfield(ray, map, max_distance_mm, step_mm, ground_top_mm);
    if (hit.hit) return hit.point;
    return ray.origin + normalized(ray.direction) * max_distance_mm;
}

}  // namespace unbound::render3d
