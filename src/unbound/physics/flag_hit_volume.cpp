/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/flag_hit_volume.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/physics/collision.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/flag_standing_pose.hpp"

namespace unbound {

namespace {

/// \brief `v` as plain millimetre magnitudes.
Vec3<double> toMmVec(Vec3<Length> const& v) {
    return Vec3<double>{toMillimetersF64(v.x), toMillimetersF64(v.y), toMillimetersF64(v.z)};
}

/// \brief The patch half of `sweptSphereFlagHit`: the first substep sample at which the sphere
///   overlaps the patch at the interpolated base, nullopt when none does.
std::optional<FlagContact> patchSweep(Vec3<Length> const& sphere_start,
                                      Vec3<Length> const& sphere_end, Length radius,
                                      Vec3<Length> const& base_start,
                                      Vec3<Length> const& base_end) {
    Vec3<Length> const relative_motion = (sphere_end - sphere_start) - (base_end - base_start);
    int const substeps = chooseSweepSubstepCount(magnitude(relative_motion),
                                                 radius + k_flag_patch_half_thickness_mm);
    for (int i = 0; i <= substeps; ++i) {
        double const t = static_cast<double>(i) / substeps;
        Vec3<Length> const sphere = sphere_start + (sphere_end - sphere_start) * t;
        Vec3<Length> const base = base_start + (base_end - base_start) * t;
        FlagHitVolume const volume = flagHitVolume(base);
        Vec3<double> normal;
        Length penetration = 0.0 * mm;
        if (capsuleBoxOverlap(sphere, sphere, radius, volume.patch, &normal, &penetration,
                              nullptr)) {
            return FlagContact{t, normal};
        }
    }
    return std::nullopt;
}

}  // namespace

Vec3<ExactLength> flagCentreOffset() {
    double const radius_mm =
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm);
    return Vec3<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0),
                             exactLengthFromMm(std::llround(radius_mm))};
}

Vec3Point<ExactLength> flagPoleBaseOf(Vec3Point<ExactLength> centre) {
    centre.z = centre.z - flagCentreOffset().z;
    return centre;
}

CoverColumn flagCoverColumn(Vec3<Length> const& base) {
    Vec3<double> const b = toMmVec(base);
    double const r = k_flag_pole_radius_mm.numerical_value_in(mm);
    double const h = k_flag_pole_height_mm.numerical_value_in(mm);
    return CoverColumn{b + Vec3<double>{0.0, 0.0, r}, b + Vec3<double>{0.0, 0.0, h}, r};
}

FlagHitVolume flagHitVolume(Vec3<Length> const& base) {
    FlagPose const pose = flagPoseAt(toMmVec(base));
    FlagHitVolume volume;
    volume.pole_bottom = base;
    volume.pole_top = base + Vec3<Length>{0.0 * mm, 0.0 * mm, k_flag_pole_height_mm};
    volume.pole_radius = k_flag_pole_radius_mm;
    volume.patch.kind = StructureKind::k_box;
    volume.patch.center_x_mm = pose.patch_center.x;
    volume.patch.center_y_mm = pose.patch_center.y;
    volume.patch.center_z_mm = pose.patch_center.z;
    volume.patch.yaw_rad = 0.0;
    volume.patch.half_x_mm = toMillimetersF64(k_flag_patch_mm) / 2.0;
    volume.patch.half_y_mm = toMillimetersF64(k_flag_patch_half_thickness_mm);
    volume.patch.half_z_mm = toMillimetersF64(k_flag_patch_mm) / 2.0;
    return volume;
}

Vec3<Length> nearestFlagPoint(Vec3<Length> const& base, Vec3<Length> const& point) {
    FlagHitVolume const volume = flagHitVolume(base);
    Vec3<double> const p = toMmVec(point);
    Vec3<double> const bottom = toMmVec(volume.pole_bottom);
    double const top_z = toMillimetersF64(volume.pole_top.z);
    double const radius = toMillimetersF64(volume.pole_radius);
    Vec3<double> const axis_point{bottom.x, bottom.y, std::clamp(p.z, bottom.z, top_z)};
    Vec3<double> const from_axis = p - axis_point;
    double const axis_distance = magnitude(from_axis);
    Vec3<double> const pole_point =
        axis_distance <= radius ? p : axis_point + from_axis * (radius / axis_distance);

    StructurePrimitive const& patch = volume.patch;
    Vec3<double> const patch_point{
        std::clamp(p.x, patch.center_x_mm - patch.half_x_mm, patch.center_x_mm + patch.half_x_mm),
        std::clamp(p.y, patch.center_y_mm - patch.half_y_mm, patch.center_y_mm + patch.half_y_mm),
        std::clamp(p.z, patch.center_z_mm - patch.half_z_mm, patch.center_z_mm + patch.half_z_mm)};

    Vec3<double> const nearest =
        magnitude(pole_point - p) <= magnitude(patch_point - p) ? pole_point : patch_point;
    return Vec3<Length>{nearest.x * mm, nearest.y * mm, nearest.z * mm};
}

Vec3d flagBlastVelocityDelta(Explosion const& explosion, MomentumF64 peak_impulse,
                             Vec3<Length> const& base) {
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));
    Vec3<Length> const centre{explosion.position.x, explosion.position.y, explosion.position.z};
    Vec3<double> const c = toMmVec(centre);
    Vec3<double> const offset = toMmVec(nearestFlagPoint(base, centre)) - c;
    double const distance = magnitude(offset);
    if (distance >= radius_mm) return Vec3d{};

    Vec3<double> direction{0.0, 0.0, 1.0};
    if (distance >= 1.0) {
        direction = offset * (1.0 / distance);
    } else {
        Vec3<double> const b = toMmVec(base);
        Vec3<double> const across{b.x - c.x, b.y - c.y, 0.0};
        double const across_length = magnitude(across);
        if (across_length >= 1.0) direction = across * (1.0 / across_length);
    }
    Vec3<double> const nearest = c + offset;
    double const falloff = explosionFalloff(explosion, Vec3d{nearest.x, nearest.y, nearest.z});
    double const speed_mm_s =
        (peak_impulse * falloff / weapon::describe(weapon::ProjectileType::k_flag).mass)
            .numerical_value_in(mm / s) *
        k_flag_impulse_scale;
    return Vec3d{direction.x * speed_mm_s, direction.y * speed_mm_s, direction.z * speed_mm_s};
}

Vec3d plantedFlagBlastVelocityDelta(Explosion const& explosion, MomentumF64 peak_impulse,
                                    Vec3<Length> const& base) {
    Vec3d const push = flagBlastVelocityDelta(explosion, peak_impulse, base);
    double const speed_mm_s = std::sqrt(push.x * push.x + push.y * push.y + push.z * push.z) *
                              k_planted_flag_impulse_scale / k_flag_impulse_scale;
    if (speed_mm_s <= 0.0) return Vec3d{};
    Vec3<double> const c =
        toMmVec(Vec3<Length>{explosion.position.x, explosion.position.y, explosion.position.z});
    Vec3<double> const b = toMmVec(base);
    Vec3<double> const com{b.x, b.y, b.z + k_flag_com_height_mm.numerical_value_in(mm)};
    Vec3<double> const offset = com - c;
    double const distance = magnitude(offset);
    Vec3<double> direction{0.0, 0.0, 1.0};
    if (distance >= 1.0) direction = offset * (1.0 / distance);
    return Vec3d{direction.x * speed_mm_s, direction.y * speed_mm_s, direction.z * speed_mm_s};
}

std::optional<FlagContact> sweptSphereFlagHit(Vec3<Length> const& sphere_start,
                                              Vec3<Length> const& sphere_end, Length radius,
                                              Vec3<Length> const& base_start,
                                              Vec3<Length> const& base_end) {
    Vec3<Length> const rise{0.0 * mm, 0.0 * mm, k_flag_pole_height_mm};
    std::optional<FlagContact> pole;
    double pole_t = 0.0;
    Vec3<double> pole_normal;
    Length penetration = 0.0 * mm;
    if (sweptSphereCapsuleOverlap(sphere_start, sphere_end, radius, base_start, base_end,
                                  base_start + rise, base_end + rise, k_flag_pole_radius_mm,
                                  &pole_t, &pole_normal, &penetration)) {
        pole = FlagContact{pole_t, pole_normal};
    }
    std::optional<FlagContact> const patch =
        patchSweep(sphere_start, sphere_end, radius, base_start, base_end);
    if (!pole.has_value()) return patch;
    if (!patch.has_value()) return pole;
    return patch->hit_t < pole->hit_t ? patch : pole;
}

}  // namespace unbound
