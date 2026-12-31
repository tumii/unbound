/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"

/// Relative mouse mode as a function of the screen state: main.cpp
/// evaluates it once per frame and applies it only on change, so no transition can forget it.
namespace unbound::app {

/// \brief Who may own the mouse this frame (see wantsRelativeMouse).
struct MouseOwners {
    bool config_menu_open = false;
    bool loadout_screen_open = false;
    bool match_summary_focused = false;  ///< the summary screen is focused (modal)
    bool large_scoreboard_open = false;
    bool chat_open = false;
    bool tutorial_dialog_open = false;
    /// F5's debug spectate is on (CameraState::debug_spectate): the player's own spectator
    /// cameras keep the capture.
    bool fly_active = false;
    /// The local client is a bodiless spectator (or watches a replay) using the spectator cameras.
    /// Every other local player has (or is about to get) a body, so a player between a spawn
    /// confirm and its first body keeps the capture.
    bool spectating = false;
    /// A spectator holds the look button (right mouse) in a view it turns (free fly, freelook).
    bool spectator_look_held = false;
    AppMode app_mode = AppMode::k_playing;
    ViewMode view_mode = ViewMode::k_side;
};

/// \brief Whether SDL relative mouse mode should be on: every modal (settings, loadout, the
///   focused summary screen, the large scoreboard, chat, tutorial dialog) releases the mouse;
///   outside `k_playing` (map/spawn screen, connecting) it is released; while playing with no modal
///   open it is captured by the player's own debug spectate (`fly_active && !spectating`), a
///   mouselook view of a player with a body
///   (`view_mode != k_side && !spectating`), or a spectator holding the look button
///   (`spectator_look_held`), and released otherwise -- so spectators and replays keep a visible
///   cursor. Pure.
[[nodiscard]] inline bool wantsRelativeMouse(MouseOwners const& owners) {
    bool const modal_open = owners.config_menu_open || owners.loadout_screen_open ||
                            owners.match_summary_focused || owners.large_scoreboard_open ||
                            owners.chat_open || owners.tutorial_dialog_open;
    if (modal_open || owners.app_mode != AppMode::k_playing) return false;
    return (owners.fly_active && !owners.spectating) ||
           (owners.view_mode != ViewMode::k_side && !owners.spectating) ||
           owners.spectator_look_held;
}

}  // namespace unbound::app
