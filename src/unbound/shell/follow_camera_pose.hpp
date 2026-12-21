/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/ui/death_zoom.hpp"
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

/// \brief The death cam's rise path from `start` toward `top`, shaped by terrain only:
///   structures never block it, so the camera passes through buildings.
/// \detail A point is clear iff its z is above max_terrain_mm + render::k_camera_arm_clearance_mm
///   or render3d::cameraTerrainClear holds there with that clearance. A line a->b is sampled every
///   render::k_camera_arm_step_mm from a, with b last. In order:
///   1. A `start` whose position is not clear moves along start->top to min(t + step, length),
///      t the distance of the line's last non-clear sample, keeping its yaw and pitch; the
///      result's `start` is that pose (else `start` unchanged). The moved start is clear: it is
///      the sample after the last non-clear one, or `top` itself; `top` is clear whenever its z
///      is above max_terrain_mm + clearance, as the top view's is. Only a `top` that is not clear
///      yields a moved start that is not clear (it is then `top`).
///   2. dolly_end = S + ui::deathCamDollyDirection(S) * reach, S the result's `start` (the moved
///      start from step 1, else `start`), where reach is
///      ui::k_death_cam_dolly_mm when every back-off sample (step, 2 step, ..., the dolly length
///      last) is clear, else the distance of the last clear sample before the first non-clear one
///      (0 when the first is not clear).
///   3. Every sample of dolly_end->top clear: leg_from = dolly_end, no arc.
///   4. Else, with C = (dolly_end.x, dolly_end.y, top.z) and the Bezier dolly_end, C, top sampled
///      at u = k/m, m = max(1, ceil((|C - dolly_end| + |top - C|) / step)): every sample clear
///      gives leg_from = dolly_end and arc_control = C.
///   5. Else leg_from is the point of dolly_end->top at min(t + step, length), t the distance of
///      that line's last non-clear sample; no arc (the camera cuts there at
///      ui::k_death_cam_look_ns).
///   The test resolution is the step: terrain thinner than it can be missed. Pure.
/// \pre `map` passes validateLayerOrder; max_terrain_mm == maxTerrainHeightMm(map).
/// \todo ISSUE 26-12-20-10 The death cam's rise path takes up to 7.4 ms on ubd_skatepark
/// \todo ISSUE 26-12-21-10 The death cam's back-off shows a flat grey frame while it passes through
/// a wall
/// \todo ISSUE 26-12-21-06 The terrain's shade and grid change with camera height (the death cam's
/// descent flickers in tone)
[[nodiscard]] ui::DeathCamRise deathCamRise(GameMap const& map, CameraPose const& start,
                                            CameraPose const& top, double max_terrain_mm);

/// \brief The highest terrain height of any layer of `map` in mm; 0 for a map without counted
///   heights, and never below 0. NaN holes and the samples of a bounded pair that are not in use
///   (`pairSampleInUse`) are not counted. Pure.
/// \pre `buildRegionIndex` has run on `map`.
[[nodiscard]] double maxTerrainHeightMm(GameMap const& map);

}  // namespace unbound::app
