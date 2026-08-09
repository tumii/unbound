#include "src/unbound/app/view_cameras.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/app/suit_render.hpp"
#include "src/unbound/app/view_tuning.hpp"
#include "src/unbound/render3d/heightfield_pick.hpp"

namespace unbound::app {

void updateChaseCamera(unbound::render3d::Camera3D* camera, unbound::render3d::Vec3 const& ego_pos,
                       unbound::Slice const& slice, double dolly_distance_mm) {
    // cam_side = slice.direction rotated -90 deg about +z; see the side-choice
    // note on k_chase_distance_default_mm.
    unbound::render3d::Vec3 const cam_side =
        unbound::render3d::normalized({slice.direction.y, -slice.direction.x, 0.0});
    unbound::render3d::Vec3 const position = ego_pos + cam_side * dolly_distance_mm +
                                             unbound::render3d::Vec3{0.0, 0.0, k_chase_height_mm};
    unbound::render3d::Vec3 const target =
        ego_pos + unbound::render3d::Vec3{0.0, 0.0, k_chase_look_height_mm};
    unbound::render3d::Vec3 const forward = unbound::render3d::normalized(target - position);

    camera->position = position;
    camera->yaw = std::atan2(forward.y, forward.x);
    camera->pitch = std::asin(std::clamp(forward.z, -1.0, 1.0));
    camera->vertical_fov = k_chase_vertical_fov;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

void updateThirdPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos, double heading_yaw,
                             double view_pitch, double dolly_distance_mm) {
    unbound::render3d::Vec3 const heading{std::cos(heading_yaw), std::sin(heading_yaw), 0.0};
    camera->position = ego_pos - heading * dolly_distance_mm +
                       unbound::render3d::Vec3{0.0, 0.0, k_third_height_mm};
    camera->yaw = heading_yaw;
    camera->pitch = view_pitch;
    camera->vertical_fov = k_chase_vertical_fov;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

void updateFirstPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos, double eye_height_mm,
                             double heading_yaw, double view_pitch) {
    camera->position = ego_pos + unbound::render3d::Vec3{0.0, 0.0, eye_height_mm};
    camera->yaw = heading_yaw;
    camera->pitch = view_pitch;
    camera->vertical_fov = k_chase_vertical_fov;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

double firstPersonEyeHeightMm(unbound::SuitType suit_type) {
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(suit_type);
    double const total_height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    return total_height_mm - k_first_eye_offset_mm;
}

unbound::render3d::Camera3D makeMapSelectCamera(unbound::GameMap const& map) {
    unbound::render3d::Camera3D cam;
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
    unbound::render3d::Vec3 const forward = unbound::render3d::cameraBasis(cam).forward;
    cam.position = unbound::render3d::Vec3{0.0, 0.0, 0.0} - forward * k_map_cam_height_mm;
    return cam;
}

std::optional<unbound::Vec3d> pickMapWorld(unbound::render3d::Camera3D const& map_camera,
                                           unbound::GameMap const& map, float px, float py,
                                           int viewport_w, int viewport_h) {
    unbound::render3d::Ray const ray = unbound::render3d::screenRay(
        map_camera, px, py, static_cast<double>(viewport_w), static_cast<double>(viewport_h));
    unbound::render3d::HeightfieldHit const hit = unbound::render3d::intersectRayWithHeightfield(
        ray, map, k_map_pick_max_distance_mm, k_map_pick_step_mm);
    if (!hit.hit) return std::nullopt;
    return unbound::Vec3d{hit.point.x, hit.point.y, hit.point.z};
}

}  // namespace unbound::app
