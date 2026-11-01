#include "src/unbound/render/hud_common.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>

#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/ui/spawn_marker.hpp"
#include "src/unbound/world/team_palette.hpp"

namespace unbound::render {

void drawHitMarker(float center_x, float center_y) {
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    float const inner = k_hitmarker_gap_px;
    float const outer = k_hitmarker_gap_px + k_hitmarker_arm_px;
    draw_list->AddLine(ImVec2(center_x - outer, center_y - outer),
                       ImVec2(center_x - inner, center_y - inner), k_hitmarker_color,
                       k_hitmarker_thickness_px);
    draw_list->AddLine(ImVec2(center_x + inner, center_y + inner),
                       ImVec2(center_x + outer, center_y + outer), k_hitmarker_color,
                       k_hitmarker_thickness_px);
    draw_list->AddLine(ImVec2(center_x - outer, center_y + outer),
                       ImVec2(center_x - inner, center_y + inner), k_hitmarker_color,
                       k_hitmarker_thickness_px);
    draw_list->AddLine(ImVec2(center_x + inner, center_y - inner),
                       ImVec2(center_x + outer, center_y - outer), k_hitmarker_color,
                       k_hitmarker_thickness_px);
}

void drawSpawnMarkerScreen(float cx, float cy, float projected_radius_px, SDL_Color fill,
                           SDL_Color ring, char const* name, float heading_dx, float heading_dy) {
    ui::SpawnMarkerRing const geom = ui::spawnMarkerRing(
        projected_radius_px, k_spawn_marker_min_radius_px, k_spawn_marker_min_thickness_px,
        k_spawn_marker_ring_thickness_fraction);
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    ImU32 const fill_col = IM_COL32(fill.r, fill.g, fill.b, k_spawn_marker_fill_alpha);
    ImU32 const ring_col = IM_COL32(ring.r, ring.g, ring.b, 255);
    ImVec2 const center(cx, cy);
    draw_list->AddCircleFilled(center, geom.radius_px, fill_col, 0);
    draw_list->AddCircle(center, geom.radius_px, ring_col, 0, geom.thickness_px);

    // Heading indicator: a ring-edge arrow along the spawn facing. `heading_*`
    // is a screen-space direction (each view supplies it in its own projection);
    // a ~zero vector means "no heading known", so nothing is drawn.
    double const hlen = std::sqrt(static_cast<double>(heading_dx) * heading_dx +
                                  static_cast<double>(heading_dy) * heading_dy);
    if (hlen > 1e-3) {
        constexpr float k_heading_len_px = 14.0f;  // reach beyond the ring
        constexpr float k_heading_head_px = 5.0f;  // arrowhead half-size
        float const ux = static_cast<float>(heading_dx / hlen);
        float const uy = static_cast<float>(heading_dy / hlen);
        ImVec2 const base(cx + ux * geom.radius_px, cy + uy * geom.radius_px);
        ImVec2 const tip(cx + ux * (geom.radius_px + k_heading_len_px),
                         cy + uy * (geom.radius_px + k_heading_len_px));
        draw_list->AddLine(base, tip, ring_col, geom.thickness_px);
        ImVec2 const px(-uy, ux);  // screen-space perpendicular
        ImVec2 const wing(tip.x - ux * k_heading_head_px, tip.y - uy * k_heading_head_px);
        draw_list->AddTriangleFilled(
            tip, ImVec2(wing.x + px.x * k_heading_head_px, wing.y + px.y * k_heading_head_px),
            ImVec2(wing.x - px.x * k_heading_head_px, wing.y - px.y * k_heading_head_px), ring_col);
    }

    if (name != nullptr && name[0] != '\0') {
        ImVec2 const text_size = ImGui::CalcTextSize(name);
        ImVec2 const text_pos(cx - text_size.x * 0.5f,
                              cy - geom.radius_px - geom.thickness_px - text_size.y - 2.0f);
        draw_list->AddRectFilled(
            ImVec2(text_pos.x - 3.0f, text_pos.y - 1.0f),
            ImVec2(text_pos.x + text_size.x + 3.0f, text_pos.y + text_size.y + 1.0f),
            k_spawn_marker_label_bg, 3.0f);
        draw_list->AddText(text_pos, k_spawn_marker_label_fg, name);
    }
}

void drawSpawnDragArrow(float origin_x, float origin_y, float cursor_x, float cursor_y,
                        float marker_radius_px) {
    constexpr float k_min_shaft_width_px = 2.0f;
    constexpr float k_shaft_width_fraction = 0.25f;
    ui::SpawnDragArrow const arrow =
        ui::spawnDragArrow(origin_x, origin_y, cursor_x, cursor_y, marker_radius_px);
    if (!arrow.show) return;
    SDL_FColor const color = k_map_dir_line_color;
    ImU32 const im_color =
        IM_COL32(static_cast<int>(color.r * 255.0f), static_cast<int>(color.g * 255.0f),
                 static_cast<int>(color.b * 255.0f), static_cast<int>(color.a * 255.0f));
    float const shaft_width =
        std::max(k_min_shaft_width_px, k_shaft_width_fraction * marker_radius_px);
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    draw_list->AddLine(ImVec2(arrow.shaft_from_x, arrow.shaft_from_y),
                       ImVec2(arrow.shaft_to_x, arrow.shaft_to_y), im_color, shaft_width);
    draw_list->AddTriangleFilled(ImVec2(arrow.tip_x, arrow.tip_y),
                                 ImVec2(arrow.left_x, arrow.left_y),
                                 ImVec2(arrow.right_x, arrow.right_y), im_color);
}

namespace {

// SDL_FColor (0..1 float) -> ImGui's packed ImU32, the one conversion every
// ImGui-side consumer of render/visuals.hpp's palette repeats locally.
ImU32 imColorFromFColor(SDL_FColor c, int alpha = 255) {
    return IM_COL32(static_cast<int>(c.r * 255.0f), static_cast<int>(c.g * 255.0f),
                    static_cast<int>(c.b * 255.0f), alpha);
}

// A block's row-span rectangle, captured while walking the shared table so
// the frame can be drawn once EndTable() has closed the table's own
// per-column clip rects (a rect added mid-table would be clipped to
// whichever column was last active).
struct ScoreboardBlockFrame {
    ImVec2 min;
    ImVec2 max;
    ImU32 color;
};

// The header label for one scoreboard column, in the exact word the column uses.
char const* scoreboardColumnLabel(ui::ScoreboardColumnId id) {
    switch (id) {
        case ui::ScoreboardColumnId::k_kills:
            return "K";
        case ui::ScoreboardColumnId::k_deaths:
            return "D";
        case ui::ScoreboardColumnId::k_damage_dealt:
            return "DMG";
        case ui::ScoreboardColumnId::k_damage_taken:
            return "TAKEN";
        case ui::ScoreboardColumnId::k_top_speed:
            return "TOP";
        case ui::ScoreboardColumnId::k_captures:
            return "CAP";
        case ui::ScoreboardColumnId::k_returns:
            return "RET";
        case ui::ScoreboardColumnId::k_score:
            return "SCORE";
    }
    return "";
}

/// \brief The compact board's header word for `id`: the full word where a column has a short
///   label, else that label.
char const* scoreboardWideColumnLabel(ui::ScoreboardColumnId id) {
    switch (id) {
        case ui::ScoreboardColumnId::k_kills:
            return "KILLS";
        case ui::ScoreboardColumnId::k_deaths:
            return "DEATHS";
        default:
            return scoreboardColumnLabel(id);
    }
}

/// \brief The name column's header word.
constexpr char const* k_scoreboard_player_label = "player";
/// \brief The width the compact board's name column keeps before headers fall back to short
///   labels, px.
constexpr float k_compact_name_min_px = 120.0f;

// A departed row's text color: clearly below the HUD's 165 inactive-caption grey, still readable on
// the scoreboard's dark panel; below the team colours, so a departed row never reads as a live
// one even inside a team block. No strike-through, no suffix -- the color alone marks it.
constexpr ImU32 k_scoreboard_absent_text_color = IM_COL32(120, 120, 120, 255);

/// \brief Draws `text` in the current table cell, against the cell's right edge when
///   `right_aligned`, else at its left.
void drawScoreboardCellText(char const* text, bool right_aligned) {
    if (right_aligned) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x -
                             ImGui::CalcTextSize(text).x);
    }
    ImGui::TextUnformatted(text);
}

// One column's cell text for `value` -- top speed reads as m/s to one decimal, every other
// column (including SCORE) as a plain integer.
std::array<char, 32> scoreboardStatText(ui::ScoreboardColumnId id, std::int64_t value) {
    std::array<char, 32> text{};
    if (id == ui::ScoreboardColumnId::k_top_speed) {
        std::snprintf(text.data(), text.size(), "%.1f", static_cast<double>(value) / 1000.0);
    } else {
        std::snprintf(text.data(), text.size(), "%lld", static_cast<long long>(value));
    }
    return text;
}

/// \brief Draws one stat cell of `value`.
void drawScoreboardStatCell(ui::ScoreboardColumnId id, std::int64_t value, bool right_aligned) {
    drawScoreboardCellText(scoreboardStatText(id, value).data(), right_aligned);
}

/// \brief The compact board's column text extents: per column of `columns`, the widest of its
///   header word and every cell of `blocks` (totals included), in this frame's font.
/// \detail Pre-measured because right-aligned cells end at the column edge, so ImGui's auto width
///   would never grow past the current width.
std::vector<float> scoreboardCompactWidths(std::vector<unbound::ScoreRow> const& rows,
                                           std::vector<ui::ScoreboardBlock> const& blocks,
                                           std::span<ui::ScoreboardColumn const> columns,
                                           bool wide_labels) {
    std::vector<float> widths;
    widths.reserve(columns.size());
    for (ui::ScoreboardColumn const& column : columns) {
        char const* const label =
            wide_labels ? scoreboardWideColumnLabel(column.id) : scoreboardColumnLabel(column.id);
        float width = ImGui::CalcTextSize(label).x;
        for (ui::ScoreboardBlock const& block : blocks) {
            for (ui::ScoreboardRow const& row : block.rows) {
                if (row.kind != ui::ScoreboardRowKind::k_player &&
                    row.kind != ui::ScoreboardRowKind::k_total) {
                    continue;
                }
                std::int64_t const value = row.kind == ui::ScoreboardRowKind::k_player
                                               ? rows[row.player_index].*column.field
                                               : row.totals.*column.total_field;
                width = std::max(
                    width, ImGui::CalcTextSize(scoreboardStatText(column.id, value).data()).x);
            }
        }
        widths.push_back(width);
    }
    return widths;
}

/// \brief Whether `widths` leave the name column k_compact_name_min_px in a table of `table_w`.
bool scoreboardCompactWidthsFit(std::vector<float> const& widths, float table_w) {
    float const cell_padding_w = 2.0f * ImGui::GetStyle().CellPadding.x;
    float used = k_compact_name_min_px + cell_padding_w;
    for (float const width : widths) used += width + cell_padding_w;
    return used <= table_w;
}

// Draws one row's stat cells (columns [1, columns.size()]) by reading `field` (a player row) off
// each visible ui::ScoreboardColumn in turn.
void drawScoreboardStatCells(std::span<ui::ScoreboardColumn const> columns,
                             unbound::ScoreRow const& row, bool right_aligned) {
    for (std::size_t i = 0; i < columns.size(); ++i) {
        ImGui::TableSetColumnIndex(static_cast<int>(i) + 1);
        drawScoreboardStatCell(columns[i].id, row.*columns[i].field, right_aligned);
    }
}

// The k_total row's own counterpart: reads each visible column's aggregated figure off
// `totals` instead of a player row.
void drawScoreboardTotalsCells(std::span<ui::ScoreboardColumn const> columns,
                               ui::ScoreboardTotals const& totals, bool right_aligned) {
    for (std::size_t i = 0; i < columns.size(); ++i) {
        ImGui::TableSetColumnIndex(static_cast<int>(i) + 1);
        drawScoreboardStatCell(columns[i].id, totals.*columns[i].total_field, right_aligned);
    }
}

/// \brief The window-independent scoreboard body shared by drawScoreboard and drawScoreboardIn:
///   one table in the current window with the player column plus `columns`, one framed block per
///   `blocks` entry.
/// \pre An ImGui window is open; `table_flags` carries the table's sizing policy.
/// \detail With ImGuiTableFlags_SizingStretchProp the player column stretches and the stat columns
///   take the width of their text this frame, widest of header and cells, with stat headers and
///   numbers against the columns' right edges; headers read as full words unless those leave the
///   name column under k_compact_name_min_px. Otherwise every column takes ImGui's default for
///   the policy.
void drawScoreboardBody(std::vector<unbound::ScoreRow> const& rows,
                        std::vector<ui::ScoreboardBlock> const& blocks,
                        std::span<ui::ScoreboardColumn const> columns, ColorPalette const& palette,
                        ImGuiTableFlags table_flags) {
    std::vector<ScoreboardBlockFrame> frames;
    frames.reserve(blocks.size());

    // ONE shared table for every block: SizingFixedFit (spelled out here so
    // this does not silently depend on the host window's own AlwaysAutoResize
    // default) sizes each column once across ALL rows, so no block's columns
    // can drift from another's -- the "single large table". No ImGuiTableFlags_Borders: the only
    // frame drawn is the per-block AddRect below, around that block's own row span.
    int const column_count = 1 + static_cast<int>(columns.size());
    bool const stretch =
        (table_flags & ImGuiTableFlags_SizingMask_) == ImGuiTableFlags_SizingStretchProp;
    bool wide_labels = false;
    std::vector<float> stat_widths(columns.size(), 0.0f);
    if (stretch) {
        stat_widths = scoreboardCompactWidths(rows, blocks, columns, true);
        wide_labels = scoreboardCompactWidthsFit(stat_widths, ImGui::GetContentRegionAvail().x);
        if (!wide_labels) stat_widths = scoreboardCompactWidths(rows, blocks, columns, false);
    }
    if (ImGui::BeginTable("scores", column_count, ImGuiTableFlags_RowBg | table_flags)) {
        ImGui::TableSetupColumn(k_scoreboard_player_label,
                                stretch ? ImGuiTableColumnFlags_WidthStretch : 0);
        for (std::size_t i = 0; i < columns.size(); ++i) {
            ImGui::TableSetupColumn(scoreboardColumnLabel(columns[i].id),
                                    stretch ? ImGuiTableColumnFlags_WidthFixed : 0, stat_widths[i]);
        }
        for (std::size_t block_i = 0; block_i < blocks.size(); ++block_i) {
            ui::ScoreboardBlock const& block = blocks[block_i];
            if (block_i > 0)
                ImGui::TableNextRow(ImGuiTableRowFlags_None, k_scoreboard_block_gap_px);
            // Stable until the next TableNextRow() call, i.e. exactly this
            // block's top -- whether that's the table's very start or right
            // after the gap row above.
            ImVec2 const top_left = ImGui::GetCursorScreenPos();

            SDL_FColor const team_hue = opaqueSdlColor(paletteTeam(palette, block.team_id).effect);
            ImU32 const frame_color = imColorFromFColor(team_hue);

            for (ui::ScoreboardRow const& row : block.rows) {
                switch (row.kind) {
                    case ui::ScoreboardRowKind::k_team_name: {
                        ImGui::TableNextRow();
                        ImGui::TableSetBgColor(
                            ImGuiTableBgTarget_RowBg0,
                            imColorFromFColor(team_hue, k_scoreboard_name_row_bg_alpha));
                        ImGui::TableSetColumnIndex(0);
                        std::string const name = teamDisplayName(block.team_id);
                        ImGui::TextColored(ImVec4(team_hue.r, team_hue.g, team_hue.b, 1.0f), "%s",
                                           name.c_str());
                        break;
                    }
                    case ui::ScoreboardRowKind::k_header: {
                        if (!stretch) {
                            ImGui::TableHeadersRow();
                            break;
                        }
                        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
                        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                                               ImGui::GetColorU32(ImGuiCol_TableHeaderBg));
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted(k_scoreboard_player_label);
                        for (std::size_t i = 0; i < columns.size(); ++i) {
                            ImGui::TableSetColumnIndex(static_cast<int>(i) + 1);
                            drawScoreboardCellText(wide_labels
                                                       ? scoreboardWideColumnLabel(columns[i].id)
                                                       : scoreboardColumnLabel(columns[i].id),
                                                   true);
                        }
                        break;
                    }
                    case ui::ScoreboardRowKind::k_player: {
                        unbound::ScoreRow const& s = rows[row.player_index];
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        // A departed row (the agent left, its row kept for the rest of the match)
                        // draws every cell grey -- see k_scoreboard_absent_text_color.
                        bool const departed = !s.present;
                        if (departed)
                            ImGui::PushStyleColor(ImGuiCol_Text, k_scoreboard_absent_text_color);
                        ImGui::TextUnformatted(s.name.c_str());
                        drawScoreboardStatCells(columns, s, stretch);
                        if (departed) ImGui::PopStyleColor();
                        break;
                    }
                    case ui::ScoreboardRowKind::k_more: {
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        std::string const more = "+" + std::to_string(row.hidden_players) + " more";
                        ImGui::PushStyleColor(ImGuiCol_Text, k_scoreboard_absent_text_color);
                        ImGui::TextUnformatted(more.c_str());
                        ImGui::PopStyleColor();
                        break;
                    }
                    case ui::ScoreboardRowKind::k_total: {
                        ImGui::TableNextRow();
                        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                                               k_scoreboard_total_row_bg_color);
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted("total");
                        drawScoreboardTotalsCells(columns, row.totals, stretch);
                        break;
                    }
                }
            }
            // Stable until the NEXT block's gap row (or, for the last block,
            // until EndTable()) -- exactly this block's bottom edge.
            ImVec2 const bottom_right(top_left.x, ImGui::GetCursorScreenPos().y);
            frames.push_back(ScoreboardBlockFrame{top_left, bottom_right, frame_color});
        }
        ImGui::EndTable();

        // The table's own item rect (set by EndTable()) gives the x-extent
        // shared by every block; each frame's own y-span was captured above.
        ImVec2 const table_min = ImGui::GetItemRectMin();
        ImVec2 const table_max = ImGui::GetItemRectMax();
        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        for (ScoreboardBlockFrame const& frame : frames) {
            draw_list->AddRect(ImVec2(table_min.x, frame.min.y), ImVec2(table_max.x, frame.max.y),
                               frame.color, 0.0f, 0, k_scoreboard_frame_thickness_px);
        }
    }
}

}  // namespace

void drawScoreboard(std::vector<unbound::ScoreRow> const& rows, unbound::ModeKind mode,
                    ColorPalette const& palette, int window_width, int window_height) {
    ImGui::SetNextWindowPos(ImVec2(window_width * 0.5f, window_height * 0.12f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.0f));
    ImGui::Begin("Scoreboard", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    std::vector<ui::ScoreboardColumn> const columns = ui::visibleScoreboardColumns(mode);
    drawScoreboardBody(rows, ui::layoutScoreboard(rows), columns, palette,
                       ImGuiTableFlags_SizingFixedFit);
    ImGui::End();
}

void drawScoreboardIn(std::vector<unbound::ScoreRow> const& rows,
                      std::span<ui::ScoreboardColumn const> columns, ColorPalette const& palette,
                      float x, float y, float w, float h) {
    ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(unbound::k_hud_panel_bg_alpha);
    ImGui::Begin("##funnel_scoreboard", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing);
    std::vector<ui::ScoreboardBlock> const blocks = ui::layoutScoreboard(rows);
    ImGuiStyle const& style = ImGui::GetStyle();
    std::size_t const row_capacity = ui::scoreboardRowCapacity(
        h - (2.0f * style.WindowPadding.y) - k_scoreboard_frame_thickness_px,
        ImGui::GetTextLineHeight() + (2.0f * style.CellPadding.y), k_scoreboard_block_gap_px,
        blocks.size());
    drawScoreboardBody(rows, ui::fitScoreboardBlocks(blocks, rows, row_capacity), columns, palette,
                       ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX);
    ImGui::End();
}

namespace {

/// \brief The top-centre "Match" strip window: the slice-wars front label and the spectator
///   queue line, auto-sized under the `score` element.
void drawMatchStrip(unbound::MatchHudView const& match, int window_width) {
    // Top CENTRE, below the default `score` HUD element (which draws the team scores/phase clock):
    // the top-left corner belongs to the fps/ping readout and the chat stack under it, the
    // bottom-left to the ego status bars, and the top-right to the map-select loadout panel.
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) * 0.5f, unbound::render::k_match_hud_top_px),
        ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(unbound::k_hud_panel_bg_alpha);
    ImGui::Begin("Match", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs);
    // Slice wars' own readout, empty (drawn nothing) in every other mode.
    if (!match.front_label.empty()) ImGui::TextUnformatted(match.front_label.c_str());
    // Spectator strip: where you stand on the ladder and who is promoted next.
    // (A full spectator bar -- hotkeys for players/places/flags plus mini stats -- is tracked in
    // ISSUE 26-08-04-02, not built here.)
    if (match.spectating) {
        if (match.queue_position > 0) {
            ImGui::Text("in queue: #%d", match.queue_position);
        } else {
            ImGui::TextUnformatted("spectating");
        }
        if (!match.up_next_name.empty()) {
            ImGui::SameLine();
            ImGui::TextUnformatted("| up next:");
            ImGui::SameLine();
            ImGui::TextUnformatted(match.up_next_name.c_str());
        }
    }
    ImGui::End();
}

}  // namespace

bool matchStripHasContent(unbound::MatchHudView const& match) {
    return !match.front_label.empty() || match.spectating;
}

void drawMatchHud(unbound::MatchHudView const& match, int window_width, int window_height) {
    if (!match.show) return;
    if (matchStripHasContent(match)) drawMatchStrip(match, window_width);

    if (match.banner_alpha <= 0.0f || match.banner_text.empty()) return;
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    float const font_size = ImGui::GetFontSize() * unbound::k_match_banner_text_scale;
    ImVec2 const size =
        ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.0f, match.banner_text.c_str());
    ImVec2 const pos(static_cast<float>(window_width) * 0.5f - size.x * 0.5f,
                     static_cast<float>(window_height) * unbound::k_match_banner_screen_y);
    ImU32 const color = IM_COL32(static_cast<int>(match.banner_color.r * 255.0f),
                                 static_cast<int>(match.banner_color.g * 255.0f),
                                 static_cast<int>(match.banner_color.b * 255.0f),
                                 static_cast<int>(match.banner_alpha * 255.0f));
    draw_list->AddText(ImGui::GetFont(), font_size, pos, color, match.banner_text.c_str());
}

void drawJoinPrompt(ui::JoinPrompt const& prompt, int window_width, int /*window_height*/,
                    float column_anchor_top_y, SpawnConfirmSpec const& confirm) {
    if (!prompt.show && !confirm.show) return;

    // ISSUE 26-10-25-01 Join prompt "no button on steps 1 and 2" rule has no test
    bool const team_or_loadout_step = prompt.show && (prompt.step == 1 || prompt.step == 2);
    bool const show_confirm = confirm.show && !team_or_loadout_step;
    bool const takes_input = show_confirm;
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoSavedSettings;
    if (!takes_input) flags |= ImGuiWindowFlags_NoInputs;

    // Fixed top-right corner, same edge as main.cpp's Loadout panel and the same FIXED width
    // (view_tuning.hpp's k_funnel_dialog_width_px) -- text wraps within it (PushTextWrapPos
    // below) instead of auto-sizing wide enough to bleed back over the map.
    // `column_anchor_top_y` is the caller's own stacking decision (funnel_dialog_layout.hpp).
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) - k_loadout_panel_margin_px, column_anchor_top_y),
        ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(k_funnel_dialog_width_px, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(unbound::k_join_prompt_bg_alpha);
    ImGui::Begin("JoinPrompt", nullptr, flags);
    ImGui::PushTextWrapPos(0.0f);  // wrap at the window's own (now fixed) right edge

    if (prompt.show) {
        SDL_FColor const accent = prompt.tone == ui::JoinPromptTone::k_step
                                      ? unbound::k_join_prompt_step_color
                                      : unbound::k_join_prompt_resting_color;
        ImGui::SetWindowFontScale(unbound::k_join_prompt_title_scale);
        ImGui::TextColored(ImVec4(accent.r, accent.g, accent.b, 1.0f), "%s", prompt.title);
        ImGui::SetWindowFontScale(1.0f);
        if (prompt.step > 0) {
            ImGui::TextColored(
                ImVec4(unbound::k_join_prompt_hint_color.r, unbound::k_join_prompt_hint_color.g,
                       unbound::k_join_prompt_hint_color.b, 1.0f),
                "step %u of %u", static_cast<unsigned>(prompt.step),
                static_cast<unsigned>(ui::k_join_prompt_step_count));
        }
        ImGui::Separator();
        // A prompt with no key to press (the out-of-zone refusal) is all action.
        if (prompt.keys[0] != '\0') {
            ImGui::TextColored(ImVec4(accent.r, accent.g, accent.b, 1.0f), "%s", prompt.keys);
            ImGui::SameLine();
        }
        ImGui::TextUnformatted(prompt.action);
        if (prompt.aside_keys[0] != '\0') {
            ImGui::TextColored(ImVec4(accent.r, accent.g, accent.b, 1.0f), "%s", prompt.aside_keys);
            ImGui::SameLine();
            ImGui::TextUnformatted(prompt.aside_action);
        }
    }

    if (show_confirm) {
        ImGui::BeginDisabled(!confirm.enabled);
        if (ImGui::Button(confirm.label, ImVec2(-FLT_MIN, 0.0f)) && confirm.on_click) {
            confirm.on_click();
        }
        ImGui::EndDisabled();
    }

    ImGui::PopTextWrapPos();
    ImGui::End();
}

void drawTutorialPanel(ui::TutorialView const& view, ui::TutorialKeyNames const& names,
                       int window_width, int window_height) {
    (void)window_height;
    if (!view.active) return;

    constexpr float k_panel_width_px = 360.0f;
    constexpr float k_right_edge_offset_px = 424.0f;
    constexpr float k_top_y_px = 212.0f;
    constexpr float k_padding_px = 12.0f;
    constexpr float k_row_pitch_px = 22.0f;
    constexpr ImU32 k_done_color = IM_COL32(0x5A, 0xD2, 0x5A, 255);
    constexpr ImU32 k_upcoming_color = IM_COL32(0x8C, 0x8C, 0x8C, 255);

    float const x = static_cast<float>(window_width) - k_right_edge_offset_px;
    ImGui::SetNextWindowPos(ImVec2(x, k_top_y_px), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(k_panel_width_px, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(k_padding_px, k_padding_px));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0xA0));
    ImGui::Begin("TutorialPanel", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoInputs);
    ImGui::PushTextWrapPos(k_panel_width_px - 2.0f * k_padding_px);

    ImGui::SetWindowFontScale(20.0f / ImGui::GetFontSize());
    ImGui::TextUnformatted("Tutorial");
    ImGui::SetWindowFontScale(1.0f);

    ImGui::SetWindowFontScale(16.0f / ImGui::GetFontSize());
    for (ui::TutorialTask const& task : view.tasks) {
        ImU32 const color =
            task.done ? k_done_color : (task.active ? IM_COL32_WHITE : k_upcoming_color);
        char const* mark = task.done ? "[x]" : (task.active ? "[>]" : "[ ]");
        std::string const text = ui::substituteKeyNames(task.text, names);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s %s", mark, text.c_str());
        ImGui::Dummy(ImVec2(0.0f, k_row_pitch_px - 16.0f));
    }
    ImGui::SetWindowFontScale(1.0f);

    ImGui::Separator();

    ImGui::SetWindowFontScale(16.0f / ImGui::GetFontSize());
    std::string const prompt = ui::substituteKeyNames(view.message, names);
    ImGui::TextWrapped("%s", prompt.c_str());
    if (!view.hint.empty()) {
        std::string const hint = ui::substituteKeyNames(view.hint, names);
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", hint.c_str());
    }
    ImGui::SetWindowFontScale(1.0f);

    ImGui::PopTextWrapPos();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

}  // namespace unbound::render
