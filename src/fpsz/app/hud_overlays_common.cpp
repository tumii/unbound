#include "src/fpsz/app/hud_overlays_common.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>

#include "src/fpsz/app/hud_overlay_tuning.hpp"
#include "src/fpsz/app/spawn_marker.hpp"

namespace fpsz::app {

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

void drawScoreboard(std::vector<fpsz::ScoreRow> const& rows, int window_width, int window_height) {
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
        for (fpsz::ScoreRow const& s : rows) {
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

}  // namespace fpsz::app
