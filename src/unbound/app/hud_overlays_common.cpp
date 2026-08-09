#include "src/unbound/app/hud_overlays_common.hpp"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>

#include "src/unbound/app/hud_overlay_tuning.hpp"
#include "src/unbound/app/spawn_marker.hpp"
#include "src/unbound/app/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"

namespace unbound::app {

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
    SpawnMarkerRing const geom =
        spawnMarkerRing(projected_radius_px, k_spawn_marker_min_radius_px,
                        k_spawn_marker_min_thickness_px, k_spawn_marker_ring_thickness_fraction);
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

void drawScoreboard(std::vector<unbound::ScoreRow> const& rows, int window_width,
                    int window_height) {
    ImGui::SetNextWindowPos(ImVec2(window_width * 0.5f, window_height * 0.12f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.0f));
    ImGui::Begin("Scoreboard", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    if (ImGui::BeginTable("scores", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        for (char const* header : {"player", "K", "D", "dmg", "recv", "top m/s"}) {
            ImGui::TableSetupColumn(header);
        }
        ImGui::TableHeadersRow();
        // Rows arrive sorted by team, so each team is one contiguous run: emit
        // a totals header whenever the run changes. A single all-team-0 board
        // (no teams in play) shows no headers at all.
        bool const teamed = std::any_of(rows.begin(), rows.end(),
                                        [](unbound::ScoreRow const& r) { return r.team_id != 0; });
        std::size_t index = 0;
        for (unbound::ScoreRow const& s : rows) {
            bool const run_start = index == 0 || rows[index - 1].team_id != s.team_id;
            ++index;
            if (teamed && run_start) {
                std::int64_t kills = 0;
                std::int64_t damage = 0;
                for (unbound::ScoreRow const& r : rows) {
                    if (r.team_id != s.team_id) continue;
                    kills += r.kills;
                    damage += r.damage_dealt;
                }
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (s.team_id == 0) {
                    ImGui::TextUnformatted("no team");
                } else {
                    ImGui::Text("team %u", static_cast<unsigned>(s.team_id));
                }
                ImGui::TableNextColumn();
                ImGui::Text("%lld", static_cast<long long>(kills));
                ImGui::TableNextColumn();
                ImGui::TableNextColumn();
                ImGui::Text("%lld", static_cast<long long>(damage));
            }
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(s.name.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.kills));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.deaths));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.damage_dealt));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.damage_taken));
            ImGui::TableNextColumn();
            ImGui::Text("%.1f", static_cast<double>(s.top_speed_mm_s) / 1000.0);
        }
        ImGui::EndTable();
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
        ImVec2(static_cast<float>(window_width) * 0.5f, unbound::app::k_hud_corner_margin_px),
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

void drawJoinPrompt(JoinPrompt const& prompt, int window_width, int window_height) {
    if (!prompt.show) return;

    SDL_FColor const accent = prompt.tone == JoinPromptTone::k_step
                                  ? unbound::k_join_prompt_step_color
                                  : unbound::k_join_prompt_resting_color;
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) * 0.5f,
               static_cast<float>(window_height) * unbound::k_join_prompt_screen_y),
        ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(unbound::k_join_prompt_bg_alpha);
    // NoInputs: the window floats over the bird's-eye map, and a spawn pick is a
    // click on that map -- it must never be the prompt that swallows it.
    ImGui::Begin("JoinPrompt", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs);
    ImGui::SetWindowFontScale(unbound::k_join_prompt_title_scale);
    ImGui::TextColored(ImVec4(accent.r, accent.g, accent.b, 1.0f), "%s", prompt.title);
    ImGui::SetWindowFontScale(1.0f);
    if (prompt.step > 0) {
        ImGui::TextColored(
            ImVec4(unbound::k_join_prompt_hint_color.r, unbound::k_join_prompt_hint_color.g,
                   unbound::k_join_prompt_hint_color.b, 1.0f),
            "step %u of %u", static_cast<unsigned>(prompt.step),
            static_cast<unsigned>(k_join_prompt_step_count));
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
    ImGui::End();
}

}  // namespace unbound::app
