/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/rubber_patch.hpp"

#include <algorithm>

#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/rubber_patch.hpp"

namespace unbound {

bool touchesRubberPatch(std::span<RubberPatch const> patches, TickPoint now,
                        Vec3<Length> const& axis_a, Vec3<Length> const& axis_b, Length body_radius,
                        Vec3<double> const& n) {
    for (RubberPatch const& patch : patches) {
        if (!rubberPatchActive(patch, now)) continue;
        Vec3<Length> const center{patch.center.x, patch.center.y, patch.center.z};
        Vec3<Length> const segment = axis_b - axis_a;
        auto const segment_squared = dot(segment, segment);
        double t = 0.0;
        if (segment_squared > decltype(segment_squared){}) {
            t = std::clamp(static_cast<double>((dot(center - axis_a, segment) / segment_squared)
                                                   .numerical_value_in(mp_units::one)),
                           0.0, 1.0);
        }
        Vec3<Length> const closest = axis_a + segment * t;
        Vec3<Length> const contact = closest - n * body_radius;
        Vec3<Length> const to_center = center - contact;
        Length const radius{rubberPatchRadius(patch)};
        if (dot(to_center, to_center) > radius * radius) continue;
        Length const facing = to_center.x * n.x + to_center.y * n.y + to_center.z * n.z;
        if (facing >= Length{}) return true;
    }
    return false;
}

std::optional<Vec3<Speed>> rubberBounce(Vec3<Speed> const& v, Vec3<double> const& n) {
    Speed const along = v.x * n.x + v.y * n.y + v.z * n.z;
    if (-along < k_rubber_min_bounce_speed) return std::nullopt;
    return v - n * (along * 2.0);
}

}  // namespace unbound
