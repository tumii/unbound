/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/view_state.hpp"

// The large scoreboard across frames: whether it is open, when it closes by itself, and which Tab
// press belongs to it instead of the Tab board.
namespace unbound::shell {

/// \brief The large scoreboard across frames.
struct LargeScoreboardState {
    bool open = false;
    /// The Tab press now held opened or closed the board, so it does not also show the Tab board.
    bool tab_spent = false;
};

/// \brief The frame facts that close the board or end a Tab press.
struct LargeScoreboardGates {
    bool tab_held = false;
    AppMode app_mode = AppMode::k_playing;
    bool settings_open = false;
    bool loadout_screen_open = false;
    bool tutorial_dialog_open = false;
    bool match_summary_focused = false;
    bool highlight_active = false;
    bool summary_arrived = false;  ///< a new match or map summary opened its screen this frame
};

/// \brief Opens the closed board or closes the open one. `by_tab`: a Tab press did it, so
///   tab_spent becomes true; otherwise tab_spent stays.
inline void toggleLargeScoreboard(LargeScoreboardState& state, bool by_tab) {
    state.open = !state.open;
    state.tab_spent = state.tab_spent || by_tab;
}

/// \brief Closes the board when app_mode is not k_playing or any flag of `gates` other than
///   tab_held is true, and clears tab_spent when tab_held is false. Never opens it.
inline void observeLargeScoreboard(LargeScoreboardState& state, LargeScoreboardGates const& gates) {
    bool const closes = gates.app_mode != AppMode::k_playing || gates.settings_open ||
                        gates.loadout_screen_open || gates.tutorial_dialog_open ||
                        gates.match_summary_focused || gates.highlight_active ||
                        gates.summary_arrived;
    state.open = state.open && !closes;
    state.tab_spent = state.tab_spent && gates.tab_held;
}

}  // namespace unbound::shell
