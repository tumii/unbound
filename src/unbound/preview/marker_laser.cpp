/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/preview/marker_laser.hpp"

#include <algorithm>

#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/world/jet_clearance.hpp"

namespace unbound {

// ISSUE 26-09-30-00 Fix wrist laser and turret beam glow, lag and nits
MarkerLaserHit castMarkerLaser(WorldState const& world, GameMap const& map,
                               std::uint64_t shooter_id, Vec3<Length> const& eye,
                               Vec3<double> const& aim_dir, double range_mm) {
    LaserRayHit const hit = castLaserRay(world.agents, map, shooter_id, eye, aim_dir, range_mm,
                                         k_marker_laser_solid_step_mm);
    if (!hit.solid) return MarkerLaserHit{hit.end, hit.agent_id, hit.agent_id.has_value()};
    Vec3<double> const eye_mm{eye.x.numerical_value_in(mm), eye.y.numerical_value_in(mm),
                              eye.z.numerical_value_in(mm)};
    Vec3<double> const end_mm{hit.end.x.numerical_value_in(mm), hit.end.y.numerical_value_in(mm),
                              hit.end.z.numerical_value_in(mm)};
    double hi = dot(end_mm - eye_mm, aim_dir);
    double lo = std::max(0.0, hi - k_marker_laser_solid_step_mm);
    while (hi - lo > k_marker_laser_surface_tolerance_mm) {
        double const mid = 0.5 * (lo + hi);
        bool const solid = clearanceAlong(map, eye_mm + aim_dir * mid, aim_dir, 1.0, 2.0, 0.0).hit;
        (solid ? hi : lo) = mid;
    }
    return MarkerLaserHit{eye + aim_dir * (lo * mm), std::nullopt, true};
}

}  // namespace unbound
