/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#ifndef UNBOUND_APP_VIEW_CAMERAS_HPP
#define UNBOUND_APP_VIEW_CAMERAS_HPP

#include <limits>
#include <optional>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/map_view.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"

// The 3D path's per-frame camera placement: the gameplay chase camera, the
// third/first-person mouselook cameras, and the static top-down map-select
// (respawn) camera plus its screen-pixel -> terrain pick. All pure presentation
// (the sim never sees any of it); the main loop owns the Camera3D objects and
// the view-mode state, these only position them.
namespace unbound::render {

/// \brief Height above the feet of the boom's base for the third-person and chase cameras, mm
///   (engineering: inside every suit's capsule together with a k_camera_arm_clearance_mm stencil,
///   so the base is clear wherever the body is).
inline constexpr double k_camera_boom_base_height_mm = 900.0;

/// \brief How far outside a suit's capsule the camera still counts as inside it, mm
///   (engineering: covers the shield shell and the armour plates).
inline constexpr double k_camera_suit_hide_margin_mm = 150.0;

/// \brief Whether `camera_mm` lies inside the capsule of a suit standing with its feet at
///   `feet_mm`, inflated by k_camera_suit_hide_margin_mm.
/// \pre radius_mm > 0; height_mm >= 2 * radius_mm.
/// \detail True iff the distance from `camera_mm` to the segment from `feet_mm + (0, 0,
///   radius_mm)` to `feet_mm + (0, 0, height_mm - radius_mm)` is strictly less than
///   `radius_mm + k_camera_suit_hide_margin_mm`. The 3D renderer skips that suit's body mesh and
///   shield and overcharge shells and draws only the flames of its thrusters while this holds for
///   the active camera. Pure.
[[nodiscard]] bool cameraInsideSuit(unbound::render3d::Vec3 const& camera_mm,
                                    unbound::render3d::Vec3 const& feet_mm, double radius_mm,
                                    double height_mm);

/// \brief Positions the gameplay chase camera from the ego's position and the active slice.
/// \detail Called directly each frame (no smoothing), so it always tracks the ego exactly and
///   needs no respawn snap. `dolly_distance_mm` is the wheel-controlled perpendicular offset.
///   `map` resolves render3d::resolveCameraBoom (render/camera_arm.hpp) from the base `ego_pos +
///   (0, 0, k_camera_boom_base_height_mm)` over the pivot `ego_pos + (0, 0, k_chase_height_mm)` to
///   `pivot + side * dolly_distance_mm`, with k_camera_arm_clearance_mm and k_camera_arm_step_mm,
///   so the camera stops before terrain, region walls and structures. The look target is
///   unchanged. Leaves `camera->vertical_fov` untouched --
///   projection (including FOV) is
///   the renderer's own responsibility (render/renderer3d_impl.cpp), placement is this function's.
void updateChaseCamera(unbound::render3d::Camera3D* camera, unbound::render3d::Vec3 const& ego_pos,
                       unbound::Slice const& slice, double dolly_distance_mm,
                       unbound::GameMap const& map);

/// \brief Positions the third-person mouselook camera. The pivot is `ego_pos` lifted `height_mm`.
///   The desired eye is the pivot moved back `dolly_distance_mm` along the negative
///   horizontal heading_yaw direction and `side_mm` along the heading's right
///   (sin heading_yaw, -cos heading_yaw, 0), resolved by the camera boom. Oriented
///   (heading_yaw, view_pitch).
/// \detail The position is render3d::resolveCameraBoom from the base `ego_pos + (0, 0,
///   k_camera_boom_base_height_mm)` over the pivot to the desired eye, with
///   k_camera_arm_clearance_mm and k_camera_arm_step_mm; on an open map (every boom point clear)
///   the eye is exactly the desired point. The arm stays horizontal:
///   looking up or down tilts the camera in place rather than flying it up.
///   `side_mm` > 0 puts the camera to the body's right, so the body appears left of the screen
///   centre. Legacy callers pass `k_third_height_mm` and 0. Leaves `camera->vertical_fov`
///   untouched, same as updateChaseCamera; sets near/far to k_chase_near_mm / k_chase_far_mm.
void updateThirdPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos, double heading_yaw,
                             double view_pitch, double dolly_distance_mm, double height_mm,
                             double side_mm, unbound::GameMap const& map);

/// \brief The first-person eye's offset from the ego's feet (mm) for `suit_type` looking along
///   (`heading_yaw`, `view_pitch`): `(f cos heading_yaw, f sin heading_yaw, u)` with `(f, u) =
///   lookEyeOffset(suit_type, view_pitch)` (kinematics/look_rig.hpp) in mm. The same point the
///   simulation's `eyePointForLook` gives for that look, relative to the feet.
/// \pre `suit_type < suit::SuitType::k_count`; angles finite.
/// \detail At `view_pitch == 0`: `(e.forward cos heading_yaw, e.forward sin heading_yaw,
///   eyeHeightMm(suit_type))` with `e = eyeRestPoint` of the suit's body proportions. Pure.
[[nodiscard]] unbound::render3d::Vec3 firstPersonEyeOffsetMm(unbound::suit::SuitType suit_type,
                                                             double heading_yaw, double view_pitch);

/// \brief Daylight the first-person camera keeps from a floor or ceiling of the map volume, mm
///   (engineering; below every suit's height minus its highest eye height).
inline constexpr double k_first_person_eye_clearance_mm = 30.0;
/// \brief Marching step of the first-person camera's arm, mm (engineering).
inline constexpr double k_first_person_eye_step_mm = 50.0;

/// \brief Where the first-person camera stands for a body with its feet at `ego_pos`: the eye
///   point `ego_pos + firstPersonEyeOffsetMm(suit_type, heading_yaw, view_pitch)` when the way
///   to it is clear of the map volume, else the furthest clear point towards it.
/// \pre as `firstPersonEyeOffsetMm`; `map` as `render3d::resolveSpringArm` needs it.
/// \detail With `o` that offset, `pivot = ego_pos + (0, 0, o.z)` (the body's axis at the eye's
///   height) and `eye = ego_pos + o`, the result is `render3d::resolveSpringArm(map, pivot, eye,
///   0, k_first_person_eye_clearance_mm, k_first_person_eye_step_mm).position`. So: it lies on
///   the segment from `pivot` to `eye`, at the eye's height; it is exactly `eye` when no
///   marching sample of that segment is nearer than the clearance to a floor or ceiling of the
///   map's solid intervals or inside them; otherwise it is the last clear point before the first
///   blocked sample (bisection-refined), and `pivot` itself when `pivot` is not clear. When the
///   view pitches up the offset points behind the axis and the arm runs backwards. Structures
///   are not queried. On a map whose volume the segment never meets (open ground) the result
///   equals `eye` bit for bit. Pure.
[[nodiscard]] unbound::render3d::Vec3 firstPersonCameraPositionMm(
    unbound::GameMap const& map, unbound::render3d::Vec3 const& ego_pos,
    unbound::suit::SuitType suit_type, double heading_yaw, double view_pitch);

/// \brief Positions the first-person camera at `firstPersonCameraPositionMm(map, ego_pos,
///   suit_type, heading_yaw, view_pitch)`, looking along (`heading_yaw`, `view_pitch`). No dolly.
/// \pre as `firstPersonCameraPositionMm`.
/// \detail Leaves `camera->vertical_fov` untouched, same as updateChaseCamera. Sets near/far to
///   k_chase_near_mm / k_chase_far_mm and `camera->roll = 0`: this is the frame's roll-free
///   placement; the ego's first-person tilt (`firstPersonTiltRad`) is applied by the renderer after
///   the body motion resolves.
void updateFirstPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos,
                             unbound::suit::SuitType suit_type, double heading_yaw,
                             double view_pitch, unbound::GameMap const& map);

/// \brief The first-person camera roll for an ego whose smoothed board roll is `board_roll_rad`
///   (animation/body_motion.hpp BodyMotion::board_roll):
///   `board_roll_rad * clamp(tilt_percent, 0, 100) / 100`.
/// \detail 0 at 0 percent or a zero board roll; equal to `board_roll_rad` at 100; same sign as
///   `board_roll_rad`; out-of-range percentages clamp. Pure.
[[nodiscard]] double firstPersonTiltRad(double board_roll_rad, int tilt_percent);

/// \brief The ortho half-height (world mm) that guarantees a `map_width_m` x `map_depth_m` map
///   fits inside `usable_width_px` x `window_height_px`.
/// \detail camera3d.cpp's orthographic projectionMatrix gives the ortho box a UNIFORM pixel scale
///   (half-width = half-height * window_width/window_height), so "half-height" alone parametrizes
///   the whole box -- with `fit_margin` extra slack multiplied on top of whichever axis is
///   tighter. Degenerates to exactly `fit_margin * diagonal * 0.5` (the map's diagonal is >= both
///   its own axes, so that alone already clears the DEPTH axis, and the WIDTH axis too for a
///   wide-enough `usable_width_px`) whenever the width term does not dominate -- so a window with
///   nothing reserved from `usable_width_px` sizes identically to that simpler formula. Pure: the
///   property worth pinning -- "the whole map lands inside usable_width_px for ANY window size and
///   map extent" -- is a gtest (view_cameras_test.cc), not an eyeballed margin.
[[nodiscard]] double orthoHalfHeightMmToFit(double map_width_m, double map_depth_m,
                                            double usable_width_px, double window_height_px,
                                            double fit_margin);

/// \brief Builds the static map-select camera framing the whole of `map` from above, pulled back
///   along -forward far enough to fit the map diagonal in the FOV.
/// \detail Re-centered left by half of view_tuning.hpp's `k_funnel_dialog_reserved_width_px` so
///   the funnel's fixed dialog column (main.cpp) never overlaps it -- the 2D counterpart is
///   renderer.cpp's makeBirdsEyeCamera. `window_height` is the viewport this frame; the ortho
///   box's pixel scale is uniform (its half-width is half-height*aspect), so the RE-CENTRE math
///   only needs the height. `window_width`, when known, additionally GUARANTEES the map's width
///   fits the funnel dialog column's usable width (orthoHalfHeightMmToFit above) -- omitted (the
///   default), the box sizes off the map diagonal alone.
///   A caller that only has `window_height` handy still gets a correctly re-centered camera, just
///   without the width guarantee. The reserved dialog column is `k_funnel_dialog_reserved_width_px
///   * ui_scale` drawable pixels (the column is laid out in logical px, render/ui_scale.hpp); with
///   ui_scale 1 the result equals the unscaled column's. With `reserve_funnel_column` false (no
///   funnel column on screen, as while connecting) the reserved column is 0 px: the map is
///   centred in the whole window (position x and y 0) and `window_width` is the usable width.
/// \pre ui_scale > 0.
[[nodiscard]] unbound::render3d::Camera3D makeMapSelectCamera(
    unbound::GameMap const& map, int window_height, float ui_scale,
    std::optional<int> window_width = std::nullopt, bool reserve_funnel_column = true);

/// \brief Screen pixel -> world point on the terrain via `map_camera`, the 3D counterpart of
///   birdsEyeScreenToWorld.
/// \detail Returns nullopt when the ray misses the terrain (e.g. a click on empty sky past the
///   map edge). `ground_top_mm` (normally `render3d::heightfieldTopMm(map)`) only bounds the
///   march and never changes the result (see `render3d::intersectRayWithHeightfield`).
[[nodiscard]] std::optional<unbound::Vec3d> pickMapWorld(
    unbound::render3d::Camera3D const& map_camera, unbound::GameMap const& map, float px, float py,
    int viewport_w, int viewport_h, double ground_top_mm = std::numeric_limits<double>::infinity());

/// \brief The map-select camera for `view`, derived from the whole-map fit camera.
/// \detail Copies `fit`, sets `ortho_half_height_mm = fit.ortho_half_height_mm / view.zoom`,
///   `position.x = fit.position.x / view.zoom + view.center_x_mm`, `position.y = fit.position.y /
///   view.zoom + view.center_y_mm` (the fit position is only the funnel-column offset expressed in
///   mm at the fit scale, so it shrinks with zoom and the column stays clear); z, yaw, pitch, near,
///   far, orthographic unchanged. `MapViewState{}` returns `fit` unchanged. Pure.
/// \pre `fit` came from makeMapSelectCamera; view.zoom >= 1.
[[nodiscard]] unbound::render3d::Camera3D applyMapView(unbound::render3d::Camera3D const& fit,
                                                       MapViewState const& view);

}  // namespace unbound::render

#endif  // UNBOUND_APP_VIEW_CAMERAS_HPP
