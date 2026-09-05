#include "src/unbound/render/hud_common.hpp"

#include <imgui.h>

#include <cfloat>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/keycaps.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/ui/spawn_marker.hpp"

namespace unbound::render {

namespace {

std::string_view tutorialCapLabel(ui::TutorialCap cap) {
    switch (cap) {
        case ui::TutorialCap::k_left:
            return "LEFT";
        case ui::TutorialCap::k_right:
            return "RIGHT";
        case ui::TutorialCap::k_up:
            return "UP";
        case ui::TutorialCap::k_down:
            return "DOWN";
        case ui::TutorialCap::k_jet:
            return "JET";
        case ui::TutorialCap::k_fire:
            return "FIRE";
        case ui::TutorialCap::k_slot_2:
            return "2";
        case ui::TutorialCap::k_slot_3:
            return "3";
        case ui::TutorialCap::k_respawn:
            return "RESPAWN";
        case ui::TutorialCap::k_side_view:
            return "SIDE";
        case ui::TutorialCap::k_toggle_view:
            return "VIEW";
    }
    return "";
}

}  // namespace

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
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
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

void drawScoreboardStatCells(std::int64_t kills, std::int64_t deaths, std::int64_t damage_dealt,
                             std::int64_t damage_taken, std::int64_t top_speed_mm_s) {
    ImGui::TableSetColumnIndex(1);
    ImGui::Text("%lld", static_cast<long long>(kills));
    ImGui::TableSetColumnIndex(2);
    ImGui::Text("%lld", static_cast<long long>(deaths));
    ImGui::TableSetColumnIndex(3);
    ImGui::Text("%lld", static_cast<long long>(damage_dealt));
    ImGui::TableSetColumnIndex(4);
    ImGui::Text("%lld", static_cast<long long>(damage_taken));
    ImGui::TableSetColumnIndex(5);
    ImGui::Text("%.1f", static_cast<double>(top_speed_mm_s) / 1000.0);
}

}  // namespace

void drawScoreboard(std::vector<unbound::ScoreRow> const& rows, int window_width,
                    int window_height) {
    ImGui::SetNextWindowPos(ImVec2(window_width * 0.5f, window_height * 0.12f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.0f));
    ImGui::Begin("Scoreboard", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);

    std::vector<ui::ScoreboardBlock> const blocks = ui::layoutScoreboard(rows);
    std::vector<ScoreboardBlockFrame> frames;
    frames.reserve(blocks.size());

    // ONE shared table for every block: SizingFixedFit (spelled out here so
    // this does not silently depend on the host window's own AlwaysAutoResize
    // default) sizes each column once across ALL rows, so no block's columns
    // can drift from another's -- the "single large table" the plan asks for.
    // No ImGuiTableFlags_Borders: the only frame drawn is the per-block
    // AddRect below, around that block's own row span.
    if (ImGui::BeginTable("scores", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        for (char const* header : {"player", "K", "D", "dmg", "recv", "top m/s"}) {
            ImGui::TableSetupColumn(header);
        }
        for (std::size_t block_i = 0; block_i < blocks.size(); ++block_i) {
            ui::ScoreboardBlock const& block = blocks[block_i];
            if (block_i > 0)
                ImGui::TableNextRow(ImGuiTableRowFlags_None, k_scoreboard_block_gap_px);
            // Stable until the next TableNextRow() call, i.e. exactly this
            // block's top -- whether that's the table's very start or right
            // after the gap row above.
            ImVec2 const top_left = ImGui::GetCursorScreenPos();

            std::optional<SDL_FColor> const team_hue =
                block.has_team ? teamColor(block.team_id) : std::nullopt;
            ImU32 const frame_color =
                team_hue ? imColorFromFColor(*team_hue) : k_scoreboard_neutral_color;

            for (ui::ScoreboardRow const& row : block.rows) {
                switch (row.kind) {
                    case ui::ScoreboardRowKind::k_team_name: {
                        ImGui::TableNextRow();
                        ImGui::TableSetBgColor(
                            ImGuiTableBgTarget_RowBg0,
                            team_hue ? imColorFromFColor(*team_hue, k_scoreboard_name_row_bg_alpha)
                                     : IM_COL32(200, 200, 210, k_scoreboard_name_row_bg_alpha));
                        ImGui::TableSetColumnIndex(0);
                        if (block.has_team) {
                            SDL_FColor const hue = *team_hue;
                            ImGui::TextColored(ImVec4(hue.r, hue.g, hue.b, 1.0f), "team %u",
                                               static_cast<unsigned>(block.team_id));
                        } else {
                            ImGui::TextUnformatted("no team");
                        }
                        break;
                    }
                    case ui::ScoreboardRowKind::k_header: {
                        ImGui::TableHeadersRow();
                        break;
                    }
                    case ui::ScoreboardRowKind::k_player: {
                        unbound::ScoreRow const& s = rows[row.player_index];
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted(s.name.c_str());
                        drawScoreboardStatCells(s.kills, s.deaths, s.damage_dealt, s.damage_taken,
                                                s.top_speed_mm_s);
                        break;
                    }
                    case ui::ScoreboardRowKind::k_total: {
                        ImGui::TableNextRow();
                        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                                               k_scoreboard_total_row_bg_color);
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted("total");
                        drawScoreboardStatCells(row.totals.kills, row.totals.deaths,
                                                row.totals.damage_dealt, row.totals.damage_taken,
                                                row.totals.top_speed_mm_s);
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
    ImGui::End();
}

namespace {

// mm:ss for a phase clock; a phase with no clock running shows a dash.
std::string clockText(double remaining_s) {
    if (remaining_s <= 0.0) return "--:--";
    int const total = static_cast<int>(remaining_s);
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%d:%02d", total / 60, total % 60);
    return buffer;
}

}  // namespace

void drawMatchHud(unbound::MatchHudView const& match, int window_width, int window_height) {
    if (!match.show) return;

    // Top CENTRE: the top-left corner belongs to the fps/ping readout and the
    // chat stack under it, the bottom-left to the ego status bars, and the
    // top-right to the map-select loadout panel.
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) * 0.5f, unbound::render::k_hud_corner_margin_px),
        ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(unbound::k_hud_panel_bg_alpha);
    ImGui::Begin("Match", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs);
    for (std::size_t i = 0; i < match.team_scores.size(); ++i) {
        if (i > 0) ImGui::SameLine();
        unbound::RenderColor const c =
            i < match.team_colors.size() ? match.team_colors[i] : unbound::RenderColor{};
        ImGui::TextColored(ImVec4(c.r, c.g, c.b, 1.0f), "%lld",
                           static_cast<long long>(match.team_scores[i]));
        if (i + 1 < match.team_scores.size()) {
            ImGui::SameLine();
            ImGui::TextUnformatted("-");
        }
    }
    if (!match.team_scores.empty()) ImGui::SameLine();
    if (match.round_based) {
        ImGui::Text("| round %u | %s %s", static_cast<unsigned>(match.round_index) + 1U,
                    match.phase_name.c_str(), clockText(match.phase_remaining_s).c_str());
    } else {
        ImGui::Text("| %s %s", match.phase_name.c_str(),
                    clockText(match.phase_remaining_s).c_str());
    }
    // Spectator strip: where you stand on the ladder and who is promoted next.
    // (The CSV's full spectator bar -- hotkeys for players/places/flags plus
    // mini stats -- is tracked in ISSUES.md, not built here.)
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

void drawJoinPrompt(ui::JoinPrompt const& prompt, int window_width, float anchor_top_y) {
    if (!prompt.show) return;

    SDL_FColor const accent = prompt.tone == ui::JoinPromptTone::k_step
                                  ? unbound::k_join_prompt_step_color
                                  : unbound::k_join_prompt_resting_color;
    // Fixed top-right corner, same edge as main.cpp's Loadout panel and the
    // same FIXED width (view_tuning.hpp's k_funnel_dialog_width_px) -- text
    // wraps within it (PushTextWrapPos below) instead of auto-sizing wide
    // enough to bleed back over the map. `anchor_top_y` is the caller's own
    // stacking decision (funnel_dialog_layout.hpp), not decided here.
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) - k_loadout_panel_margin_px, anchor_top_y),
        ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(k_funnel_dialog_width_px, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(unbound::k_join_prompt_bg_alpha);
    // NoInputs: the window sits in the dialog column above the map overview,
    // but a click there must still be free to reach whatever is behind it.
    ImGui::Begin("JoinPrompt", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoInputs);
    ImGui::PushTextWrapPos(0.0f);  // wrap at the window's own (now fixed) right edge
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
    ImGui::PopTextWrapPos();
    ImGui::End();
}

void drawTutorialPanel(ui::TutorialView const& view, std::span<bool const> caps_lit,
                       ui::TutorialKeyNames const& names, int window_width, int window_height) {
    (void)window_height;
    if (!view.active) return;

    constexpr float k_panel_width_px = 360.0f;
    constexpr float k_right_edge_offset_px = 376.0f;
    constexpr float k_top_y_px = 212.0f;
    constexpr float k_padding_px = 12.0f;
    constexpr float k_row_pitch_px = 22.0f;
    constexpr float k_cap_px = 40.0f;
    constexpr float k_cap_gap_px = 4.0f;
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
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s %s", mark, task.text.c_str());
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

    if (!view.caps.empty()) {
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        std::vector<Keycap> caps;
        caps.reserve(view.caps.size());
        std::vector<std::string> key_names;
        key_names.reserve(view.caps.size());
        for (ui::TutorialCap const cap : view.caps) {
            key_names.push_back(std::string(ui::capKeyName(cap, names)));
        }
        for (std::size_t i = 0; i < view.caps.size(); ++i) {
            bool const lit = i < caps_lit.size() && caps_lit[i];
            caps.push_back(
                Keycap{tutorialCapLabel(view.caps[i]), key_names[i], lit, static_cast<int>(i), 0});
        }
        ImVec2 const origin = ImGui::GetCursorScreenPos();
        drawKeycaps(ImGui::GetWindowDrawList(), origin, k_cap_px, k_cap_gap_px, caps,
                    /*show_key_names=*/true, IM_COL32(0x5A, 0xD2, 0x5A, 255));
        ImGui::Dummy(
            ImVec2(static_cast<float>(view.caps.size()) * (k_cap_px + k_cap_gap_px), k_cap_px));
    }

    ImGui::PopTextWrapPos();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

}  // namespace unbound::render
