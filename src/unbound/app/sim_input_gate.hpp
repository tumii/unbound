#pragma once

#include "src/unbound/render/view_state.hpp"

// Whether the physics sim should receive this frame's live device input at
// all. Pure data/algorithm leaf (see join_flow.hpp's respawnKeyReopen /
// mapKeyReopen for the same pattern) so main.cpp's modal gate has one rule
// instead of an ad hoc condition list.
namespace unbound::app {

/// \brief The sim receives input only while the app is PLAYING and no modal (config menu, chat
///   input, loadout screen, the tutorial's key walkthrough, a tutorial dialog -- the name dialog
///   or a teaching popup) owns the keyboard/mouse.
/// \detail A spawn hold is not a gate: the held body ignores commands in the sim itself
///   (physics/physics_world.hpp's heldInput), and the slot keys must still reach it, so there is
///   no `spawn_countdown_active`-style parameter any more (PLAN-spawn-funnel deleted the
///   client-side countdown/preview this used to gate off). The map/spawn picker's own AppMode
///   values are the other state that reads as not-playing. The tutorial's key walkthrough is a
///   fourth modal owner: while it is open the player is pressing keys AT it, and none of those
///   presses may reach the sim. `tutorial_dialog_open` (app/tutorial_shell.hpp's
///   TutorialShell::dialogOpen) is the fifth: typing a name or reading a popup never moves the
///   suit.
[[nodiscard]] constexpr bool simInputLive(AppMode app_mode, bool config_menu_open,
                                          bool chat_input_open, bool loadout_screen_open,
                                          bool key_picker_open, bool tutorial_dialog_open) {
    return app_mode == AppMode::k_playing && !config_menu_open && !chat_input_open &&
           !loadout_screen_open && !key_picker_open && !tutorial_dialog_open;
}

}  // namespace unbound::app
