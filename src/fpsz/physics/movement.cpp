#include "src/fpsz/physics/movement.hpp"

#include <algorithm>
#include <cmath>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {

namespace {

Vec3d TangentialVelocity(const Vec3d& velocity, const Vec3d& ground_normal) {
    return velocity - ground_normal * Dot(velocity, ground_normal);
}

// Full leg-drive strength up to kSkiMinSpeedMmPerSecond, fading linearly
// to zero by kRunTopSpeedMmPerSecond -- the same two speeds that bound
// "skiing isn't worth it yet" already, reused here so drive phases out
// smoothly across that range instead of vanishing the instant skiing
// engages (a hard cliff there either stalls a slow uphill climb right
// at the threshold, or makes speed oscillate around it).
double DriveAccelMagnitude(double speed) {
    if (speed <= kSkiMinSpeedMmPerSecond) return kRunAccelMmPerSecond2;
    if (speed >= kRunTopSpeedMmPerSecond) return 0.0;
    const double t = (speed - kSkiMinSpeedMmPerSecond) /
                      (kRunTopSpeedMmPerSecond - kSkiMinSpeedMmPerSecond);
    return kRunAccelMmPerSecond2 * (1.0 - t);
}

}  // namespace

Vec3d WalkDriveAccel(const Vec3d& velocity, const Vec3d& ground_normal,
                    const Vec3d& walk_direction) {
    if (Dot(walk_direction, walk_direction) < 1e-9) return Vec3d{};
    const double magnitude = DriveAccelMagnitude(std::sqrt(Dot(velocity, velocity)));
    if (magnitude <= 0.0) return Vec3d{};
    const Vec3d on_slope =
        Normalized(walk_direction - ground_normal * Dot(walk_direction, ground_normal));
    return on_slope * magnitude;
}

Vec3d GroundModeAccel(const Vec3d& velocity, const Vec3d& ground_normal,
                      const Vec3d& walk_direction, bool suppress_stiction) {
    const Vec3d tangential = TangentialVelocity(velocity, ground_normal);
    const double tangential_speed = std::sqrt(Dot(tangential, tangential));
    const bool walking = Dot(walk_direction, walk_direction) > 1e-9;

    // Standing/stiction: no direction held and already slow -- add extra
    // deceleration on top of normal friction (0 extra at the threshold,
    // increasing linearly down to v=0 -- see kStictionMaxDecelMmPerSecond2
    // in constants.hpp for why it must be additive, not a replacement).
    // Clamped so a single tick can't decelerate past zero into the
    // opposite direction, which would oscillate forever instead of
    // settling.
    double friction_decel_magnitude = kGroundFrictionCoeff * tangential_speed;
    if (!walking && !suppress_stiction && tangential_speed < kStictionSpeedMmPerSecond) {
        friction_decel_magnitude += kStictionMaxDecelMmPerSecond2 *
                                     (1.0 - tangential_speed / kStictionSpeedMmPerSecond);
    }
    const double max_decel_this_tick = tangential_speed / kPhysicsTickSeconds;
    friction_decel_magnitude = std::min(friction_decel_magnitude, max_decel_this_tick);
    return Normalized(tangential) * -friction_decel_magnitude;
}

Vec3d SkiOmnidirectionalAccel(const Vec3d& velocity, const Vec3d& ground_normal) {
    const Vec3d tangential = TangentialVelocity(velocity, ground_normal);
    return tangential * -kSkiFrictionCoeff;
}

Vec3d SkiDirectionalAccel(const Vec3d& velocity, const Vec3d& ground_normal,
                          const Vec3d& ski_direction) {
    const Vec3d omni = SkiOmnidirectionalAccel(velocity, ground_normal);
    return ski_direction * Dot(omni, ski_direction);
}

Vec3d JumpImpulse(const Vec3d& ground_normal, const Vec3d& horizontal_direction) {
    Vec3d impulse = ground_normal * kJumpImpulseMmPerSecond;
    if (Dot(horizontal_direction, horizontal_direction) > 1e-9) {
        impulse = impulse + Normalized(horizontal_direction) * kJumpDirectionalBoostMmPerSecond;
    }
    return impulse;
}

}  // namespace fpsz
