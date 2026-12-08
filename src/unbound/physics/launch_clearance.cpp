/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

/// \brief Euclidean length of `d` in mm.
double lengthMm(Vec3<ExactLength> const& d) {
    double const dx = static_cast<double>(d.x.numerical_value_in(mm));
    double const dy = static_cast<double>(d.y.numerical_value_in(mm));
    double const dz = static_cast<double>(d.z.numerical_value_in(mm));
    return std::sqrt(dx * dx + dy * dy + dz * dz);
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
                                 GameMap const& map, SolidSet solids) {
    Vec3Point<ExactLength> const origin = round.live.position;
    Vec3Point<ExactLength> const safe = launchSafePoint(author, origin);
    double const tick_s = k_physics_tick.numerical_value_in(s);
    Vec3Point<ExactLength> p = safe;
    for (int hop = 0; hop < k_launch_clear_max_hops; ++hop) {
        auto const gap = origin - p;
        if (lengthMm(gap) <= k_launch_clear_tolerance_mm) return round;
        ProjectileState copy = round;
        copy.live.position = p;
        copy.live.prev_position = p;
        copy.live.left_map_at.reset();
        copy.live.velocity = {
            roundedSpeed(static_cast<double>(gap.x.numerical_value_in(mm)) / tick_s),
            roundedSpeed(static_cast<double>(gap.y.numerical_value_in(mm)) / tick_s),
            roundedSpeed(static_cast<double>(gap.z.numerical_value_in(mm)) / tick_s)};
        ProjectileState reference = copy;
        reference.live.left_map_at = round.spawn.spawn_timestamp;
        Vec3Point<ExactLength> const swept_end =
            stepProjectile(copy, map, round.spawn.spawn_timestamp, freeHeading(), solids)
                .live.position;
        Vec3Point<ExactLength> const reference_end =
            stepProjectile(reference, map, round.spawn.spawn_timestamp, freeHeading(), solids)
                .live.position;
        if (lengthMm(reference_end - swept_end) > k_launch_clear_tolerance_mm) {
            round.live.position = safe;
            round.live.prev_position = safe;
            round.spawn.origin = safe;
            return round;
        }
        p = swept_end;
    }
    return round;
}

}  // namespace unbound
