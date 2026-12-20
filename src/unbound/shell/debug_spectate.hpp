/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "src/unbound/ui/spectator_camera.hpp"
#include "unbound/state/controls.hpp"

// F5's debug spectate: the spectator camera set and HUD on the player's own match while the body
// keeps playing. These pure rules decide which cameras are active and what the body receives.
namespace unbound::app {

/// \brief What the local body receives while F5's debug spectate is on.
/// \detail k_full: keys and mouse drive the body as in play. k_keys: keys drive the body, the mouse
///   turns the spectator freelook orbit, the body's view yaw/pitch and aim target hold. k_none: a
///   neutral input (no movement, jet, ski, attach, laser, fire, throw, switch, jump, dash, melee,
///   reload; view yaw/pitch and aim target held); the keys and mouse drive the spectator camera.
enum class BodyInputRoute : std::uint8_t { k_full, k_keys, k_none };

/// \brief The body-input route for a debug-spectate frame in `mode` with follow view `view`.
/// \detail k_follow + k_first or k_third -> k_full; k_follow + k_freelook -> k_keys; k_free_fly,
///   k_top and k_flying_to (to an agent or the top view) -> k_none, whatever `view` is. The target
///   (the ego or another agent) does not matter. Pure.
[[nodiscard]] constexpr BodyInputRoute debugSpectateBodyRoute(ui::SpectatorMode mode,
                                                              ui::FollowView view) {
    if (mode != ui::SpectatorMode::k_follow) return BodyInputRoute::k_none;
    return view == ui::FollowView::k_freelook ? BodyInputRoute::k_keys : BodyInputRoute::k_full;
}

/// \brief Whether the spectator camera set (keys, stepping, scene override) is active: the server
///   says the player is watching (`server_watching`: watching, kill-cam or the death cam's pose) or
///   F5's debug spectate is on. Pure.
[[nodiscard]] constexpr bool spectatorCamerasActive(bool server_watching, bool debug_spectate) {
    return server_watching || debug_spectate;
}

/// \brief The PlayerControls a body gets this frame under `route`.
/// \detail k_full returns `live` unchanged. k_keys returns `live` with view_yaw, view_pitch and
///   aim_target replaced by `held`'s. k_none returns `held`'s view_yaw, view_pitch and aim_target
///   and `live`'s tick, every other field at its PlayerControls{} default. Pure.
[[nodiscard]] PlayerControls routedBodyControls(BodyInputRoute route, PlayerControls const& live,
                                                PlayerControls const& held);

/// \brief The PlayerIntents a body gets this frame under `route`: `live` for k_full and k_keys,
///   PlayerIntents{} (no jump, dash, fire, melee, reload, throw or slot switch) for k_none. Pure.
[[nodiscard]] PlayerIntents routedBodyIntents(BodyInputRoute route, PlayerIntents const& live);

}  // namespace unbound::app
