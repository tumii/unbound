#include "src/unbound/physics/flag_hit_volume.hpp"

#include <algorithm>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/flag_standing_pose.hpp"
#include "unbound/game/flag.hpp"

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
