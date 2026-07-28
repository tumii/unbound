#include "src/fpsz/app/view_cameras.hpp"

#include <algorithm>
#include <cmath>

#include "src/fpsz/app/suit_render.hpp"
#include "src/fpsz/app/view_tuning.hpp"
#include "src/fpsz/render3d/heightfield_pick.hpp"

namespace fpsz::app {

void updateChaseCamera(fpsz::render3d::Camera3D* camera, fpsz::render3d::Vec3 const& ego_pos,
                       fpsz::Slice const& slice, double dolly_distance_mm) {
    // cam_side = slice.direction rotated -90 deg about +z; see the side-choice
    // note on k_chase_distance_default_mm.
    fpsz::render3d::Vec3 const cam_side =
        fpsz::render3d::normalized({slice.direction.y, -slice.direction.x, 0.0});
    fpsz::render3d::Vec3 const position =
        ego_pos + cam_side * dolly_distance_mm + fpsz::render3d::Vec3{0.0, 0.0, k_chase_height_mm};
    fpsz::render3d::Vec3 const target =
        ego_pos + fpsz::render3d::Vec3{0.0, 0.0, k_chase_look_height_mm};
    fpsz::render3d::Vec3 const forward = fpsz::render3d::normalized(target - position);

    camera->position = position;
    camera->yaw = std::atan2(forward.y, forward.x);
    camera->pitch = std::asin(std::clamp(forward.z, -1.0, 1.0));
    camera->vertical_fov = k_chase_vertical_fov;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

void updateThirdPersonCamera(fpsz::render3d::Camera3D* camera, fpsz::render3d::Vec3 const& ego_pos,
                             double heading_yaw, double view_pitch, double dolly_distance_mm) {
    fpsz::render3d::Vec3 const heading{std::cos(heading_yaw), std::sin(heading_yaw), 0.0};
    camera->position =
        ego_pos - heading * dolly_distance_mm + fpsz::render3d::Vec3{0.0, 0.0, k_third_height_mm};
    camera->yaw = heading_yaw;
    camera->pitch = view_pitch;
    camera->vertical_fov = k_chase_vertical_fov;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

void updateFirstPersonCamera(fpsz::render3d::Camera3D* camera, fpsz::render3d::Vec3 const& ego_pos,
                             double eye_height_mm, double heading_yaw, double view_pitch) {
    camera->position = ego_pos + fpsz::render3d::Vec3{0.0, 0.0, eye_height_mm};
    camera->yaw = heading_yaw;
    camera->pitch = view_pitch;
    camera->vertical_fov = k_chase_vertical_fov;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

double firstPersonEyeHeightMm(fpsz::SuitType suit_type) {
    fpsz::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(suit_type);
    double const total_height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    return total_height_mm - k_first_eye_offset_mm;
}

fpsz::render3d::Camera3D makeMapSelectCamera(fpsz::GameMap const& map) {
    fpsz::render3d::Camera3D cam;
    cam.yaw = k_map_cam_yaw;
    cam.pitch = k_map_cam_pitch;
    cam.vertical_fov = k_map_cam_vertical_fov;  // unused: orthographic below
    cam.near_mm = k_map_cam_near_mm;
    cam.far_mm = k_map_cam_far_mm;
    cam.orthographic = true;
    double const diagonal_mm =
        std::sqrt(map.width_m * map.width_m + map.depth_m * map.depth_m) * 1000.0;
    // Half-height sized off the diagonal (the largest on-ground span), same
    // margin as the old perspective fit -- guarantees the whole map clears
    // the viewport at any reasonable aspect ratio (see view_tuning.hpp).
    cam.ortho_half_height_mm = diagonal_mm * 0.5 * k_map_cam_fit_margin;
    // cameraBasis reads the yaw/pitch set above (straight down): forward is
    // world -z regardless of yaw, so this places the camera directly over the
    // map centre at a fixed altitude.
    fpsz::render3d::Vec3 const forward = fpsz::render3d::cameraBasis(cam).forward;
    cam.position = fpsz::render3d::Vec3{0.0, 0.0, 0.0} - forward * k_map_cam_height_mm;
    return cam;
}

std::optional<fpsz::Vec3d> pickMapWorld(fpsz::render3d::Camera3D const& map_camera,
                                        fpsz::GameMap const& map, float px, float py,
                                        int viewport_w, int viewport_h) {
    fpsz::render3d::Ray const ray = fpsz::render3d::screenRay(
        map_camera, px, py, static_cast<double>(viewport_w), static_cast<double>(viewport_h));
    fpsz::render3d::HeightfieldHit const hit = fpsz::render3d::intersectRayWithHeightfield(
        ray, map, k_map_pick_max_distance_mm, k_map_pick_step_mm);
    if (!hit.hit) return std::nullopt;
    return fpsz::Vec3d{hit.point.x, hit.point.y, hit.point.z};
}

}  // namespace fpsz::app
