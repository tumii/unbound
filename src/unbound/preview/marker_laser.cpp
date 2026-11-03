#include "src/unbound/preview/marker_laser.hpp"

#include "src/unbound/physics/laser_ray.hpp"

namespace unbound {

// ISSUE 26-09-30-00 Fix wrist laser and turret beam glow, lag and nits
MarkerLaserHit castMarkerLaser(WorldState const& world, GameMap const& map,
                               std::uint64_t shooter_id, Vec3<Length> const& eye,
                               Vec3<double> const& aim_dir, double range_mm) {
    LaserRayHit const hit = castLaserRay(world.agents, map, shooter_id, eye, aim_dir, range_mm,
                                         k_marker_laser_solid_step_mm);
    return MarkerLaserHit{hit.end, hit.agent_id, hit.agent_id.has_value() || hit.solid};
}

}  // namespace unbound
