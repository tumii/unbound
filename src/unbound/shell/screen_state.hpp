/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/view_state.hpp"

// The screen the shell shows, the one datum the death and funnel logic both write.
namespace unbound::shell {

/// \brief The screen the shell shows and how the spawn screen on it was opened.
struct ScreenState {
    AppMode app_mode = AppMode::k_playing;  ///< the screen the shell shows
    /// Whether the spawn screen on screen was opened by M (the map key, or M leaving an
    /// after-death view): M wins over a kill-cam that arrives afterwards. Cleared whenever the
    /// spawn screen is not on screen.
    bool spawn_screen_by_map_key = false;
};

}  // namespace unbound::shell
