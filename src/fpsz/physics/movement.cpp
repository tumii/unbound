#include "src/fpsz/physics/movement.hpp"

#include <algorithm>
#include <cmath>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {

namespace {

Vec3d tangentialVelocity(const Vec3d& velocity, const Vec3d& ground_normal) {
    return velocity - ground_normal * dot(velocity, ground_normal);
}

// Full leg-drive strength up to k_ski_min_speed_mm_per_second, fading linearly
// to zero by k_run_top_speed_mm_per_second -- the same two speeds that bound
// "skiing isn't worth it yet" already, reused here so drive phases out
// smoothly across that range instead of vanishing the instant skiing
// engages (a hard cliff there either stalls a slow uphill climb right
// at the threshold, or makes speed oscillate around it).
double driveAccelMagnitude(double speed) {
    if (speed <= k_ski_min_speed_mm_per_second) return k_run_accel_mm_per_second2;
    if (speed >= k_run_top_speed_mm_per_second) return 0.0;
    const double t = (speed - k_ski_min_speed_mm_per_second) /
                     (k_run_top_speed_mm_per_second - k_ski_min_speed_mm_per_second);
    return k_run_accel_mm_per_second2 * (1.0 - t);
}

}  // namespace

Vec3d walkDriveAccel(const Vec3d& velocity, const Vec3d& ground_normal,
                     const Vec3d& walk_direction) {
    if (dot(walk_direction, walk_direction) < 1e-9) return Vec3d{};
    const double magnitude = driveAccelMagnitude(std::sqrt(dot(velocity, velocity)));
    if (magnitude <= 0.0) return Vec3d{};
    const Vec3d on_slope =
        normalized(walk_direction - ground_normal * dot(walk_direction, ground_normal));
    return on_slope * magnitude;
}

Vec3d groundModeAccel(const Vec3d& velocity, const Vec3d& ground_normal,
                      const Vec3d& walk_direction, bool suppress_stiction) {
    const Vec3d tangential = tangentialVelocity(velocity, ground_normal);
    const double tangential_speed = std::sqrt(dot(tangential, tangential));
    const bool walking = dot(walk_direction, walk_direction) > 1e-9;

    // Standing/stiction: no direction held and already slow -- add extra
    // deceleration on top of normal friction (0 extra at the threshold,
    // increasing linearly down to v=0 -- see k_stiction_max_decel_mm_per_second2
    // in constants.hpp for why it must be additive, not a replacement).
    // Clamped so a single tick can't decelerate past zero into the
    // opposite direction, which would oscillate forever instead of
    // settling.
    double friction_decel_magnitude = k_ground_friction_coeff * tangential_speed;
    if (!walking && !suppress_stiction && tangential_speed < k_stiction_speed_mm_per_second) {
        friction_decel_magnitude += k_stiction_max_decel_mm_per_second2 *
                                    (1.0 - tangential_speed / k_stiction_speed_mm_per_second);
    }
    const double max_decel_this_tick = tangential_speed / k_physics_tick_seconds;
    friction_decel_magnitude = std::min(friction_decel_magnitude, max_decel_this_tick);
    return normalized(tangential) * -friction_decel_magnitude;
}

Vec3d skiOmnidirectionalAccel(const Vec3d& velocity, const Vec3d& ground_normal) {
    const Vec3d tangential = tangentialVelocity(velocity, ground_normal);
    return tangential * -k_ski_friction_coeff;
}

Vec3d skiDirectionalAccel(const Vec3d& velocity, const Vec3d& ground_normal,
                          const Vec3d& ski_direction) {
    const Vec3d omni = skiOmnidirectionalAccel(velocity, ground_normal);
    return ski_direction * dot(omni, ski_direction);
}

Vec3d jumpImpulse(const Vec3d& ground_normal, const Vec3d& horizontal_direction) {
    Vec3d impulse = ground_normal * k_jump_impulse_mm_per_second;
    if (dot(horizontal_direction, horizontal_direction) > 1e-9) {
        impulse =
            impulse + normalized(horizontal_direction) * k_jump_directional_boost_mm_per_second;
    }
    return impulse;
}

}  // namespace fpsz
