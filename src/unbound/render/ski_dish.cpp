#include "src/unbound/render/ski_dish.hpp"

#include <cmath>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound::render {

namespace {

constexpr double k_degenerate_length = 1e-6;

Vec3d cross(Vec3d const& a, Vec3d const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

double length(Vec3d const& a) { return std::sqrt(dot(a, a)); }

Vec3d projectedOff(Vec3d const& v, Vec3d const& unit_axis) {
    return v - unit_axis * dot(v, unit_axis);
}

Vec3d dishUp(PlayerState const& state, GameMap const& map, Vec3d const& feet_mm) {
    Vec3d const attach{state.body.attach_normal.x, state.body.attach_normal.y,
                       state.body.attach_normal.z};
    if ((state.body.structure_supported || state.body.wall_supported) &&
        length(attach) > k_degenerate_length) {
        return normalized(attach);
    }
    GroundSample const ground =
        sampleGround(map, milliMetersF64(feet_mm.x), milliMetersF64(feet_mm.y));
    Vec3d const ground_normal{ground.normal_x, ground.normal_y, ground.normal_z};
    bool const ground_near =
        std::fabs(toMillimetersF64(ground.height_mm) - feet_mm.z) <= k_ski_dish_ground_tolerance_mm;
    if (ground_near && length(ground_normal) > k_degenerate_length) {
        return normalized(ground_normal);
    }
    return Vec3d{0.0, 0.0, 1.0};
}

}  // namespace

std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map) {
    if (!state.body.skiing) return std::nullopt;
    double const radius_mm = toMillimetersF64(suit::describe(state.suit_type).radius);
    Vec3i const feet = toRenderVec3i(state.body.position);
    Vec3d const feet_mm{static_cast<double>(feet.x), static_cast<double>(feet.y),
                        static_cast<double>(feet.z)};

    SkiDishPose pose;
    pose.bottom_mm = feet_mm;
    pose.up = dishUp(state, map, feet_mm);
    pose.height_mm = k_ski_dish_height_mm;

    Vec3d const ski_axis{state.body.ski_axis.x, state.body.ski_axis.y, state.body.ski_axis.z};
    Vec3d const steer_in_plane = projectedOff(ski_axis, pose.up);
    if (length(steer_in_plane) > k_degenerate_length) {
        pose.long_axis = normalized(steer_in_plane);
        pose.long_radius_mm = k_ski_dish_long_radius_scale * radius_mm;
        pose.short_radius_mm = k_ski_dish_short_radius_scale * radius_mm;
        return pose;
    }
    Vec3d const x_in_plane = projectedOff(Vec3d{1.0, 0.0, 0.0}, pose.up);
    pose.long_axis = length(x_in_plane) > k_degenerate_length
                         ? normalized(x_in_plane)
                         : normalized(projectedOff(Vec3d{0.0, 1.0, 0.0}, pose.up));
    pose.long_radius_mm = k_ski_dish_omni_radius_scale * radius_mm;
    pose.short_radius_mm = pose.long_radius_mm;
    return pose;
}

SkiDishProfile skiDishSliceProfile(SkiDishPose const& pose, Vec3d const& slice_dir) {
    SkiDishProfile profile;
    profile.height_mm = pose.height_mm;
    Vec3d const in_plane = projectedOff(slice_dir, pose.up);
    if (length(in_plane) > k_degenerate_length) {
        Vec3d const d = normalized(in_plane);
        double const cos_theta = dot(d, pose.long_axis);
        double const sin_theta = dot(d, cross(pose.up, pose.long_axis));
        profile.half_width_mm =
            1.0 / std::sqrt(cos_theta * cos_theta / (pose.long_radius_mm * pose.long_radius_mm) +
                            sin_theta * sin_theta / (pose.short_radius_mm * pose.short_radius_mm));
    } else {
        profile.half_width_mm = pose.short_radius_mm;
    }
    double const up_along = dot(pose.up, slice_dir);
    double const up_len = std::sqrt(up_along * up_along + pose.up.z * pose.up.z);
    if (up_len > k_degenerate_length) {
        profile.up_along = up_along / up_len;
        profile.up_z = pose.up.z / up_len;
    } else {
        profile.up_along = 0.0;
        profile.up_z = 1.0;
    }
    return profile;
}

}  // namespace unbound::render
