#ifndef UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP
#define UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP

#include <SDL3/SDL.h>

#include <functional>
#include <span>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/join_prompt.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/game/game_mode.hpp"

// The backend-agnostic ImGui HUD overlays: the hit-confirmation marker and the
// Tab scoreboard (foreground, over every window), the screen-space
// spawn-selection ring and drag arrow (background, world-anchored marks). No
// camera, no GPU, no render3d -- pure ImGui over view data -- so BOTH the 2D
// and 3D backends draw them without either pulling the other's package.
namespace unbound::render {

/// \brief Draws the hit-confirmation X over the aim point (screen center in mouselook, else the
///   mouse cursor).
void drawHitMarker(float center_x, float center_y);

/// \brief Draws the spawn-selection marker on the ImGui background list: a filled disc in `fill`
/// (primary color) outlined by a
///   screen-space-min-width ring in `ring` (secondary color), `name` above it.
/// \detail `cx`/`cy` are the marker center in pixels, `projected_radius_px` its world radius
///   already projected by the caller; `heading_dx`/`heading_dy` a screen-space facing (a ~zero
///   vector draws no arrow).
void drawSpawnMarkerScreen(float cx, float cy, float projected_radius_px, SDL_Color fill,
                           SDL_Color ring, char const* name, float heading_dx, float heading_dy);

/// \brief Draws the live spawn pick's heading arrow on the ImGui background list:
///   `ui::spawnDragArrow(origin, cursor, marker_radius_px)` as a shaft `max(2, 0.25 *
///   marker_radius_px)` px wide and a filled head triangle, both in `k_map_dir_line_color`. Nothing
///   when the cursor is within the marker radius.
/// \pre An ImGui frame is open.
void drawSpawnDragArrow(float origin_x, float origin_y, float cursor_x, float cursor_y,
                        float marker_radius_px);

/// \brief Draws the Tab-held scoreboard: pre-joined `rows` (name + authoritative stats, already
///   sorted by the caller -- see ui::scoreRowBefore), one column per `ui::visibleScoreboardColumns
///   (mode)` (K/D/DMG/TAKEN/TOP/SCORE always; CAP/RET only for `ModeKind::k_ctf`), SCORE always
///   right-most.
/// \detail The roster/bots join happens upstream (the render loop). One team per standalone block
///   (ui/scoreboard_layout.hpp decides the row grouping/order and derives each block's total)
///   inside a single shared ImGui table, so every block's columns share one set of widths; a
///   teamless board (no row carries a nonzero team_id) draws as one block. Every block is
///   framed in `paletteTeam(palette, block.team_id).effect` (a teamless board's block and a
///   team-0 group in MERC's); on a teamed board each block's header row names it with
///   `teamDisplayName(block.team_id)` in that colour over a wash of it.
///   `window_width` x `window_height` is the logical UI viewport (render/ui_scale.hpp).
void drawScoreboard(std::vector<unbound::ScoreRow> const& rows, unbound::ModeKind mode,
                    ColorPalette const& palette, int window_width, int window_height);

/// \brief Draws the scoreboard as drawScoreboard does (the same frames and team rows), with the
///   given `columns` after the player column, inside a fixed window at (`x`, `y`) of size `w` x `h`
///   in the logical UI viewport.
/// \pre An ImGui frame is open; w > 0 && h > 0; `columns` is a subset of
///   ui::visibleScoreboardColumns of the board's mode, in that order.
/// \detail The window takes no input and never scrolls. The blocks are
///   ui::fitScoreboardBlocks of the rows that fit the window (ui::scoreboardRowCapacity), so team
///   names, headers and totals stay whole and no row is sliced, as long as `h` holds every
///   block's fixed rows (below that the last rows clip). The table stretches to `w`: stat columns
///   take the width of their widest text this frame, full header words while the name column
///   keeps a readable width, and the player column the rest; cells keep a padding from the frames
///   and stat headers and numbers sit against their columns' right edges. Empty `rows` draws the
///   empty window. ImGui; not unit-tested.
void drawScoreboardIn(std::vector<unbound::ScoreRow> const& rows,
                      std::span<ui::ScoreboardColumn const> columns, ColorPalette const& palette,
                      float x, float y, float w, float h);

/// \brief Whether the top-centre match strip has anything to show: a slice-wars front label
///   (`!match.front_label.empty()`) or the spectator line (`match.spectating`). Ignores
///   `match.show` and the banner fields. `drawMatchHud` draws no strip window when false. Pure.
[[nodiscard]] bool matchStripHasContent(unbound::MatchHudView const& match);

/// \brief Draws the always-on match HUD: the slice-wars front label at the top centre (below the
///   `score` HUD element, which draws the team scores and phase clock), a spectator's queue
///   strip under it, and the transient round banner lower on screen.
/// \detail A `match.show`-false view draws nothing. The top-centre strip's window is drawn only
///   when `matchStripHasContent(match)`; the banner draws regardless.
///   `window_width` x `window_height` is the logical UI viewport (render/ui_scale.hpp).
void drawMatchHud(unbound::MatchHudView const& match, int window_width, int window_height);

/// \brief The confirm button the spawn-step prompt hosts.
struct SpawnConfirmSpec {
    bool show = false;
    bool enabled = false;
    char const* label = "Spawn Here";
    std::function<void()> on_click;  ///< may be empty (tools/scene_viewer): a click is a no-op
};

/// \brief Draws the join prompt in the top-right dialog column: right edge `window_width -
///   k_loadout_panel_margin_px`, top `column_anchor_top_y`, width k_funnel_dialog_width_px, and,
///   when `confirm.show` and the prompt is not the team or loadout step (`prompt.show && (step == 1
///   || step == 2)`, which never host a button), a full-width button labelled `confirm.label` under
///   the text, disabled unless `confirm.enabled`, calling `confirm.on_click`.
///   `window_width`/`window_height` are the logical UI viewport.
/// \detail Draws nothing when `!prompt.show && !confirm.show`; with `!prompt.show && confirm.show`
///   the column window holds only the button (the alive re-pick, whose funnel is complete). The
///   window accepts input only when the button shows. Title/keys/action/aside text as today.
/// \pre window_width > 0 && window_height > 0.
void drawJoinPrompt(ui::JoinPrompt const& prompt, int window_width, int window_height,
                    float column_anchor_top_y, SpawnConfirmSpec const& confirm);

/// \brief Draws the tutorial checklist panel: title, one row per task in `view.tasks` (`[x]`
///   green #5AD25A for done, `[>]` white for active), the prompt (wrapped) and the hint. No key
///   caps (the `keymap` HUD element is the key overlay).
/// \pre `window_width > 0`.
/// \detail Fixed at the right edge: width 360 px, x = window_width - 424 (clear of the default
///   speed bar at the right edge), y = 212, background #000000A0, title 20 px, rows 16 px on a
///   22 px pitch, prompt 16 px wrapped, 12 px padding. `{placeholder}`s in task rows, message and
///   hint are substituted here (ui::substituteKeyNames against `names`). `view.active == false`
///   draws nothing. NoInputs foreground window. `window_width` x `window_height` is the logical UI
///   viewport (render/ui_scale.hpp).
void drawTutorialPanel(ui::TutorialView const& view, ui::TutorialKeyNames const& names,
                       int window_width, int window_height);

}  // namespace unbound::render

#endif  // UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP
