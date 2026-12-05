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

/// \brief The highest terrain height of any layer of `map` in mm; 0 for a map without counted
///   heights, and never below 0. NaN holes and the samples of a bounded pair that are not in use
///   (`pairSampleInUse`) are not counted. Pure.
/// \pre `buildRegionIndex` has run on `map`.
[[nodiscard]] double maxTerrainHeightMm(GameMap const& map);

}  // namespace unbound::app
