#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "src/unbound/app/key_picker.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/tutorial/shell_state.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/loadout.hpp"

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

/// \brief Draws the open voice menu as one ImGui window over `rect` (logical UI px): the HUD
///   panel background (k_hud_panel_bg_alpha), the title row, then one row "[<letter>] <label>"
///   per entry; rows below rect's bottom are not drawn. Takes no input. Called by main.cpp after
///   the chat overlay when FrameLabels::voice_menu is set and voiceMenuElement(active layout) is
///   enabled, with resolveHudRect of that element; by the scene viewer the same way.
void drawVoiceMenu(ui::VoiceMenuView const& view, render::HudRect rect);

/// \brief Submits the centred auto-sized connecting box: `connectBoxTitle(progress, host, port)`,
///   then `connectHintLines(progress, port)` (one line per entry). Drawn while
///   `AppMode::k_connecting` or whenever `progress.refusal != ConnectRefusal::k_none`.
/// \pre window_width > 0 && window_height > 0.
/// \todo ISSUE 26-09-21-03 Connecting box: checklist reads as a claim, width jump, no dim
void drawConnectingBox(std::string const& host, std::uint16_t port, int window_width,
                       int window_height, ConnectProgress const& progress);

/// \brief What the funnel panel's buttons do. Each may be empty (`std::function` unset) --
///   the button then draws but a click is a no-op (tools/scene_viewer).
struct FunnelPanelActions {
    std::function<void(std::uint8_t team)> request_team;
    std::function<void()> request_auto_team;
    std::function<void()> request_spectate;
    std::function<void(int index, Loadout const&)> choose_loadout;  ///< index 1..9
    std::function<void()> open_settings;  ///< the panel's "Settings" button
    /// False in a tutorial: the team heading, the Auto, team and spectate buttons are not drawn.
    bool team_choice = true;
};

/// \brief Submits the map-select "Loadout" panel: heading, the team block, a separator, the
///   nine saved loadouts, a separator and a full-width "Settings" button
///   (`actions.open_settings`: the settings menu stays reachable
///   while Escape only nags on the spawn screen).
/// \detail Team block: when `funnel.team_count > 0` first one wide `Auto (F5)` button (248 px,
///   tinted while `funnel.auto_pending`); then a two-column table (120 px each): column 1 holds
///   `F<n>: team <n>` for n = 1..team_count (or the single `F1: play` when team_count == 0), one
///   per row, tinted for `!funnel.watching && funnel.team == n`; column 2 holds `F8: spectate` in
///   the first row (tinted while `funnel.watching`), nothing below. Loadout row i (1..9) is
///   tinted iff `funnel.loadout_confirmed && selected_loadout == i`; disabled as today. Returns
///   the window height as today. With `actions.team_choice` false the whole team block (its
///   heading with the F-key hints, Auto, the team buttons and spectate) is skipped.
/// \detail Anchored by its top-right corner at (`window_width - k_loadout_panel_margin_px`,
///   `k_loadout_panel_margin_px`), fixed width `k_funnel_dialog_width_px`, title "Loadout",
///   `ImGuiWindowFlags_NoResize`. The selected team/auto/spectate/loadout button is tinted
///   (0.20, 0.55, 0.90). Returns the panel window's height in pixels as ImGui reports it for THIS
///   frame's window (one frame stale, the standard immediate-mode pattern; 0 on the very first
///   frame the window exists) -- the caller passes it to `ui::joinPromptAnchorY`. The caller
///   decides whether to call this at all (main.cpp's `loadout_panel_shown` gate).
///   The spectate button reads `k_spectate_key_hint + ": " + ui::spectateActionWord(match)`
///   ("F8: forfeit" for a current duelist). While the funnel has no body and
///   ui::teamOutOfLives(match, the funnel's team, 0 when none is picked), one line "No lives
///   left: watching until the match ends" stands above the loadout heading. `suit_open` (index =
///   SuitType value) is whether the funnel's team may field each suit (the caller computes it
///   with ui::suitAllowedForTeam over ui::bodiesInSuit of the other bodies): a loadout whose suit
///   is closed is disabled and its label ends in " full".
/// \pre window_width > 0; selected_loadout, if set, is in 1..9.
float drawFunnelPanel(ui::JoinFunnel const& funnel, MatchViewState const& match,
                      GameConfig const& config, std::optional<int> selected_loadout,
                      std::array<bool, 3> const& suit_open, int window_width,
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

/// \brief The name dialog's edit state, owned by main.cpp for the dialog's lifetime.
/// \detail `name` is the edit buffer (k_tutorial_name_max_bytes + 1 bytes, NUL-terminated);
///   colours are 0..1 floats for ImGui::ColorEdit3, seeded once from the running config.
struct NameDialogState {
    std::array<char, ui::k_tutorial_name_max_bytes + 1> name{};
    std::array<float, 3> suit_rgb{};
    std::array<float, 3> effect_rgb{};
};

/// \brief Submits the centred, auto-sized "WELCOME" dialog: the line "What should we call you?",
///   a name field capped at k_tutorial_name_max_bytes, "Suit colour" and "Effect colour" pickers
///   and a "Start" button enabled iff ui::tutorialNameFromInput(name) has a value.
/// \detail Returns the result on the frame Start is clicked or Enter is pressed while the name
///   is valid, else nullopt: the raw typed name (TutorialShell sanitizes it) and the colours
///   rounded to 0..255. `state` holds the edit buffer and colours between frames. The caller
///   draws drawModalDim() first.
/// \pre state != nullptr; window_width > 0 && window_height > 0.
std::optional<tutorial::NameDialogResult> drawTutorialNameDialog(NameDialogState* state,
                                                                 int window_width,
                                                                 int window_height);

/// \brief Submits the centred, auto-sized popup: `popup.title`, the body wrapped at 520 px and
///   a "Got it" button below it (disabled while `dismissible` is false).
/// \detail Returns true on the frame "Got it" is clicked or Enter is pressed while
///   `dismissible` (the caller forwards it as ShellEvents::popup_dismissed), else false. The
///   caller draws drawModalDim() first.
/// \pre window_width > 0 && window_height > 0.
bool drawTutorialPopup(ui::TutorialPopup const& popup, bool dismissible, int window_width,
                       int window_height);

}  // namespace unbound::app
