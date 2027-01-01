/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/match_summary_screen.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "imgui.h"
#include "src/unbound/app/shell_panels.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/ui/match_summary_layout.hpp"
#include "src/unbound/ui/spectator_group.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/color.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/spectator_list.hpp"

namespace unbound::app {

namespace {

/// \brief Largest panel width in logical px.
constexpr float k_panel_max_width = 1200.0f;
/// \brief Largest panel height in logical px.
constexpr float k_panel_max_height = 640.0f;
/// \brief Scale of the title and verdict line against the panel font.
constexpr float k_title_font_scale = 1.5f;
/// \brief Scale of a player's accuracy line against the panel font.
constexpr float k_accuracy_font_scale = 0.85f;
/// \brief The smallest height of the rows area in logical px; the awards area gives way below it.
constexpr float k_rows_min_height = 60.0f;
/// \brief The least width the player column keeps beside text-wide stat columns, logical px; below
///   it all columns stretch.
constexpr float k_player_min_width = 160.0f;
/// \brief Width of a table's border lines, logical px.
constexpr float k_table_border_width = 1.0f;
/// \brief Lean of the large scoreboard's stat headers from the vertical, radians.
constexpr float k_header_angle = 35.0f * std::numbers::pi_v<float> / 180.0f;
/// \brief Cell padding left and right on the large scoreboard, logical px: two teams with wide
///   numbers and full names still stand side by side at 1200 px.
constexpr float k_live_cell_padding_x = 3.0f;
/// \brief Gap between two teams side by side on the large scoreboard, logical px.
constexpr float k_halves_gap = 12.0f;
/// \brief Text colour of an absent player.
constexpr ImVec4 k_absent_color{0.55f, 0.55f, 0.55f, 1.0f};
/// \brief Distance of the highlight hint's baseline above the viewport's bottom edge, logical px.
constexpr float k_hint_baseline_above_bottom = 48.0f;
/// \brief Padding of the highlight hint's backdrop around its text, logical px.
constexpr float k_hint_padding = 6.0f;
/// \brief Alpha of the highlight hint's dark backdrop.
constexpr int k_hint_backdrop_alpha = 160;
/// \brief Background alpha of the large scoreboard: the match stays visible behind it.
constexpr float k_live_board_bg_alpha = 0.85f;
/// \brief Text colour of the footer hint.
constexpr ImVec4 k_hint_color{0.75f, 0.75f, 0.75f, 1.0f};

/// \brief How a block's table writes its stat headers: in the header row, or slanted above it.
enum class HeaderStyle : std::uint8_t { k_straight, k_slanted };

/// \brief `color` as an ImGui colour.
ImVec4 toImVec4(Color color) {
    return {static_cast<float>(color.r) / 255.0f, static_cast<float>(color.g) / 255.0f,
            static_cast<float>(color.b) / 255.0f, 1.0f};
}

/// \brief The drawn name of `player`: "* " before a winner.
std::string playerLabel(ui::SummaryPlayer const& player) {
    return (player.winner ? "* " : "") + player.name;
}

/// \brief `lines`' texts joined by ", ".
std::string joinedAccuracy(std::vector<ui::AccuracyLine> const& lines) {
    std::string out;
    for (ui::AccuracyLine const& line : lines) {
        if (!out.empty()) out += ", ";
        out += line.text;
    }
    return out;
}

/// \brief The header text of a table block: the team name (none for team 0) and its score.
std::string blockHeader(ui::SummaryBlock const& block) {
    if (block.team_id == k_spectator_team) return "Spectators";
    if (block.team_id == 0) return "";
    return (block.winner ? "* " : "") + teamDisplayName(block.team_id) + "  " +
           std::to_string(block.team_score);
}

/// \brief Draws one duel card: the name, each column's header and cell, then the accuracy lists.
void drawCard(ui::MatchSummaryLayout const& layout, ui::SummaryBlock const& card,
              ColorPalette const& palette) {
    for (ui::SummaryPlayer const& player : card.players) {
        ImGui::PushStyleColor(
            ImGuiCol_Text,
            player.present ? toImVec4(paletteTeam(palette, card.team_id).effect) : k_absent_color);
        ImGui::TextUnformatted(playerLabel(player).c_str());
        ImGui::PopStyleColor();
        ImGui::Separator();
        for (std::size_t i = 0; i < layout.headers.size() && i < player.cells.size(); ++i) {
            ImGui::Text("%s: %s", layout.headers[i].c_str(), player.cells[i].c_str());
        }
        if (!player.top.empty()) {
            ImGui::Spacing();
            ImGui::TextUnformatted("Top accuracy");
            for (ui::AccuracyLine const& line : player.top)
                ImGui::BulletText("%s", line.text.c_str());
        }
        if (!player.flop.empty()) {
            ImGui::TextUnformatted("Flop accuracy");
            for (ui::AccuracyLine const& line : player.flop) {
                ImGui::BulletText("%s", line.text.c_str());
            }
        }
    }
}

/// \brief The widest cell of each stat column over all blocks of `layout`, so the columns of every
///   block line up, in the current window's font.
/// \pre A window is open.
std::vector<float> widestCells(ui::MatchSummaryLayout const& layout) {
    std::vector<float> widths(layout.headers.size(), 0.0f);
    for (ui::SummaryBlock const& block : layout.blocks) {
        for (ui::SummaryPlayer const& player : block.players) {
            for (std::size_t i = 0; i < widths.size(); ++i) {
                widths[i] = std::max(widths[i], ImGui::CalcTextSize(player.cells[i].c_str()).x);
            }
        }
    }
    return widths;
}

/// \brief What a table column takes beside its content: its cell padding and one border.
float columnExtra() { return (2.0f * ImGui::GetStyle().CellPadding.x) + k_table_border_width; }

/// \brief The width of a block's table with a player column of `player_width` and these stat
///   columns, padding and borders included.
float tableWidth(std::vector<float> const& stat_widths, float player_width) {
    float width = player_width + columnExtra() + k_table_border_width;
    for (float const stat_width : stat_widths) width += stat_width + columnExtra();
    return width;
}

/// \brief The stat column widths under straight headers: each its widest text, header and cells.
/// \pre A window is open.
std::vector<float> straightColumnWidths(ui::MatchSummaryLayout const& layout) {
    std::vector<float> widths = widestCells(layout);
    for (std::size_t i = 0; i < widths.size(); ++i) {
        widths[i] = std::max(widths[i], ImGui::CalcTextSize(layout.headers[i].c_str()).x);
    }
    return widths;
}

/// \brief The stat column widths under slanted headers: each its widest cell, at least what a
///   slanted line of text needs across, and the last one so much wider that no header's text leans
///   out of the table.
/// \pre A window is open.
std::vector<float> slantedColumnWidths(ui::MatchSummaryLayout const& layout) {
    ImVec2 const padding = ImGui::GetStyle().CellPadding;
    float const line_across = ImGui::GetFontSize() / std::cos(k_header_angle);
    std::vector<float> widths = widestCells(layout);
    float to_table_end = 0.0f;
    float missing = 0.0f;
    for (std::size_t i = widths.size(); i-- > 0;) {
        widths[i] = std::max(widths[i], std::ceil(line_across - padding.x));
        to_table_end += widths[i] + columnExtra();
        float const text_end = padding.x + line_across +
                               ((ImGui::CalcTextSize(layout.headers[i].c_str()).x + padding.y) *
                                std::sin(k_header_angle));
        missing = std::max(missing, text_end - to_table_end);
    }
    if (!widths.empty()) widths.back() += std::ceil(missing);
    return widths;
}

/// \brief Draws one framed table block: its header line, the column headers and a row per player
///   with a smaller accuracy line under the name.
/// \detail The table is `width` wide. Each stat column has its width of `stat_widths` and the
///   player column takes the rest; where that is under k_player_min_width every column stretches.
void drawBlock(ui::MatchSummaryLayout const& layout, ui::SummaryBlock const& block,
               std::size_t index, std::vector<float> const& stat_widths, HeaderStyle header_style,
               float width, ColorPalette const& palette) {
    std::string const header = blockHeader(block);
    if (!header.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, toImVec4(paletteTeam(palette, block.team_id).effect));
        ImGui::TextUnformatted(header.c_str());
        ImGui::PopStyleColor();
    }
    int const column_count = static_cast<int>(layout.headers.size()) + 1;
    std::string const id = "##summary_block_" + std::to_string(index);
    if (!ImGui::BeginTable(
            id.c_str(), column_count,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp,
            ImVec2{width, 0.0f})) {
        return;
    }
    ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch, 3.0f);
    bool const fixed = tableWidth(stat_widths, k_player_min_width) <= width;
    bool const slanted = header_style == HeaderStyle::k_slanted;
    ImGuiTableColumnFlags const stat_flags =
        (fixed ? ImGuiTableColumnFlags_WidthFixed : ImGuiTableColumnFlags_WidthStretch) |
        (slanted ? ImGuiTableColumnFlags_AngledHeader | ImGuiTableColumnFlags_NoHeaderLabel
                 : ImGuiTableColumnFlags_None);
    for (std::size_t i = 0; i < layout.headers.size(); ++i) {
        ImGui::TableSetupColumn(layout.headers[i].c_str(), stat_flags,
                                fixed ? stat_widths[i] : 1.0f);
    }
    if (slanted) {
        ImGui::PushStyleVar(ImGuiStyleVar_TableAngledHeadersAngle, k_header_angle);
        ImGui::PushStyleVar(ImGuiStyleVar_TableAngledHeadersTextAlign, ImVec2{0.0f, 0.0f});
        ImGui::TableAngledHeadersRow();
        ImGui::PopStyleVar(2);
    }
    ImGui::TableHeadersRow();
    for (ui::SummaryPlayer const& player : block.players) {
        ImGui::TableNextRow();
        if (!player.present) ImGui::PushStyleColor(ImGuiCol_Text, k_absent_color);
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(playerLabel(player).c_str());
        if (!player.top.empty() || !player.flop.empty()) {
            ImGui::SetWindowFontScale(k_accuracy_font_scale);
            std::string line = "top " + joinedAccuracy(player.top);
            if (!player.flop.empty()) line += "  flop " + joinedAccuracy(player.flop);
            ImGui::TextUnformatted(line.c_str());
            ImGui::SetWindowFontScale(1.0f);
        }
        for (std::size_t i = 0; i < player.cells.size(); ++i) {
            ImGui::TableSetColumnIndex(static_cast<int>(i) + 1);
            ImGui::TextUnformatted(player.cells[i].c_str());
        }
        if (!player.present) ImGui::PopStyleColor();
    }
    ImGui::EndTable();
}

/// \brief Draws every block of `layout` in order over the whole content width, each with a gap
///   under it.
void drawStackedBlocks(ui::MatchSummaryLayout const& layout, std::vector<float> const& stat_widths,
                       HeaderStyle header_style, ColorPalette const& palette) {
    for (std::size_t i = 0; i < layout.blocks.size(); ++i) {
        drawBlock(layout, layout.blocks[i], i, stat_widths, header_style,
                  ImGui::GetContentRegionAvail().x, palette);
        ImGui::Spacing();
    }
}

/// \brief The player column's width that cuts no name: of a name of k_max_player_name_bytes
///   characters, or of the widest name of `layout` when that is wider.
/// \pre A window is open.
float fullNameWidth(ui::MatchSummaryLayout const& layout) {
    float width = ImGui::CalcTextSize(std::string(k_max_player_name_bytes, '0').c_str()).x;
    for (ui::SummaryBlock const& block : layout.blocks) {
        for (ui::SummaryPlayer const& player : block.players) {
            width = std::max(width, ImGui::CalcTextSize(playerLabel(player).c_str()).x);
        }
    }
    return width;
}

/// \brief The width of one of two halves of `width` with k_halves_gap between them.
float halfWidth(float width) { return std::floor((width - k_halves_gap) * 0.5f); }

/// \brief Whether `layout`'s blocks stand side by side: exactly two blocks, both of a team, and
///   half the window holds `stat_widths` and fullNameWidth.
/// \detail Counts the scrollbar's width as taken whether it shows or not, so the answer never
///   depends on how tall the board is.
/// \pre A window without padding is open.
bool blocksSideBySide(ui::MatchSummaryLayout const& layout, std::vector<float> const& stat_widths) {
    if (layout.blocks.size() != 2) return false;
    if (layout.blocks[0].team_id == 0 || layout.blocks[1].team_id == 0) return false;
    float const width = ImGui::GetWindowWidth() - ImGui::GetStyle().ScrollbarSize;
    return tableWidth(stat_widths, fullNameWidth(layout)) <= halfWidth(width);
}

/// \brief Draws the large scoreboard's blocks under slanted headers: side by side when
///   blocksSideBySide, else stacked.
/// \pre A window without padding is open.
void drawLiveBlocks(ui::MatchSummaryLayout const& layout, ColorPalette const& palette) {
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,
                        ImVec2{k_live_cell_padding_x, ImGui::GetStyle().CellPadding.y});
    std::vector<float> const stat_widths = slantedColumnWidths(layout);
    if (blocksSideBySide(layout, stat_widths)) {
        float const left = ImGui::GetCursorPosX();
        float const half = halfWidth(ImGui::GetContentRegionAvail().x);
        for (std::size_t i = 0; i < 2; ++i) {
            if (i == 1) ImGui::SameLine(left + half + k_halves_gap, 0.0f);
            ImGui::BeginGroup();
            drawBlock(layout, layout.blocks[i], i, stat_widths, HeaderStyle::k_slanted, half,
                      palette);
            ImGui::EndGroup();
        }
        ImGui::Spacing();
    } else {
        drawStackedBlocks(layout, stat_widths, HeaderStyle::k_slanted, palette);
    }
    ImGui::PopStyleVar();
}

/// \brief Places the next window as the panel: centred in the logical UI viewport `window_width` x
///   `window_height`, at most k_panel_max_width x k_panel_max_height.
void placeNextPanel(int window_width, int window_height) {
    float const width = std::min(k_panel_max_width, static_cast<float>(window_width));
    float const height = std::min(k_panel_max_height, static_cast<float>(window_height));
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2{viewport->Pos.x + (static_cast<float>(window_width) * 0.5f),
                                   viewport->Pos.y + (static_cast<float>(window_height) * 0.5f)},
                            ImGuiCond_Always, ImVec2{0.5f, 0.5f});
    ImGui::SetNextWindowSize(ImVec2{width, height}, ImGuiCond_Always);
}

/// \brief Leaves the room the names of `list` take in an open group under the closed group just
///   drawn, so the content is as tall closed as open and closing never moves a scrolled board.
/// \pre list.total > 0; list.names.size() <= list.total.
void reserveSpectatorNames(SpectatorList const& list) {
    ImGuiStyle const& style = ImGui::GetStyle();
    float const names_height = static_cast<float>(ui::spectatorGroupLines(list).size()) *
                               (ImGui::GetTextLineHeight() + (2.0f * style.CellPadding.y));
    ImGui::Dummy(ImVec2{0.0f, names_height - style.ItemSpacing.y});
}

/// \brief The verdict colour: the winning team's effect colour, white otherwise.
ImVec4 verdictColor(ui::MatchSummaryLayout const& layout, ColorPalette const& palette) {
    for (ui::SummaryBlock const& block : layout.blocks) {
        if (block.winner) return toImVec4(paletteTeam(palette, block.team_id).effect);
    }
    return {1.0f, 1.0f, 1.0f, 1.0f};
}

}  // namespace

std::optional<HighlightPick> drawMatchSummaryScreen(
    ui::MatchSummaryLayout const& layout, bool focused, std::optional<TickPoint> rewind_first_tick,
    bool highlights_allowed, std::string_view key_label, ColorPalette const& palette,
    int window_width, int window_height) {
    if (focused) drawModalDim();
    placeNextPanel(window_width, window_height);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoSavedSettings;
    if (!focused) flags |= ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing;
    std::optional<HighlightPick> pick;
    if (!ImGui::Begin("##match_summary", nullptr, flags)) {
        ImGui::End();
        return pick;
    }
    ImGui::SetWindowFontScale(k_title_font_scale);
    ImGui::TextUnformatted(layout.title.c_str());
    ImGui::SameLine();
    ImGui::TextColored(verdictColor(layout, palette), "%s", layout.verdict.c_str());
    ImGui::SetWindowFontScale(1.0f);
    ImGui::Separator();

    float const footer_height = ImGui::GetTextLineHeightWithSpacing() * 1.5f;
    float const awards_height =
        (static_cast<float>(layout.awards.size()) * ImGui::GetFrameHeightWithSpacing()) +
        (ImGui::GetStyle().WindowPadding.y * 2.0f);
    float const rows_height = std::max(
        ImGui::GetContentRegionAvail().y - awards_height - footer_height, k_rows_min_height);
    ImGuiWindowFlags const child_flags =
        focused ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoInputs;
    if (ImGui::BeginChild("##summary_rows", ImVec2{0.0f, rows_height}, ImGuiChildFlags_None,
                          child_flags)) {
        if (layout.kind == ui::SummaryLayoutKind::k_duel_cards) {
            int const columns = std::max(1, static_cast<int>(layout.blocks.size()));
            if (ImGui::BeginTable("##summary_cards", columns, ImGuiTableFlags_BordersInnerV)) {
                for (ui::SummaryBlock const& card : layout.blocks) {
                    ImGui::TableNextColumn();
                    drawCard(layout, card, palette);
                }
                ImGui::EndTable();
            }
        } else {
            drawStackedBlocks(layout, straightColumnWidths(layout), HeaderStyle::k_straight,
                              palette);
        }
    }
    ImGui::EndChild();

    ImGui::Separator();
    if (ImGui::BeginChild("##summary_awards", ImVec2{0.0f, awards_height}, ImGuiChildFlags_None,
                          child_flags)) {
        for (std::size_t i = 0; i < layout.awards.size(); ++i) {
            ui::SummaryAwardLine const& line = layout.awards[i];
            std::string const text = line.label + ": " + line.player + "  " + line.value;
            bool const replayable =
                focused && ui::awardReplayable(line, rewind_first_tick, highlights_allowed);
            if (replayable) {
                std::string const button = text + "##award_" + std::to_string(i);
                if (ImGui::Button(button.c_str())) {
                    pick = HighlightPick{line.agent_id, *line.moment_tick};
                }
            } else {
                ImGui::TextUnformatted(text.c_str());
                if (focused && line.moment_tick.has_value() && ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("replay not available");
                }
            }
        }
    }
    ImGui::EndChild();

    std::string const label(key_label);
    std::string const hint = focused ? label + " / Esc: close" : label + ": details";
    ImGui::TextColored(k_hint_color, "%s", hint.c_str());
    ImGui::End();
    return pick;
}

void drawLiveScoreboard(ui::MatchSummaryLayout const& layout, SpectatorList const& spectators,
                        bool spectators_start_open, ColorPalette const& palette, int window_width,
                        int window_height) {
    bool const group_open = render::spectatorGroupOpen(spectators_start_open);
    placeNextPanel(window_width, window_height);
    ImGui::SetNextWindowBgAlpha(k_live_board_bg_alpha);
    bool flipped = false;
    if (ImGui::Begin("##live_scoreboard", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav)) {
        ImGui::SetWindowFontScale(k_title_font_scale);
        ImGui::TextUnformatted(layout.title.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::Separator();
        if (ImGui::BeginChild("##live_rows", ImVec2{0.0f, -ImGui::GetTextLineHeightWithSpacing()},
                              ImGuiChildFlags_None, ImGuiWindowFlags_NoNav)) {
            drawLiveBlocks(layout, palette);
            if (spectators.total > 0) {
                flipped = render::drawSpectatorGroup(spectators, group_open);
                if (!group_open) reserveSpectatorNames(spectators);
            }
        }
        ImGui::EndChild();
        ImGui::TextColored(k_hint_color, "Tab / Esc: close");
    }
    ImGui::End();
    if (flipped) render::setSpectatorGroupOpen(!group_open);
}

std::string highlightHintText(std::string_view key_label) {
    std::string const label = key_label.empty() ? std::string("unbound") : std::string(key_label);
    return "Esc / " + label + " / click: back to summary";
}

void drawHighlightHint(std::string_view key_label, int window_width, int window_height) {
    std::string const text = highlightHintText(key_label);
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    ImVec2 const size = ImGui::CalcTextSize(text.c_str());
    float const baseline_y =
        viewport->Pos.y + static_cast<float>(window_height) - k_hint_baseline_above_bottom;
    ImVec2 const min{viewport->Pos.x + ((static_cast<float>(window_width) - size.x) * 0.5f),
                     baseline_y - size.y};
    ImDrawList* const draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(ImVec2{min.x - k_hint_padding, min.y - k_hint_padding},
                        ImVec2{min.x + size.x + k_hint_padding, baseline_y + k_hint_padding},
                        IM_COL32(0, 0, 0, k_hint_backdrop_alpha));
    draw->AddText(min, IM_COL32(255, 255, 255, 255), text.c_str());
}

}  // namespace unbound::app
