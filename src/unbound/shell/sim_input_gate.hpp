/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/view_state.hpp"

// Whether the physics sim should receive this frame's live device input at
// all. Pure data/algorithm leaf (see join_flow.hpp's mapKeyReopen for
// the same pattern) so the controls' modal gate has one rule
// instead of an ad hoc condition list.
namespace unbound::app {

/// \brief The sim receives input only while the app is PLAYING and no modal (config menu, chat
///   input, loadout screen, a tutorial dialog -- the name dialog
///   or a teaching popup) owns the keyboard/mouse.
/// \detail A spawn hold is not a gate: the held body ignores commands in the sim itself
///   (physics/physics_world.hpp's heldInput), and the slot keys must still reach it, so there is
///   no `spawn_countdown_active`-style parameter. The map/spawn picker's own AppMode
///   values are the other state that reads as not-playing. `tutorial_dialog_open`
///   (tutorial/shell_state.hpp's TutorialShell::dialogOpen) is the fourth modal owner: typing a
///   name or reading a popup never moves the suit.
[[nodiscard]] constexpr bool simInputLive(AppMode app_mode, bool config_menu_open,
                                          bool chat_input_open, bool loadout_screen_open,
                                          bool tutorial_dialog_open) {
    return app_mode == AppMode::k_playing && !config_menu_open && !chat_input_open &&
           !loadout_screen_open && !tutorial_dialog_open;
}

}  // namespace unbound::app
