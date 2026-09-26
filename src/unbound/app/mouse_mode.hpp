#pragma once

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"

// Relative mouse mode as a function of the screen state (PLAN-client-session-fixes): main.cpp
// evaluates it once per frame and applies it only on change, so no transition can forget it.
namespace unbound::app {

/// \brief Who may own the mouse this frame (see wantsRelativeMouse).
struct MouseOwners {
    bool config_menu_open = false;
    bool loadout_screen_open = false;
    bool chat_open = false;
    bool key_picker_open = false;
    bool tutorial_dialog_open = false;
    bool fly_active = false;
    bool spectate_following = false;
    AppMode app_mode = AppMode::k_playing;
    ViewMode view_mode = ViewMode::k_side;
};

/// \brief Whether SDL relative mouse mode should be on: every modal (settings, loadout, chat,
///   key picker, tutorial dialog) releases the mouse; outside `k_playing` (map/spawn screen,
///   connecting) it is released; while playing with no modal open it is captured by the fly
///   camera, a mouselook view (`view_mode != k_side`) or a spectator's follow camera, and
///   released otherwise. Pure.
[[nodiscard]] inline bool wantsRelativeMouse(MouseOwners const& owners) {
    bool const modal_open = owners.config_menu_open || owners.loadout_screen_open ||
                            owners.chat_open || owners.key_picker_open ||
                            owners.tutorial_dialog_open;
    if (modal_open || owners.app_mode != AppMode::k_playing) return false;
    return owners.fly_active || owners.view_mode != ViewMode::k_side || owners.spectate_following;
}

}  // namespace unbound::app
