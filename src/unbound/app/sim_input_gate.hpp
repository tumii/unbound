#pragma once

#include "src/unbound/render/view_state.hpp"

// Whether the physics sim should receive this frame's live device input at
// all. Pure data/algorithm leaf (see join_flow.hpp's respawnKeyReopen /
// mapKeyReopen for the same pattern) so main.cpp's modal gate has one rule
// instead of an ad hoc condition list.
namespace unbound::app {

/// \brief The sim receives input only while the app is actually PLAYING.
/// \detail Four other states read app_mode == k_playing but are not: the map/spawn picker
///   (its own AppMode values), a spawn countdown (the 3D preview keeps app_mode at
///   k_playing so it can own the frame, but no body exists yet to move -- see main.cpp's
///   respawn_fire_at_ns), and any modal (config menu, chat input, the loadout screen) that
///   owns keyboard/mouse focus instead of the sim.
[[nodiscard]] constexpr bool simInputLive(AppMode app_mode, bool spawn_countdown_active,
                                          bool config_menu_open, bool chat_input_open,
                                          bool loadout_screen_open) {
    return app_mode == AppMode::k_playing && !spawn_countdown_active && !config_menu_open &&
           !chat_input_open && !loadout_screen_open;
}

}  // namespace unbound::app
