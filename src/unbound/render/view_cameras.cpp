/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/view_cameras.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/unbound/render/camera_arm.hpp"
#include "src/unbound/render/heightfield_pick.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::render {

void updateChaseCamera(unbound::render3d::Camera3D* camera, unbound::render3d::Vec3 const& ego_pos,
                       unbound::Slice const& slice, double dolly_distance_mm,
                       unbound::GameMap const& map) {
    // cam_side = slice.direction rotated -90 deg about +z; see the side-choice
    // note on k_chase_distance_default_mm.
    unbound::render3d::Vec3 const cam_side =
        unbound::render3d::normalized({slice.direction.y, -slice.direction.x, 0.0});
    unbound::render3d::Vec3 const base =
        ego_pos + unbound::render3d::Vec3{0.0, 0.0, k_camera_boom_base_height_mm};
    unbound::render3d::Vec3 const pivot =
        ego_pos + unbound::render3d::Vec3{0.0, 0.0, k_chase_height_mm};
    unbound::render3d::Vec3 const desired = pivot + cam_side * dolly_distance_mm;
    unbound::render3d::Vec3 const position = unbound::render3d::resolveCameraBoom(
        map, base, pivot, desired, k_camera_arm_clearance_mm, k_camera_arm_step_mm);
    unbound::render3d::Vec3 const target =
        ego_pos + unbound::render3d::Vec3{0.0, 0.0, k_chase_look_height_mm};
    unbound::render3d::Vec3 const forward = unbound::render3d::normalized(target - position);

    camera->position = position;
    camera->yaw = std::atan2(forward.y, forward.x);
    camera->pitch = std::asin(std::clamp(forward.z, -1.0, 1.0));
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

void updateThirdPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos, double heading_yaw,
                             double view_pitch, double dolly_distance_mm, double height_mm,
                             double side_mm, unbound::GameMap const& map) {
    unbound::render3d::Vec3 const heading{std::cos(heading_yaw), std::sin(heading_yaw), 0.0};
    unbound::render3d::Vec3 const right{std::sin(heading_yaw), -std::cos(heading_yaw), 0.0};
    unbound::render3d::Vec3 const pivot = ego_pos + unbound::render3d::Vec3{0.0, 0.0, height_mm};
    unbound::render3d::Vec3 const desired = pivot - heading * dolly_distance_mm + right * side_mm;
    unbound::render3d::Vec3 const base =
        ego_pos + unbound::render3d::Vec3{0.0, 0.0, k_camera_boom_base_height_mm};
    camera->position = unbound::render3d::resolveCameraBoom(
        map, base, pivot, desired, k_camera_arm_clearance_mm, k_camera_arm_step_mm);
    camera->yaw = heading_yaw;
    camera->pitch = view_pitch;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

bool cameraInsideSuit(unbound::render3d::Vec3 const& camera_mm,
                      unbound::render3d::Vec3 const& feet_mm, double radius_mm, double height_mm) {
    double const z_lo = feet_mm.z + radius_mm;
    double const z_hi = feet_mm.z + height_mm - radius_mm;
    unbound::render3d::Vec3 const nearest{feet_mm.x, feet_mm.y,
                                          std::clamp(camera_mm.z, z_lo, z_hi)};
    return unbound::render3d::length(camera_mm - nearest) <
           radius_mm + k_camera_suit_hide_margin_mm;
}

unbound::render3d::Vec3 firstPersonEyeOffsetMm(unbound::suit::SuitType suit_type,
                                               double heading_yaw, double view_pitch) {
    unbound::LookOffset const offset = unbound::lookEyeOffset(suit_type, view_pitch);
    double const forward_mm = unbound::toMillimetersF64(offset.forward);
    return unbound::render3d::Vec3{forward_mm * std::cos(heading_yaw),
                                   forward_mm * std::sin(heading_yaw),
                                   unbound::toMillimetersF64(offset.up)};
}

unbound::render3d::Vec3 firstPersonCameraPositionMm(unbound::GameMap const& map,
                                                    unbound::render3d::Vec3 const& ego_pos,
                                                    unbound::suit::SuitType suit_type,
                                                    double heading_yaw, double view_pitch) {
    unbound::render3d::Vec3 const offset =
        firstPersonEyeOffsetMm(suit_type, heading_yaw, view_pitch);
    unbound::render3d::Vec3 const pivot = ego_pos + unbound::render3d::Vec3{0.0, 0.0, offset.z};
    unbound::render3d::Vec3 const eye = ego_pos + offset;
    return unbound::render3d::resolveSpringArm(
               map, pivot, eye, 0.0, k_first_person_eye_clearance_mm, k_first_person_eye_step_mm)
        .position;
}

void updateFirstPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos,
                             unbound::suit::SuitType suit_type, double heading_yaw,
                             double view_pitch, unbound::GameMap const& map) {
    camera->position =
        firstPersonCameraPositionMm(map, ego_pos, suit_type, heading_yaw, view_pitch);
    camera->yaw = heading_yaw;
    camera->pitch = view_pitch;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
    camera->roll = 0.0;
}

double firstPersonTiltRad(double board_roll_rad, int tilt_percent) {
    return board_roll_rad * static_cast<double>(std::clamp(tilt_percent, 0, 100)) / 100.0;
}

double orthoHalfHeightMmToFit(double map_width_m, double map_depth_m, double usable_width_px,
                              double window_height_px, double fit_margin) {
    double const diagonal_mm =
        std::sqrt(map_width_m * map_width_m + map_depth_m * map_depth_m) * 1000.0;
    // >= depth_m*1000/2 always (diagonal >= depth), so this alone already
    // clears the DEPTH axis unconditionally.
    double const diagonal_half_height_mm = diagonal_mm * 0.5;
    // Exact bound for the WIDTH axis: half_height_mm = window_height_px /
    // (2 * pixels_per_mm), and pixels_per_mm must not exceed
    // usable_width_px / (map_width_m * 1000) or the width would overflow it.
    // Guarding usable_width_px above zero keeps a degenerate (dialog column
    // wider than the window) input finite rather than producing infinity/NaN.
    double const safe_usable_width_px = std::max(usable_width_px, 1.0);
    double const half_height_from_width_mm =
        (window_height_px * map_width_m * 1000.0) / (2.0 * safe_usable_width_px);
    return fit_margin * std::max(diagonal_half_height_mm, half_height_from_width_mm);
}

unbound::render3d::Camera3D makeMapSelectCamera(unbound::GameMap const& map, int window_height,
                                                float ui_scale, std::optional<int> window_width,
                                                bool reserve_funnel_column) {
    unbound::render3d::Camera3D cam;
    cam.yaw = k_map_cam_yaw;
    cam.pitch = k_map_cam_pitch;
    cam.vertical_fov = k_map_cam_vertical_fov;  // unused: orthographic below
    cam.near_mm = k_map_cam_near_mm;
    cam.far_mm = k_map_cam_far_mm;
    cam.orthographic = true;
    // Without a known window_width there is no way to size a WIDTH guarantee
    // at all (see the header comment) -- treat the funnel dialog column as if
    // it reserved nothing, which is exactly orthoHalfHeightMmToFit's fallback
    // (an effectively-infinite usable width degenerates to the diagonal-only
    // term).
    double const reserved_px =
        reserve_funnel_column
            ? static_cast<double>(k_funnel_dialog_reserved_width_px) * static_cast<double>(ui_scale)
            : 0.0;
    double const usable_width_px = window_width.has_value()
                                       ? static_cast<double>(*window_width) - reserved_px
                                       : std::numeric_limits<double>::max();
    cam.ortho_half_height_mm =
        orthoHalfHeightMmToFit(map.width_m, map.depth_m, usable_width_px,
                               static_cast<double>(window_height), k_map_cam_fit_margin);
    // cameraBasis reads the yaw/pitch set above (straight down): forward is
    // world -z regardless of yaw, so the camera sits at a fixed altitude
    // straight over whatever XY point its position names below.
    unbound::render3d::CameraBasis const basis = unbound::render3d::cameraBasis(cam);
    // Slide the look-at point right by half the funnel dialog column's reserved
    // width (view_tuning.hpp), converted from screen pixels to world mm via the
    // ortho scale (window_height / (2 * half_height)) -- this re-centers the
    // RENDERED map into the left portion of the window, same shift the 2D
    // bird's-eye camera applies to its own origin (renderer.cpp's
    // makeBirdsEyeCamera).
    double const px_per_mm =
        window_height > 0 ? window_height / (2.0 * cam.ortho_half_height_mm) : 0.0;
    double const shift_world_mm = px_per_mm > 0.0 ? (reserved_px * 0.5) / px_per_mm : 0.0;
    cam.position = unbound::render3d::Vec3{0.0, 0.0, 0.0} - basis.forward * k_map_cam_height_mm +
                   basis.right * shift_world_mm;
    return cam;
}

std::optional<unbound::Vec3d> pickMapWorld(unbound::render3d::Camera3D const& map_camera,
                                           unbound::GameMap const& map, float px, float py,
                                           int viewport_w, int viewport_h, double ground_top_mm) {
    unbound::render3d::Ray const ray = unbound::render3d::screenRay(
        map_camera, px, py, static_cast<double>(viewport_w), static_cast<double>(viewport_h));
    unbound::render3d::HeightfieldHit const hit = unbound::render3d::intersectRayWithHeightfield(
        ray, map, k_map_pick_max_distance_mm, k_map_pick_step_mm, ground_top_mm);
    if (!hit.hit) return std::nullopt;
    return unbound::Vec3d{hit.point.x, hit.point.y, hit.point.z};
}

unbound::render3d::Camera3D applyMapView(unbound::render3d::Camera3D const& fit,
                                         MapViewState const& view) {
    unbound::render3d::Camera3D cam = fit;
    cam.ortho_half_height_mm = fit.ortho_half_height_mm / view.zoom;
    cam.position.x = fit.position.x / view.zoom + view.center_x_mm;
    cam.position.y = fit.position.y / view.zoom + view.center_y_mm;
    return cam;
}

}  // namespace unbound::render
