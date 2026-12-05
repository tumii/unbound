/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/ski_dish.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/world/floor_under.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_presentation.hpp"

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

/// \brief The floor under `point` as seen from `reference_z_mm`: `floorUnder` at the point's
///   column with the reference height (the top of the lens being worked on).
std::optional<IntervalBound> floorAt(GameMap const& map, Vec3d const& point,
                                     double reference_z_mm) {
    return floorUnder(map, milliMetersF64(point.x), milliMetersF64(point.y),
                      milliMetersF64(reference_z_mm));
}

Vec3d dishUp(PlayerState const& state, GameMap const& map, Vec3d const& feet_mm) {
    Vec3d const attach{state.live.body.ski_normal.x, state.live.body.ski_normal.y,
                       state.live.body.ski_normal.z};
    if (length(attach) > k_degenerate_length) return normalized(attach);
    std::optional<IntervalBound> const floor = floorAt(map, feet_mm, feet_mm.z);
    if (!floor.has_value()) return Vec3d{0.0, 0.0, 1.0};
    Vec3d const ground_normal{floor->normal_x, floor->normal_y, floor->normal_z};
    bool const ground_near =
        std::fabs(toMillimetersF64(floor->height_mm) - feet_mm.z) <= k_ski_dish_ground_tolerance_mm;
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
    result.lift_mm = shown.lift_mm + (target.lift_mm - shown.lift_mm) * share;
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

std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map,
                                       AgentPresentation const& presentation) {
    if (!state.live.body.skiing) return std::nullopt;
    double const radius_mm = toMillimetersF64(suit::describe(state.spawn.suit_type).radius);
    Vec3i const feet = toRenderVec3i(state.live.body.position);
    Vec3d const feet_mm{static_cast<double>(feet.x), static_cast<double>(feet.y),
                        static_cast<double>(feet.z)};

    SkiDishPose pose;
    pose.up = dishUp(state, map, feet_mm);
    pose.height_mm = discThicknessMm();
    pose.bottom_mm = feet_mm - pose.up * pose.height_mm;

    Vec3d const ski_axis{presentation.ski_axis.x, presentation.ski_axis.y, presentation.ski_axis.z};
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
                                       SkiDishShape const& shape,
                                       AgentPresentation const& presentation) {
    if (!state.live.body.skiing) return std::nullopt;
    Vec3i const feet = toRenderVec3i(state.live.body.position);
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
        Vec3d const ski_axis{presentation.ski_axis.x, presentation.ski_axis.y,
                             presentation.ski_axis.z};
        Vec3d const steer_in_plane = projectedOff(ski_axis, pose.up);
        pose.long_axis = length(steer_in_plane) > k_degenerate_length ? normalized(steer_in_plane)
                                                                      : omniAxis(pose.up);
    }
    pose.bottom_mm.z += shape.lift_mm;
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
    std::optional<IntervalBound> const floor = floorAt(map, top, top.z);
    if (!floor.has_value()) return pose;
    Vec3d const ground_normal{floor->normal_x, floor->normal_y, floor->normal_z};
    double const above_mm = top.z - toMillimetersF64(floor->height_mm);
    if (std::fabs(above_mm) > k_ski_dish_ground_tolerance_mm ||
        length(ground_normal) <= k_degenerate_length) {
        return pose;
    }
    double const room_mm = above_mm * normalized(ground_normal).z - k_ski_disc_surface_gap_mm;
    SkiDishPose thinned = pose;
    thinned.height_mm =
        std::clamp(room_mm, std::min(k_ski_disc_min_thickness_mm, pose.height_mm), pose.height_mm);
    thinned.bottom_mm = top - pose.up * thinned.height_mm;
    return thinned;
}

double skiDiscRequiredLiftMm(SkiDishPose const& pose, GameMap const& map) {
    double const top_z = (pose.bottom_mm + pose.up * pose.height_mm).z;
    auto const lift_for = [&](Vec3d const& point) {
        std::optional<IntervalBound> const floor = floorAt(map, point, top_z);
        if (!floor.has_value()) return 0.0;
        return toMillimetersF64(floor->height_mm) + k_ski_disc_surface_gap_mm - point.z;
    };
    double const half_height = pose.height_mm * 0.5;
    double const rim_height = k_ski_dish_mesh_height;
    double const sphere_radius = (1.0 + rim_height * rim_height) / (2.0 * rim_height);
    Vec3d const short_axis = cross(pose.up, pose.long_axis);
    double required = std::max(0.0, lift_for(pose.bottom_mm));
    constexpr int k_ring_samples = 8;
    for (double const fraction : {0.5, 1.0}) {
        double const cap_z =
            (sphere_radius - std::sqrt(sphere_radius * sphere_radius - fraction * fraction)) *
            half_height / rim_height;
        for (int i = 0; i < k_ring_samples; ++i) {
            double const angle = 2.0 * std::numbers::pi * i / k_ring_samples;
            Vec3d const point =
                pose.bottom_mm +
                pose.long_axis * (fraction * pose.long_radius_mm * std::cos(angle)) +
                short_axis * (fraction * pose.short_radius_mm * std::sin(angle)) + pose.up * cap_z;
            required = std::max(required, lift_for(point));
        }
    }
    return required;
}

SkiDishPose skiDiscGroundFit(SkiDishPose const& pose, GameMap const& map, double max_lift_mm) {
    Vec3d const unlifted_top = pose.bottom_mm + pose.up * pose.height_mm;
    std::optional<IntervalBound> const gate = floorAt(map, unlifted_top, unlifted_top.z);
    if (!gate.has_value() || std::fabs(unlifted_top.z - toMillimetersF64(gate->height_mm)) >
                                 k_ski_dish_ground_tolerance_mm) {
        return skiDiscOverGround(pose, map);
    }
    SkiDishPose lifted = pose;
    lifted.bottom_mm.z += std::clamp(skiDiscRequiredLiftMm(pose, map), 0.0, max_lift_mm);
    SkiDishPose fitted = skiDiscOverGround(lifted, map);
    Vec3d const top = lifted.bottom_mm + pose.up * pose.height_mm;
    Vec3d const rim_center = top - pose.up * (fitted.height_mm * 0.5);
    std::optional<IntervalBound> const center_floor = floorAt(map, rim_center, top.z);
    double const needed_mm =
        center_floor.has_value()
            ? std::min(k_ski_disc_surface_gap_mm,
                       rim_center.z - toMillimetersF64(center_floor->height_mm))
            : k_ski_disc_surface_gap_mm;
    auto const clears = [&](Vec3d const& point) {
        std::optional<IntervalBound> const floor = floorAt(map, point, top.z);
        return !floor.has_value() || point.z - toMillimetersF64(floor->height_mm) >= needed_mm;
    };
    Vec3d const short_axis = cross(pose.up, pose.long_axis);
    double const floor_scale = std::min(1.0, k_ski_disc_min_radius_mm / pose.short_radius_mm);
    constexpr int k_scale_steps = 16;
    double scale = floor_scale;
    for (int k = 0; k <= k_scale_steps; ++k) {
        double const candidate = 1.0 - (1.0 - floor_scale) * k / k_scale_steps;
        Vec3d const along = pose.long_axis * (pose.long_radius_mm * candidate);
        Vec3d const across = short_axis * (pose.short_radius_mm * candidate);
        if (clears(rim_center + along) && clears(rim_center - along) &&
            clears(rim_center + across) && clears(rim_center - across)) {
            scale = candidate;
            break;
        }
    }
    fitted.long_radius_mm = pose.long_radius_mm * scale;
    fitted.short_radius_mm = pose.short_radius_mm * scale;
    return fitted;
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
                                       AgentPresentation const& presentation, GameMap const& map,
                                       TickPoint now) {
    std::optional<SkiDishPose> const target_pose = skiDishPose(state, map, presentation);
    if (!target_pose.has_value()) return std::nullopt;
    SkiDishShape shape = shapeOf(*target_pose);
    if (!state.live.body.ski_locked) {
        SkiDishPose const fitted = skiDiscGroundFit(
            *target_pose, map, toMillimetersF64(maxSkiFootLift(state.spawn.suit_type)));
        shape = shapeOf(fitted);
        shape.lift_mm = (fitted.bottom_mm + fitted.up * fitted.height_mm).z -
                        (target_pose->bottom_mm + target_pose->up * target_pose->height_mm).z;
    }
    if (entry.shown.has_value() && toNanos(now) >= toNanos(entry.last_resolved)) {
        SkiDishShape target = shape;
        if (target.long_radius_mm == target.short_radius_mm)
            target.long_axis = entry.shown->long_axis;
        shape = approachSkiDishShape(*entry.shown, target, target_pose->up,
                                     toNanos(now) - toNanos(entry.last_resolved));
    }
    std::optional<SkiDishPose> const pose = skiDishPose(state, map, shape, presentation);
    if (!pose.has_value()) return std::nullopt;
    entry.shown = shapeOf(*pose);
    entry.shown->lift_mm = shape.lift_mm;
    entry.last_resolved = now;
    return pose;
}

}  // namespace

std::optional<SkiDishDraw> resolveSkiDish(SkiDishHold& hold, PlayerState const& state,
                                          GameMap const& map, TickPoint now,
                                          AgentPresentation const& presentation) {
    if (state.live.body.skiing) {
        SkiDishHoldEntry& entry = hold[state.spawn.agent_id];
        entry.last_skiing = now;
        entry.ski_axis = presentation.ski_axis;
        entry.seen = true;
        std::optional<SkiDishPose> const pose = blendedPose(entry, state, presentation, map, now);
        if (!pose.has_value()) return std::nullopt;
        return SkiDishDraw{*pose, k_ski_dish_alpha, entry.shown->lift_mm};
    }
    auto const it = hold.find(state.spawn.agent_id);
    if (it == hold.end()) return std::nullopt;
    it->second.seen = true;
    std::int64_t const elapsed_ns = toNanos(now) - toNanos(it->second.last_skiing);
    float const fade = elapsed_ns < 0 ? 0.0f : skiDishHoldAlpha(elapsed_ns);
    if (fade <= 0.0f) {
        hold.erase(it);
        return std::nullopt;
    }
    PlayerState held = state;
    held.live.body.skiing = true;
    AgentPresentation held_presentation = presentation;
    held_presentation.ski_axis = it->second.ski_axis;
    std::optional<SkiDishPose> const pose =
        blendedPose(it->second, held, held_presentation, map, now);
    if (!pose.has_value()) return std::nullopt;
    return SkiDishDraw{*pose, k_ski_dish_alpha * fade, it->second.shown->lift_mm};
}

void pruneSkiDishHold(SkiDishHold& hold) {
    std::erase_if(hold, [](auto const& entry) { return !entry.second.seen; });
    for (auto& [id, entry] : hold) entry.seen = false;
}

}  // namespace unbound::render
