#pragma once

#include <imgui.h>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/tutorial/shell_state.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/world/color_palette.hpp"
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

/// \brief The kill-cam label and countdown's font size, as a multiple of the HUD font.
inline constexpr float k_killcam_label_font_scale = 1.5f;

/// \brief Draws `text` at `font_scale` times the HUD font, centred on (`centre_x`, `centre_y`) on
///   the foreground draw list.
/// \pre An ImGui frame is open.
void drawCentredText(std::string const& text, float font_scale, float centre_x, float centre_y,
                     ImU32 color);

/// \brief The kill-cam label (`killCamLabel`), horizontally centred on the main viewport,
///   18% of its height from the top.
/// \pre An ImGui frame is open.
void drawKillCamLabel(std::string const& label);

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

/// \brief What the spawn screen's column shows this frame.
struct FunnelColumnView {
    ui::FunnelPanels panels;
    ui::FunnelColumnLayout layout;
    ui::JoinFunnel funnel;
    MatchViewState const* match = nullptr;       ///< never null
    GameConfig const* config = nullptr;          ///< never null; loadout rows and names
    ColorPalette const* palette = nullptr;       ///< never null; team glow colours
    std::optional<int> selected_loadout;         ///< 1..9, the row pending_loadout came from
    std::array<bool, 3> suit_open{};             ///< index = SuitType: the team may field it
    std::array<ui::SuitCount, 3> suit_counts{};  ///< index = SuitType
    char const* spawn_text = "";                 ///< ui::spawnPanelText
    std::optional<ui::FunnelPanelId> nag_panel;  ///< the owed panel during an exit nag
    bool nag_blink_on = true;                    ///< ui::spawnZoneBlinkOn of the nag's age
    std::string edit_key;                        ///< the loadout editor key's label
    bool edit_loadouts_enabled = true;
};

/// \brief What the column's controls do. Each may be empty: the control draws, a click is a no-op.
struct FunnelColumnActions {
    std::function<void(std::uint8_t team)> request_team;
    std::function<void()> request_auto_team;
    std::function<void()> request_spectate;
    std::function<void(int index, Loadout const&)> choose_loadout;  ///< index 1..9
    std::function<void()> open_team_panel;      ///< a click on the done SELECT TEAM panel
    std::function<void()> open_loadout_editor;  ///< EDIT LOADOUTS
    std::function<void()> open_settings;        ///< Settings
    /// Called once per draw: the team whose button the mouse is over, nullopt when none.
    std::function<void(std::optional<std::uint8_t>)> hovered_team;
};

/// \brief Submits the spawn screen's right column: the team, loadout and spawn panels in their
///   `view.layout` rects at ui::panelAlpha of their state, and the Settings button at full alpha.
/// \pre An ImGui frame is open; the view's pointers are non-null.
/// \detail A k_locked panel shows its title centred at 2x and takes no input; the k_done team
///   panel shows its title and is one click target (`open_team_panel`). The active team panel
///   shows a full-width button per team, labelled with the team's name and F key (teamless: one
///   MERC button for team 0), then AUTO and SPECTATE/FORFEIT at half width each (teamless:
///   spectate at full width, no AUTO; FORFEIT while ui::isLocalDuelist). The active loadout panel
///   shows nine rows (button, suit letter, ui::suitCountText readout), a row disabled while its
///   suit is closed or no team is picked, then EDIT LOADOUTS, disabled while
///   `!edit_loadouts_enabled`. The active spawn panel shows `spawn_text`. The chosen team (while
///   not watching), AUTO while pending, SPECTATE while watching and the confirmed loadout's row
///   glow: dark text on a bright fill, a team in its effect colour. The nag border shows on
///   `nag_panel` while `!nag_blink_on`, at full alpha. While `panels.scoreboard_over_lower` the
///   loadout and spawn panels are not submitted: the caller draws the compact scoreboard in
///   `layout.scoreboard` after this call. ImGui; not unit-tested.
void drawFunnelColumn(FunnelColumnView const& view, FunnelColumnActions const& actions);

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

/// \brief What the player answered on a tutorial popup this frame.
enum class TutorialPopupChoice { k_none, k_dismiss, k_quit };

/// \brief Submits the centred, auto-sized popup: `popup.title`, the body wrapped at 520 px, then
///   "Got it" -- or, when ui::tutorialPopupOffersQuit(popup.kind), "Roam on" and "Quit" on one
///   row; every button disabled while `dismissible` is false.
/// \detail k_dismiss on the frame "Got it" or "Roam on" is clicked, or Enter is pressed while
///   `dismissible`; k_quit on the frame "Quit" is clicked while `dismissible`; else k_none. The
///   caller draws drawModalDim() first. ImGui; not unit-tested.
/// \pre window_width > 0 && window_height > 0.
TutorialPopupChoice drawTutorialPopup(ui::TutorialPopup const& popup, bool dismissible,
                                      int window_width, int window_height);

}  // namespace unbound::app
