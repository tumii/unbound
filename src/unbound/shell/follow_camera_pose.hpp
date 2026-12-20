/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent.hpp"

// The spectator camera's destination poses: the exact pose the 3D
// backend's follow camera takes on an agent, and the map's terrain top for the top view. A leaf so
// main.cpp need not name render:view_cameras itself (see the `main` cc_binary comment).
namespace unbound::app {

/// \brief The pose the 3D backend's follow camera has on `agent` this frame, so a fly-to glide
///   ends exactly where the follow camera takes over.
/// \detail The anchor is the agent's feet blended like `buildFrameScene` blends a follow target:
///   `lerpPoint(body.prev_position, body.position, agent_frac)`, in whole mm. `k_first`: at
///   `render::firstPersonCameraPositionMm(map, anchor, agent.spawn.suit_type, look.yaw_rad,
///   look.pitch_rad)`, oriented (`look`). Else
///   (`k_third`, `k_freelook`): `render::updateThirdPersonCamera` with heading `look.yaw_rad`, view
///   pitch `look.pitch_rad`, arm pitch 0, distance `rig.distance_mm * distance_scale`, height the
///   suit's height plus `rig.height_above_head_mm`, side `rig.side_mm` and the camera boom against
///   `map`: position, yaw and pitch of that camera. Pure.
/// \pre `agent.spawn.suit_type` is a valid suit; 0 <= agent_frac <= 1.
/// \todo ISSUE 26-09-13-00 Fix chase camera upslope collapse and weapon occlusion
[[nodiscard]] CameraPose followCameraPose(PlayerState const& agent, ui::FollowView view,
                                          ui::FollowLook const& look, ThirdPersonRig const& rig,
                                          double distance_scale, GameMap const& map,
                                          double agent_frac);

/// \brief How far ahead of a moved death-cam start the view must be clear.
inline constexpr double k_death_cam_view_clear_mm = 2000.0;

/// \brief The death cam's start moved past the solid geometry on its rise line, so the rise
///   from it toward `top` never shows the inside of a wall, roof or the terrain.
/// \detail The rise runs along the straight segment from `start.position_mm` to
///   `top.position_mm`. Points on it are tested with render3d::cameraPointClear (the map volume
///   and every structure, with render::k_camera_arm_clearance_mm) at `start` (distance 0), every
///   render::k_camera_arm_step_mm along it, and `top`. With no blocked point, `start` is returned
///   unchanged. Otherwise, with `t` the distance of the last blocked point, the result is the
///   point at min(t + step, length) along the segment, with `start`'s yaw and pitch: the death
///   cam starts past the last blocked sample, so it cuts to outside instead of climbing through
///   the roof. The test resolution is the step: a feature thinner than it can be missed.
///   Obstacles are gathered per span of 32 samples, the spans are scanned from `top` back toward
///   `start` (the first blocked sample met is the last one along the line), and a span with no
///   obstacle that lies wholly above `max_terrain_mm` plus the clearance is skipped as clear; the
///   result equals that of testing every sample, `max_terrain_mm` being the precomputed
///   maxTerrainHeightMm(map) so the call does not scan the terrain itself.
///   A moved start also faces clear air: from that point the search advances by `step` while the
///   point k_death_cam_view_clear_mm ahead of it along `start`'s view direction (yaw and pitch as
///   render's CameraPose defines them: yaw 0 looks along +x, positive yaw turns toward +y, positive
///   pitch looks up) is not render3d::cameraPointClear (over its own obstacles), up to `top`, so
///   the first frames of the rise do not face a wall. A start with no blocked point is returned
///   unchanged whatever it faces. Pure.
/// \pre `map` passes validateLayerOrder (as render3d::cameraPointClear needs) and
///   `map.structure_grid` was built over `map.structures` as they are now (as
///   render3d::cameraObstacles needs); `max_terrain_mm == maxTerrainHeightMm(map)`.
/// \todo ISSUE 26-12-20-10 The cleared start takes up to 5.4 ms on ubd_skatepark (centre death)
/// \todo ISSUE 26-12-21-06 The terrain's shade and grid change with camera height (the death cam's
/// descent flickers in tone)
[[nodiscard]] CameraPose deathCamClearStart(GameMap const& map, CameraPose const& start,
                                            CameraPose const& top, double max_terrain_mm);

/// \brief The highest terrain height of any layer of `map` in mm; 0 for a map without counted
///   heights, and never below 0. NaN holes and the samples of a bounded pair that are not in use
///   (`pairSampleInUse`) are not counted. Pure.
/// \pre `buildRegionIndex` has run on `map`.
[[nodiscard]] double maxTerrainHeightMm(GameMap const& map);

}  // namespace unbound::app
