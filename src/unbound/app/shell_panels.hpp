/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <imgui.h>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/hud_element_style.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/tutorial/shell_state.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/poll_panel.hpp"
#include "src/unbound/ui/role_counts.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/player_role.hpp"

// The shell's own ImGui windows that are neither a HUD layout element nor a menu module of
// their own: the modal dim backdrop, the connecting box and the spawn screen's funnel column,
// here so tools/scene_viewer submits the same windows the game does. Every function here submits
// ImGui windows and must be called between the renderer's beginFrame and drawFrame, on the render
// thread, with an ImGui frame open.
namespace unbound::app {

/// \brief Submits the full-viewport, input-transparent black backdrop at alpha 120/255 the
///   modal menus (settings, loadout screen) sit on.
/// \detail One window named `##modal_dim`; call at most once per frame (a second call draws a
///   darker backdrop). Reads `ImGui::GetIO().DisplaySize` for its size.
void drawModalDim();

/// \brief The voice menu's font size, logical px.
inline constexpr float k_voice_menu_font_px = 10.0f;

/// \brief Draws the open voice menu as one input-transparent ImGui window over `rect` (logical
///   UI px) at k_voice_menu_font_px: the window's background is style.fill when set, else the HUD
///   panel plate (k_hud_panel_bg_alpha); with style.border_px > 0 it has a style.border_px
///   outline in style.border, else the default window border. Keys draw in style.key, cells in
///   style.cell, empty positions in style.empty_cell. Then the title
///   row; three grid rows of five cells, each two text lines tall, the cell at index r * 5 + c
///   holding the view row whose ui::voiceGridIndex(letter) is that index ("[key] label" wrapped
///   where ImFont::CalcWordWrapPosition breaks it at the cell width over at most two lines, the
///   rest dropped and marked, an over-wide word clipped at the cell edge; no row: an empty cell);
///   then, only when the view has a 'Y', 'N' or '0' row (any row whose letter has no grid index),
///   one line with those rows in view order, each "[key] label", 12 px apart, clipped at the rect's
///   right padding. Nothing is drawn outside rect, and a row that would reach below rect's bottom
///   padding is not drawn.
/// \detail A text line is font + 3 px tall and the rows follow each other without a gap from
///   rect's top padding, so the title, the grid and the extra row need 2 * padding + 8 lines
///   (120 px at the default 8 px padding). A cell's text box is floor((W - 4 * 3) / 5) px wide,
///   W the width between the window paddings, and the boxes are 3 px apart from the left
///   padding, all on whole logical px: 76 px cells in the default 408 px element. A cell's text
///   wraps over at most two lines where ImGui's word wrap (ImFont::CalcWordWrapPosition) breaks
///   the "[key] label" text, never inside "[key]": "[key]" is never broken, also when the key name
///   holds a space ("[Mouse 4]"), and is drawn in style.key, the label in the ImGui text colour.
///   When text is dropped after a cell's second line, that line ends with a truncation mark: U+2026
///   when the UI font has the glyph, else "..."; when the line and the mark together are wider
///   than the cell, the line is cut back to its last whole space-bounded word, or the last
///   hyphen-ended part of a word with its hyphen kept, that fits with the mark ("the best you"
///   draws "the best...", "the flag-grab" draws "the flag-..."), and by whole characters only
///   when no such break fits, so the mark stays inside the cell. Trailing spaces before the
///   mark are removed. The first line carries no mark. A cell with a row has a style.cell
///   backdrop, an empty cell a style.empty_cell one, so all fifteen positions show on every page;
///   the backdrops are snapped to device pixels (ImGuiIO::DisplayFramebufferScale), so the gaps
///   between them are the same number of device pixels across a row (max(1, floor(2 * scale))) and
///   between the grid rows (max(1, floor(scale))); an empty view (no title, no rows) draws the box
///   with fifteen empty cells. Called by main.cpp after the chat overlay when
///   FrameLabels::voice_menu is set and voiceMenuElement(active layout) is enabled, with
///   resolveHudRect of that element; by the scene viewer the same way.
void drawVoiceMenu(ui::VoiceMenuView const& view, render::HudRect rect,
                   render::VoiceBoxStyle const& style);

/// \brief Draws the poll panel as one input-transparent ImGui window over `rect` (logical UI
///   px) at the HUD caption font (render::k_hud_row_caption_font_px). Background and outline as
///   drawVoiceMenu's from `style`; the panel's own colours are unchanged. It draws
///   the title row with `own` right-aligned, then the question wrapped at spaces to the
///   width over as many rows as it needs (a question that fits draws on one row; a single word
///   wider than the row is clipped at its right edge), then for a vote the bar
///   (render::k_hud_row_bar_h_px tall), counts and time on one row (time right-aligned), for a
///   map switch the time right-aligned on its own row; for ready one row per bar with its label
///   left of the bar; last the hint. Rows below rect's bottom are not drawn; the rows after a
///   wrapped question move down by its extra rows.
/// \detail A bar has one cell per head: `left` cells from the left in k_banner_good_color,
///   `right` from the right in k_banner_bad_color, the rest the weapon rows' grey track; 1 px
///   dividers between cells only when a cell is at least 4 px wide; the marker a 2 px white line
///   after `marker` cells, over the bar's height plus 2 px each side. Called by main.cpp when
///   FrameLabels::poll_panel is set and voiceMenuElement(active layout) is enabled, with
///   resolveHudRect of that element; by the scene viewer the same way.
void drawPollPanel(ui::PollPanelView const& view, render::HudRect rect,
                   render::VoiceBoxStyle const& style);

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

/// \brief Width of the map-load box's progress bar, logical px (engineering: wider than the
///   widest step line in the UI font).
inline constexpr float k_map_load_bar_width = 320.0f;

/// \brief The map-load box: a centred, auto-sized, input-transparent window, placed and styled as
///   drawConnectingBox, with `title`, a progress bar k_map_load_bar_width logical px wide filled
///   to `fraction` (clamped to [0, 1] by ImGui), then each of `lines`. Takes the logical UI size.
/// \pre An ImGui frame is open; window_width > 0 && window_height > 0.
void drawMapLoadBox(std::string const& title, std::vector<std::string> const& lines, float fraction,
                    int window_width, int window_height);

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
    /// Index = PlayerRole value: the count each named role button shows during the role step
    /// (ui::roleCountFor); the k_flex entry is not drawn. Default (0 of 0) outside the role step.
    std::array<ui::RoleCount, k_player_role_count> role_counts{};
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
    std::function<void(PlayerRole role)> request_role;  ///< a role button of the role step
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
///   spectate at full width, no AUTO; FORFEIT while ui::isLocalDuelist). While panels.role_step
///   the active team panel shows the role buttons instead: CAPPER and OFFENSE, then DEFENSE and
///   ON FLAG, at half width and the team button height, then AUTO/FLEX at full width and the AUTO
///   button height (playerRoleLabel), none glowing; a click calls request_role. Each of the four
///   named role buttons shows its label over ui::roleCountText(role_counts[role]), both lines
///   centred and in the colour of ui::roleCountTone: red and faux-bold for k_empty, yellow for
///   k_crowded, the text colour for k_normal; AUTO/FLEX shows no count. The active loadout
///   panel shows nine rows (key cap with the row number, button with the loadout's name, suit
///   letter, ui::suitCountText readout), by ui::loadoutRowColumns, a row disabled while its suit is
///   closed or no team is picked, then EDIT LOADOUTS, disabled while
///   `!edit_loadouts_enabled`. The active spawn panel shows `spawn_text`. The chosen team (while
///   not watching), AUTO while pending, SPECTATE while watching and the confirmed loadout's row
///   glow: dark text on a bright fill, a team in its effect colour. The nag border shows on
///   `nag_panel` while `!nag_blink_on`, at full alpha. While `panels.scoreboard_over_lower` the
///   loadout and spawn panels are not submitted: the caller draws the compact scoreboard in
///   `layout.scoreboard` after this call. ImGui; not unit-tested.
void drawFunnelColumn(FunnelColumnView const& view, FunnelColumnActions const& actions);

/// \brief The name dialog's edit state, owned by main.cpp for the dialog's lifetime.
/// \detail `name` is the edit buffer (k_tutorial_name_max_bytes + 1 bytes, NUL-terminated);
///   colours are 0..1 floats for ImGui::ColorEdit3, seeded once from the running config;
///   `gender` is the radio pick, seeded once from the running config.
struct NameDialogState {
    std::array<char, ui::k_tutorial_name_max_bytes + 1> name{};
    std::array<float, 3> suit_rgb{};
    std::array<float, 3> effect_rgb{};
    Gender gender = Gender::k_male;
};

/// \brief Submits the centred, auto-sized "WELCOME" dialog: the line "What should we call you?",
///   a name field capped at k_tutorial_name_max_bytes, "Male" and "Female" radio buttons with
///   the label "Gender", "Suit colour" and "Effect colour" pickers and a "Start" button enabled
///   iff ui::tutorialNameFromInput(name) has a value.
/// \detail Returns the result on the frame Start is clicked or Enter is pressed while the name
///   is valid, else nullopt: the raw typed name (TutorialShell sanitizes it) and the colours
///   rounded to 0..255 and `state->gender`. `state` holds the edit buffer, colours and gender
///   between frames. The caller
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
