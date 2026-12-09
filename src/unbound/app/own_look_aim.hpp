/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/state/agent.hpp"

// The player's own crosshair aim while debug spectate shows another camera: the main loop aims
// the body along this ray instead of the spectator camera's.
namespace unbound::app {

/// \brief The aim point (world mm) of the player's own first-person view while debug spectate
///   shows another camera: `render3d::heightfieldHitOrFarPoint` of the ray from
///   `eyePointForLook(body, yaw_rad, pitch_rad)` along `aimDirFromYawPitch(yaw_rad, pitch_rad)`
///   over `map`, out to `render::k_third_aim_max_distance_mm` in `render::k_third_aim_step_mm`
///   steps: the first layer 0 terrain hit, else the ray's far end. Pure.
/// \pre `body.spawn.suit_type` valid; `yaw_rad`, `pitch_rad` finite.
/// \detail The spectator camera on screen is not the player's camera, so its crosshair pick would
///   aim the body along the followed agent's look; this ray is the player's own first-person
///   crosshair ray, independent of what is drawn.
/// \todo ISSUE 26-10-18-03 Debug spectate aim: eye ray versus the chase camera's crosshair
[[nodiscard]] Vec3d ownLookAim(PlayerState const& body, double yaw_rad, double pitch_rad,
                               GameMap const& map);

}  // namespace unbound::app
