/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/heightfield_pick.hpp"

#include <algorithm>

#include "src/unbound/world/map_data.hpp"

namespace unbound::render3d {

HeightfieldHit intersectRayWithHeightfield(Ray const& ray, GameMap const& map,
                                           double max_distance_mm, double step_mm) {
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

    step_mm = std::max(step_mm, 1.0);  // guard a zero/negative step from stalling
    double t_prev = 0.0;               // last sample known to be ABOVE the terrain
    for (double t = step_mm; t <= max_distance_mm; t += step_mm) {
        Vec3 const p = ray.origin + dir * t;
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
                              double step_mm) {
    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, max_distance_mm, step_mm);
    if (hit.hit) return hit.point;
    return ray.origin + normalized(ray.direction) * max_distance_mm;
}

}  // namespace unbound::render3d
