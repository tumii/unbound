#include "src/unbound/physics/launch_clearance.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "src/unbound/physics/projectile.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief `mm_per_s` rounded to the nearest whole mm/s.
ExactSpeed roundedSpeed(double mm_per_s) {
    return static_cast<std::int64_t>(std::llround(mm_per_s)) * (mm / s);
}

}  // namespace

Vec3Point<ExactLength> launchSafePoint(PlayerState const& author, Vec3Point<ExactLength> origin) {
    Capsule const capsule = suitCapsule(author.spawn.suit_type);
    Vec3Point<ExactLength> const feet = author.live.body.prev_position;
    double const r = capsule.radius_mm.numerical_value_in(mm);
    double const h = capsule.heightMm().numerical_value_in(mm);
    double const feet_z = static_cast<double>(feet.z.numerical_value_in(mm));
    double const z = std::clamp(static_cast<double>(origin.z.numerical_value_in(mm)), feet_z + r,
                                feet_z + h - r);
    return {feet.x, feet.y, static_cast<std::int64_t>(std::llround(z)) * mm};
}

ProjectileState clearLaunchStart(ProjectileState round, PlayerState const& author,
                                 GameMap const& map, std::span<StructurePrimitive const> solids,
                                 MovementConstraint const& constraint) {
    Vec3Point<ExactLength> const origin = round.live.position;
    Vec3Point<ExactLength> const safe = launchSafePoint(author, origin);
    auto const gap = origin - safe;
    if (gap.x == 0 * mm && gap.y == 0 * mm && gap.z == 0 * mm) return round;
    double const tick_s = k_physics_tick.numerical_value_in(s);
    ProjectileState probe = round;
    probe.live.position = safe;
    probe.live.prev_position = safe;
    probe.live.velocity = {
        roundedSpeed(static_cast<double>(gap.x.numerical_value_in(mm)) / tick_s),
        roundedSpeed(static_cast<double>(gap.y.numerical_value_in(mm)) / tick_s),
        roundedSpeed(static_cast<double>(gap.z.numerical_value_in(mm)) / tick_s)};
    ProjectileState const swept =
        stepProjectile(probe, map, round.spawn.spawn_timestamp, constraint, solids);
    auto const miss = origin - swept.live.position;
    double const dx = static_cast<double>(miss.x.numerical_value_in(mm));
    double const dy = static_cast<double>(miss.y.numerical_value_in(mm));
    double const dz = static_cast<double>(miss.z.numerical_value_in(mm));
    if (std::sqrt(dx * dx + dy * dy + dz * dz) <= k_launch_clear_tolerance_mm) return round;
    round.live.position = safe;
    round.live.prev_position = safe;
    return round;
}

}  // namespace unbound
