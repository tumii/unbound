/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#ifndef UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP
#define UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP

#include <SDL3/SDL.h>
#include <imgui.h>

#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/spectator_list.hpp"

// The backend-agnostic ImGui HUD overlays: the hit-confirmation marker and the
// Tab scoreboard (foreground, over every window), the spectators group both
// scoreboards draw, the screen-space spawn-selection ring and drag arrow
// (background, world-anchored marks). No
// camera, no GPU, no render3d -- pure ImGui over view data -- so BOTH the 2D
// and 3D backends draw them without either pulling the other's package.
namespace unbound::render {

/// \brief The hit marker's colour: `k_hitmarker_color` when `blocked` is false; when true, the
///   rgb of `weapon::color(weapon::WeaponType::k_buckler)` at `k_hitmarker_color`'s alpha.
/// \detail The two colours differ. Pure.
[[nodiscard]] ImU32 hitMarkerColor(bool blocked);

/// \brief Draws the hit-confirmation X over the aim point (screen center in mouselook, else the
///   mouse cursor) in `color`.
/// \pre An ImGui frame is open.
void drawHitMarker(float center_x, float center_y, ImU32 color);

/// \brief Which hit-marker stages draw in one frame.
struct HitMarkersShown {
    /// \brief The predicted stage: the thin white X (drawPredictedHitMarker).
    bool predicted = false;
    /// \brief The confirmed stage: drawHitMarker in hitMarkerColor(hit.blocked).
    bool confirmed = false;
};

/// \brief Which stages of `hit` draw at `now_ns` (nowNs()'s clock).
/// \detail `predicted`: `hit.predicted_available` and `now_ns - hit.predicted_at_ns <
///   k_hitmarker_duration_ns`. `confirmed`: `hit.available` and `now_ns - hit.hit_at_ns <
///   k_hitmarker_duration_ns`. Each stage on its own time: either, both or neither. A stage time
///   after `now_ns` counts as shown. An unavailable stage never shows, whatever its time. Pure.
[[nodiscard]] HitMarkersShown hitMarkersShown(HitConfirmation const& hit, std::int64_t now_ns);

/// \brief Draws the predicted-hit X over the aim point: drawHitMarker's arms
///   (k_hitmarker_gap_px to k_hitmarker_gap_px + k_hitmarker_arm_px) in
///   k_hitmarker_predicted_color at k_hitmarker_predicted_thickness_px.
/// \pre An ImGui frame is open.
void drawPredictedHitMarker(float center_x, float center_y);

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

/// \brief Whether the spectators group is open, on every board alike: as setSpectatorGroupOpen
///   last left it in this ImGui context, `start_open` before the first call of either.
/// \detail The first call keeps its `start_open` as the state: a later `start_open` is ignored.
/// \pre An ImGui frame is open and the caller has begun no window.
[[nodiscard]] bool spectatorGroupOpen(bool start_open);

/// \brief Opens or closes the spectators group on every board.
/// \pre As spectatorGroupOpen.
void setSpectatorGroupOpen(bool open);

/// \brief Draws the framed spectators group at the current window's cursor: the label, and under
///   it the names while `open`. Returns whether the label took a left click this frame.
/// \detail Text: ui::spectatorGroupLabel and ui::spectatorGroupLines, the "+N more" cell in the
///   grey of the scoreboard's own. Every text keeps k_scoreboard_spectator_padding_x_px from the
///   frame's sides. Does not change the open state itself.
/// \pre A window is open; list.total > 0; list.names.size() <= list.total.
[[nodiscard]] bool drawSpectatorGroup(SpectatorList const& list, bool open);

/// \brief The spectators group of the Tab scoreboard as this frame wants it.
/// \pre `list` refers to an object that outlives the drawScoreboard call it is passed to, and
///   list.names.size() <= list.total.
struct ScoreboardSpectators {
    /// Who watches; total 0 draws no group.
    SpectatorList const& list;
    /// The board takes mouse input, so a click on the label flips the group.
    bool clickable = false;
    /// The group's first value in a run (spectatorGroupOpen); ignored afterwards.
    bool start_open = false;
};

/// \brief Draws the Tab-held scoreboard: pre-joined `rows` (name + authoritative stats, already
///   sorted by the caller -- see ui::scoreRowBefore), one column per `ui::visibleScoreboardColumns
///   (mode)` (K/D/DMG/TAKEN/TOP/SCORE always; CAP/RET only for `ModeKind::k_ctf`), SCORE always
///   right-most. The player column shows ui::scoreboardPlayerText of each row.
/// \detail The roster/bots join happens upstream (the render loop). One team per standalone block
///   (ui/scoreboard_layout.hpp decides the row grouping/order and derives each block's total)
///   inside a single shared ImGui table, so every block's columns share one set of widths; a
///   teamless board (no row carries a nonzero team_id) draws as one block. Every block is
///   framed in `paletteTeam(palette, block.team_id).effect` (a teamless board's block and a
///   team-0 group in MERC's); on a teamed board each block's header row names it with
///   `teamDisplayName(block.team_id)` in that colour over a wash of it.
///   `window_width` x `window_height` is the logical UI viewport (render/ui_scale.hpp).
///   The window hangs from k_scoreboard_top_fraction of the height and its blocks are
///   ui::fitScoreboardBlocks of the rows that fit above k_scoreboard_bottom_margin_px
///   (ui::scoreboardRowCapacity), so a long board (16v16, departed players) shows each team's top
///   players and a "+N more" row instead of running off the screen.
///   Under the blocks, with `spectators.list.total` above 0, a framed group:
///   ui::spectatorGroupLabel and, while open, ui::spectatorGroupLines, a "+N more" cell in the
///   grey of the blocks' own. Each name draws as it is, up to a NUL, as one line: cleaning
///   untrusted names is not done here, and a line break inside one makes the group taller than the
///   room it reserved. Its height comes off the
///   rows the blocks may take. A left click on the label flips it, only while
///   `spectators.clickable`; without that the window takes no mouse input at all. Open or closed is
///   one state for every board (spectatorGroupOpen), kept for the run; `start_open` is its first
///   value.
/// \pre An ImGui frame is open and the caller has begun no window;
///   spectators.list.names.size() <= spectators.list.total; spectators.list outlives the call.
void drawScoreboard(std::vector<unbound::ScoreRow> const& rows, ScoreboardSpectators spectators,
                    unbound::ModeKind mode, ColorPalette const& palette, int window_width,
                    int window_height);

/// \brief Draws the scoreboard as drawScoreboard does (the same frames and team rows), with the
///   given `columns` after the player column, inside a fixed window at (`x`, `y`) of size `w` x `h`
///   in the logical UI viewport. The player column shows ui::scoreboardPlayerText of each row.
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

/// \brief Whether the match strip has anything to show: a slice-wars front label
///   (`!match.front_label.empty()`) or the shootout next-round rows
///   (`!match.shootout_line_rows.empty()`). Ignores `match.show` and the banner fields.
///   `drawMatchStrip` draws no window when false. Pure.
[[nodiscard]] bool matchStripHasContent(unbound::MatchHudView const& match);

/// \brief Draws the `match_strip` HUD element: an auto-sized window whose top edge is centred on
///   (`centre_x`, `top_y`) holding the slice-wars front label and, in a shootout intermission, the
///   "next round" caption with one row per `match.shootout_line_rows` entry.
/// \detail Draws nothing when `matchStripHasContent(match)` is false. Logical UI px
///   (render/ui_scale.hpp). ImGui; not unit-tested.
void drawMatchStrip(unbound::MatchHudView const& match, float centre_x, float top_y);

/// \brief Draws the `banner` HUD element: `match.banner_text` at `font_px` in `match.banner_color`
///   at `match.banner_alpha`, centred horizontally on `centre_x` with its top at `top_y`, on the
///   foreground draw list.
/// \detail Draws nothing while `match.banner_alpha <= 0` or the text is empty. Logical UI px.
///   ImGui; not unit-tested.
void drawMatchBanner(unbound::MatchHudView const& match, float centre_x, float top_y,
                     float font_px);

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
