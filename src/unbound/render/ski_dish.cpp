#include "src/unbound/render/ski_dish.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/constants.hpp"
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
    Vec3d const attach{state.body.ski_normal.x, state.body.ski_normal.y, state.body.ski_normal.z};
    if (length(attach) > k_degenerate_length) return normalized(attach);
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

double discThicknessMm() { return toMillimetersF64(k_ski_layer) - k_ski_disc_surface_gap_mm; }

Vec3d omniAxis(Vec3d const& up) {
    Vec3d const x_in_plane = projectedOff(Vec3d{1.0, 0.0, 0.0}, up);
    return length(x_in_plane) > k_degenerate_length
               ? normalized(x_in_plane)
               : normalized(projectedOff(Vec3d{0.0, 1.0, 0.0}, up));
}

SkiDishShape withProjectedAxis(SkiDishShape shape, Vec3d const& up) {
    Vec3d const in_plane = projectedOff(shape.long_axis, up);
    if (length(in_plane) > k_degenerate_length) shape.long_axis = normalized(in_plane);
    return shape;
}

SkiDishShape shapeOf(SkiDishPose const& pose) {
    return SkiDishShape{pose.long_axis, pose.long_radius_mm, pose.short_radius_mm};
}

}  // namespace

SkiDishShape approachSkiDishShape(SkiDishShape const& shown, SkiDishShape const& target,
                                  Vec3d const& up, std::int64_t elapsed_ns) {
    if (elapsed_ns <= 0) return withProjectedAxis(shown, up);
    if (elapsed_ns >= k_ski_dish_shape_snap_ns) return withProjectedAxis(target, up);
    Vec3d const shown_in_plane = projectedOff(shown.long_axis, up);
    if (length(shown_in_plane) <= k_degenerate_length) return withProjectedAxis(target, up);
    double const share = -std::expm1(-static_cast<double>(elapsed_ns) /
                                     static_cast<double>(k_ski_dish_shape_time_constant_ns));
    SkiDishShape result;
    result.long_radius_mm =
        shown.long_radius_mm + (target.long_radius_mm - shown.long_radius_mm) * share;
    result.short_radius_mm =
        shown.short_radius_mm + (target.short_radius_mm - shown.short_radius_mm) * share;
    Vec3d const from = normalized(shown_in_plane);
    Vec3d const target_in_plane = projectedOff(target.long_axis, up);
    if (length(target_in_plane) <= k_degenerate_length) {
        result.long_axis = from;
        return result;
    }
    Vec3d to = normalized(target_in_plane);
    if (dot(to, from) < 0.0) to = to * -1.0;
    Vec3d const side = cross(up, from);
    double const angle = std::atan2(dot(to, side), dot(to, from)) * share;
    result.long_axis = normalized(from * std::cos(angle) + side * std::sin(angle));
    return result;
}

std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map) {
    if (!state.body.skiing) return std::nullopt;
    double const radius_mm = toMillimetersF64(suit::describe(state.suit_type).radius);
    Vec3i const feet = toRenderVec3i(state.body.position);
    Vec3d const feet_mm{static_cast<double>(feet.x), static_cast<double>(feet.y),
                        static_cast<double>(feet.z)};

    SkiDishPose pose;
    pose.up = dishUp(state, map, feet_mm);
    pose.height_mm = discThicknessMm();
    pose.bottom_mm = feet_mm - pose.up * pose.height_mm;

    Vec3d const ski_axis{state.body.ski_axis.x, state.body.ski_axis.y, state.body.ski_axis.z};
    Vec3d const steer_in_plane = projectedOff(ski_axis, pose.up);
    if (length(steer_in_plane) > k_degenerate_length) {
        pose.long_axis = normalized(steer_in_plane);
        pose.long_radius_mm = k_ski_dish_long_radius_scale * radius_mm;
        pose.short_radius_mm = k_ski_dish_short_radius_scale * radius_mm;
    } else {
        pose.long_axis = omniAxis(pose.up);
        pose.long_radius_mm = k_ski_dish_omni_radius_scale * radius_mm;
        pose.short_radius_mm = pose.long_radius_mm;
    }
    return pose;
}

std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map,
                                       SkiDishShape const& shape) {
    if (!state.body.skiing) return std::nullopt;
    Vec3i const feet = toRenderVec3i(state.body.position);
    Vec3d const feet_mm{static_cast<double>(feet.x), static_cast<double>(feet.y),
                        static_cast<double>(feet.z)};
    SkiDishPose pose;
    pose.up = dishUp(state, map, feet_mm);
    pose.height_mm = discThicknessMm();
    pose.bottom_mm = feet_mm - pose.up * pose.height_mm;
    pose.long_radius_mm = shape.long_radius_mm;
    pose.short_radius_mm = shape.short_radius_mm;
    Vec3d const in_plane = projectedOff(shape.long_axis, pose.up);
    if (length(in_plane) > k_degenerate_length) {
        pose.long_axis = normalized(in_plane);
    } else {
        Vec3d const ski_axis{state.body.ski_axis.x, state.body.ski_axis.y, state.body.ski_axis.z};
        Vec3d const steer_in_plane = projectedOff(ski_axis, pose.up);
        pose.long_axis = length(steer_in_plane) > k_degenerate_length ? normalized(steer_in_plane)
                                                                      : omniAxis(pose.up);
    }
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

SkiDishPose leanedSkiDish(SkiDishPose const& pose, SkiDiscLean const& lean) {
    SkiDishPose leaned = pose;
    leaned.up = lean.up;
    Vec3d const in_plane = projectedOff(pose.long_axis, lean.up);
    leaned.long_axis =
        length(in_plane) > k_degenerate_length ? normalized(in_plane) : omniAxis(lean.up);
    leaned.bottom_mm = lean.sole_mm - lean.up * pose.height_mm;
    return leaned;
}

SkiDishPose skiDiscOverGround(SkiDishPose const& pose, GameMap const& map) {
    Vec3d const top = pose.bottom_mm + pose.up * pose.height_mm;
    GroundSample const ground = sampleGround(map, milliMetersF64(top.x), milliMetersF64(top.y));
    Vec3d const ground_normal{ground.normal_x, ground.normal_y, ground.normal_z};
    double const above_mm = top.z - toMillimetersF64(ground.height_mm);
    if (std::fabs(above_mm) > k_ski_dish_ground_tolerance_mm ||
        length(ground_normal) <= k_degenerate_length) {
        return pose;
    }
    double const room_mm = above_mm * normalized(ground_normal).z - k_ski_disc_surface_gap_mm;
    SkiDishPose thinned = pose;
    thinned.height_mm =
        std::clamp(room_mm, std::min(k_ski_disc_min_thickness_mm, pose.height_mm), pose.height_mm);
    thinned.bottom_mm = top - pose.up * thinned.height_mm;
    Vec3d const rim_center = top - pose.up * (thinned.height_mm * 0.5);
    auto const clears = [&](Vec3d const& point) {
        double const ground_mm = toMillimetersF64(
            sampleGround(map, milliMetersF64(point.x), milliMetersF64(point.y)).height_mm);
        return point.z - ground_mm >= k_ski_disc_surface_gap_mm;
    };
    constexpr int k_long_radius_steps = 16;
    double const span_mm = pose.long_radius_mm - pose.short_radius_mm;
    thinned.long_radius_mm = pose.short_radius_mm;
    for (int k = 0; k <= k_long_radius_steps; ++k) {
        double const reach_mm = pose.long_radius_mm - span_mm * k / k_long_radius_steps;
        if (clears(rim_center + pose.long_axis * reach_mm) &&
            clears(rim_center - pose.long_axis * reach_mm)) {
            thinned.long_radius_mm = reach_mm;
            break;
        }
    }
    return thinned;
}

float skiDiscHalfAlpha(float alpha) {
    double const clamped = std::clamp(static_cast<double>(alpha), 0.0, 1.0);
    return static_cast<float>(1.0 - std::sqrt(1.0 - clamped));
}

float skiDishHoldAlpha(std::int64_t elapsed_ns) {
    if (elapsed_ns <= k_ski_dish_hold_ns) return 1.0f;
    std::int64_t const fading_ns = elapsed_ns - k_ski_dish_hold_ns;
    if (fading_ns >= k_ski_dish_fade_ns) return 0.0f;
    return 1.0f - static_cast<float>(static_cast<double>(fading_ns) /
                                     static_cast<double>(k_ski_dish_fade_ns));
}

namespace {

std::optional<SkiDishPose> blendedPose(SkiDishHoldEntry& entry, PlayerState const& state,
                                       GameMap const& map, TickPoint now) {
    std::optional<SkiDishPose> const target_pose = skiDishPose(state, map);
    if (!target_pose.has_value()) return std::nullopt;
    SkiDishShape shape = shapeOf(*target_pose);
    if (entry.shown.has_value() && toNanos(now) >= toNanos(entry.last_resolved)) {
        SkiDishShape target = shape;
        if (target.long_radius_mm == target.short_radius_mm)
            target.long_axis = entry.shown->long_axis;
        shape = approachSkiDishShape(*entry.shown, target, target_pose->up,
                                     toNanos(now) - toNanos(entry.last_resolved));
    }
    std::optional<SkiDishPose> const pose = skiDishPose(state, map, shape);
    if (!pose.has_value()) return std::nullopt;
    entry.shown = shapeOf(*pose);
    entry.last_resolved = now;
    return pose;
}

}  // namespace

std::optional<SkiDishDraw> resolveSkiDish(SkiDishHold& hold, PlayerState const& state,
                                          GameMap const& map, TickPoint now) {
    if (state.body.skiing) {
        SkiDishHoldEntry& entry = hold[state.agent_id];
        entry.last_skiing = now;
        entry.ski_axis = state.body.ski_axis;
        entry.seen = true;
        std::optional<SkiDishPose> const pose = blendedPose(entry, state, map, now);
        if (!pose.has_value()) return std::nullopt;
        return SkiDishDraw{*pose, k_ski_dish_alpha};
    }
    auto const it = hold.find(state.agent_id);
    if (it == hold.end()) return std::nullopt;
    it->second.seen = true;
    std::int64_t const elapsed_ns = toNanos(now) - toNanos(it->second.last_skiing);
    float const fade = elapsed_ns < 0 ? 0.0f : skiDishHoldAlpha(elapsed_ns);
    if (fade <= 0.0f) {
        hold.erase(it);
        return std::nullopt;
    }
    PlayerState held = state;
    held.body.skiing = true;
    held.body.ski_axis = it->second.ski_axis;
    std::optional<SkiDishPose> const pose = blendedPose(it->second, held, map, now);
    if (!pose.has_value()) return std::nullopt;
    return SkiDishDraw{*pose, k_ski_dish_alpha * fade};
}

void pruneSkiDishHold(SkiDishHold& hold) {
    std::erase_if(hold, [](auto const& entry) { return !entry.second.seen; });
    for (auto& [id, entry] : hold) entry.seen = false;
}

}  // namespace unbound::render
