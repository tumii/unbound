/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/course_prop.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>

#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound::render {

namespace {

/// \brief `v` with every component times `s`.
Vec3<Length> scaled(Vec3<Length> const& v, double s) {
    return Vec3<Length>{v.x * s, v.y * s, v.z * s};
}

}  // namespace

CoursePropFigure coursePropFigure(CourseProp const& prop) {
    if (prop.suit.has_value()) return CoursePropFigure::k_suit;
    weapon::WeaponType const w = prop.weapon;
    if (w == weapon::WeaponType::k_none) return CoursePropFigure::k_none;
    if (weapon::behavior(w) == weapon::ImpactBehavior::k_hover) {
        return CoursePropFigure::k_hover_mine;
    }
    if (w == weapon::WeaponType::k_protector || w == weapon::WeaponType::k_marker ||
        weapon::behavior(w) == weapon::ImpactBehavior::k_placed) {
        return CoursePropFigure::k_placed;
    }
    if (weapon::isArmThrowable(w)) return CoursePropFigure::k_grenade;
    return CoursePropFigure::k_gun;
}

WeaponBoxPose coursePropEnvelope(CourseProp const& prop, std::int64_t now_ns) {
    double const phase = static_cast<double>(now_ns % k_course_prop_period_ns) /
                         static_cast<double>(k_course_prop_period_ns);
    double const a = 2.0 * std::numbers::pi * phase;
    Vec3<double> const forward{std::cos(a), std::sin(a), 0.0};
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const right{forward.y * up.z - forward.z * up.y,
                             forward.z * up.x - forward.x * up.z,
                             forward.x * up.y - forward.y * up.x};
    WeaponBoxPose pose;
    pose.center = Vec3<Length>{prop.center_mm.x * mm, prop.center_mm.y * mm, prop.center_mm.z * mm};
    pose.forward = forward;
    pose.right = right;
    pose.up = up;
    pose.half_extents = scaled(detail::heldGunHalfExtents(prop.weapon), k_course_prop_scale);
    return pose;
}

WeaponPartPoses coursePropParts(CourseProp const& prop, std::int64_t now_ns) {
    WeaponBoxPose envelope = coursePropEnvelope(prop, now_ns);
    envelope.half_extents = detail::heldGunHalfExtents(prop.weapon);
    WeaponPartPoses parts =
        weaponPartPoses(envelope, prop.weapon, 0.0, 0.0, 0.0, weapon::category(prop.weapon));
    for (std::size_t i = 0; i < parts.count; ++i) {
        WeaponPartPose& part = parts.parts[i];
        part.pose.center =
            envelope.center + scaled(part.pose.center - envelope.center, k_course_prop_scale);
        part.pose.half_extents = scaled(part.pose.half_extents, k_course_prop_scale);
        part.corner_radius = part.corner_radius * k_course_prop_scale;
    }
    return parts;
}

std::vector<CourseOutlineBar> coursePropOutline(CourseProp const& prop) {
    double const hx = prop.outline_half_x_mm;
    double const hy = prop.outline_half_y_mm;
    if (!(hx > 0.0) || !(hy > 0.0)) return {};
    double const half_w = 0.5 * k_course_prop_outline_width_mm;
    double const half_h = 0.5 * k_course_prop_outline_height_mm;
    double const z = prop.floor_z_mm + k_course_prop_outline_lift_mm + half_h;
    double const cx = prop.center_mm.x;
    double const cy = prop.center_mm.y;
    double const side_half_y = hy - k_course_prop_outline_width_mm;
    return {
        CourseOutlineBar{Vec3d{cx, cy + hy - half_w, z}, Vec3d{hx, half_w, half_h}},
        CourseOutlineBar{Vec3d{cx, cy - hy + half_w, z}, Vec3d{hx, half_w, half_h}},
        CourseOutlineBar{Vec3d{cx + hx - half_w, cy, z}, Vec3d{half_w, side_half_y, half_h}},
        CourseOutlineBar{Vec3d{cx - hx + half_w, cy, z}, Vec3d{half_w, side_half_y, half_h}},
    };
}

}  // namespace unbound::render
