#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "src/unbound/app/connect_progress.hpp"
#include "src/unbound/app/key_picker.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/ui/join_flow.hpp"

// The shell's own ImGui windows that are neither a HUD layout element nor a menu module of
// their own: the modal dim backdrop, the connecting box, the map-select funnel panel and the
// spawn confirm button. Moved verbatim out of main.cpp so tools/scene_viewer submits the same
// windows the game does. Every function here submits ImGui windows and must be called between
// the renderer's beginFrame and drawFrame, on the render thread, with an ImGui frame open.
namespace unbound::app {

/// \brief Submits the full-viewport, input-transparent black backdrop at alpha 120/255 the
///   modal menus (settings, loadout screen) sit on.
/// \detail One window named `##modal_dim`; call at most once per frame (a second call draws a
///   darker backdrop). Reads `ImGui::GetIO().DisplaySize` for its size.
void drawModalDim();

/// \brief Submits the centred "Connecting to <host>:<port> ..." auto-sized box shown while
///   `AppMode::k_connecting`, followed by `connectHintLines(progress, port)` (one line per
///   entry, empty once `progress.connected`).
/// \pre window_width > 0 && window_height > 0.
void drawConnectingBox(std::string const& host, std::uint16_t port, int window_width,
                       int window_height, ConnectProgress const& progress);

/// \brief What the funnel panel's buttons do. Each may be empty (`std::function` unset) --
///   the button then draws but a click is a no-op (tools/scene_viewer).
struct FunnelPanelActions {
    std::function<void(std::uint8_t team)> request_team;
    std::function<void()> request_auto_team;
    std::function<void()> request_spectate;
    std::function<void(int index, Loadout const&)> choose_loadout;  ///< index 1..9
};

/// \brief Submits the map-select "Loadout" panel: heading, the team block, a separator, and the
///   nine saved loadouts.
/// \detail Team block: when `funnel.team_count > 0` first one wide `Auto (F5)` button (248 px,
///   tinted while `funnel.auto_pending`); then a two-column table (120 px each): column 1 holds
///   `F<n>: team <n>` for n = 1..team_count (or the single `F1: play` when team_count == 0), one
///   per row, tinted for `!funnel.watching && funnel.team == n`; column 2 holds `F8: spectate` in
///   the first row (tinted while `funnel.watching`), nothing below. Loadout row i (1..9) is
///   tinted iff `funnel.loadout_confirmed && selected_loadout == i`; disabled as today. Returns
///   the window height as today.
/// \detail Anchored by its top-right corner at (`window_width - k_loadout_panel_margin_px`,
///   `k_loadout_panel_margin_px`), fixed width `k_funnel_dialog_width_px`, title "Loadout",
///   `ImGuiWindowFlags_NoResize`. The selected team/auto/spectate/loadout button is tinted
///   (0.20, 0.55, 0.90). Returns the panel window's height in pixels as ImGui reports it for THIS
///   frame's window (one frame stale, the standard immediate-mode pattern; 0 on the very first
///   frame the window exists) -- the caller passes it to `ui::joinPromptAnchorY`. The caller
///   decides whether to call this at all (main.cpp's `loadout_panel_shown` gate).
/// \pre window_width > 0; selected_loadout, if set, is in 1..9.
float drawFunnelPanel(ui::JoinFunnel const& funnel, GameConfig const& config,
                      std::optional<int> selected_loadout, int window_width,
                      FunnelPanelActions const& actions);

/// \brief What the key walkthrough's buttons do. Each may be empty (the button draws, a click
///   is a no-op) so tools/scene_viewer can submit the window without a live picker.
struct KeyPickerActions {
    std::function<void(bool choose_own)> answer_offer;
    std::function<void(bool set_rest)> answer_offer_rest;
};

/// \brief Submits the tutorial's key-walkthrough window: a centred, auto-sized modal titled
///   "CONTROLS".
/// \detail k_offer draws the question plus two buttons, "Keep the recommended keys" and "Choose
///   my own keys" (-> `actions.answer_offer(false/true)`). k_offer_rest draws "Set the remaining
///   <n> keys too?" plus "Set them" / "Keep the defaults" (-> `actions.answer_offer_rest`).
///   k_essentials and k_rest draw the step's title, its detail line, the key currently bound to
///   it (from `config`, primary else secondary else "(unbound)"), a "<i> / <n>" progress line,
///   "Press a key or mouse button. Escape keeps the current one, Backspace goes back.", and
///   `state.stolen_from`'s note ("taken from <title>") when non-empty. k_idle and k_done draw
///   nothing. Takes input (the two question stages need clicks), unlike the other panels here.
/// \pre window_width > 0 && window_height > 0.
void drawKeyPickerPanel(KeyPickerState const& state, GameConfig const& config, int window_width,
                        int window_height, KeyPickerActions const& actions);

}  // namespace unbound::app
