#ifndef UNBOUND_APP_VIEW_CAMERAS_HPP
#define UNBOUND_APP_VIEW_CAMERAS_HPP

#include <optional>

#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/render3d/camera3d.hpp"
#include "src/unbound/world/map_data.hpp"

// The 3D path's per-frame camera placement: the gameplay chase camera, the
// third/first-person mouselook cameras, and the static top-down map-select
// (respawn) camera plus its screen-pixel -> terrain pick. All pure presentation
// (the sim never sees any of it); the main loop owns the Camera3D objects and
// the view-mode state, these only position them.
namespace unbound::app {

// Positions the gameplay chase camera from the ego's position and the active
// slice. Called directly each frame (no smoothing), so it always tracks the ego
// exactly and needs no respawn snap. `dolly_distance_mm` is the wheel-controlled
// perpendicular offset.
void updateChaseCamera(unbound::render3d::Camera3D* camera, unbound::render3d::Vec3 const& ego_pos,
                       unbound::Slice const& slice, double dolly_distance_mm);

// Positions the third-person mouselook camera: behind the ego along the negative
// horizontal heading at the wheel-dollied distance, lifted k_third_height_mm,
// oriented (heading_yaw, view_pitch).
void updateThirdPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos, double heading_yaw,
                             double view_pitch, double dolly_distance_mm);

// Positions the first-person eye-height camera at the ego's feet plus
// `eye_height_mm`, looking along the shared mouselook yaw/pitch. No dolly.
void updateFirstPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos, double eye_height_mm,
                             double heading_yaw, double view_pitch);

// First-person eye height above the ego's feet for a suit: the full capsule
// height (cylinder + both hemispherical caps) less k_first_eye_offset_mm, so the
// eye rides just below the head top. Dimensions come from the suit table.
[[nodiscard]] double firstPersonEyeHeightMm(unbound::SuitType suit_type);

// Builds the static map-select camera framing the whole map from above, pulled
// back along -forward far enough to fit the map diagonal in the FOV.
[[nodiscard]] unbound::render3d::Camera3D makeMapSelectCamera(unbound::GameMap const& map);

// Screen pixel -> world point on the terrain via the map camera, the 3D
// counterpart of birdsEyeScreenToWorld. Returns nullopt when the ray misses the
// terrain (e.g. a click on empty sky past the map edge).
[[nodiscard]] std::optional<unbound::Vec3d> pickMapWorld(
    unbound::render3d::Camera3D const& map_camera, unbound::GameMap const& map, float px, float py,
    int viewport_w, int viewport_h);

}  // namespace unbound::app

#endif  // UNBOUND_APP_VIEW_CAMERAS_HPP
