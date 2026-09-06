#include "src/unbound/render/keycaps.hpp"

#include <string>

namespace unbound::render {

namespace {

ImVec2 calcTextSizeAt(char const* text, float font_px) {
    return ImGui::GetFont()->CalcTextSizeA(font_px, 1.0e9f, 0.0f, text);
}

void addTextAt(ImDrawList* draw_list, ImVec2 pos, ImU32 color, char const* text, float font_px) {
    draw_list->AddText(ImGui::GetFont(), font_px, pos, color, text);
}

std::string nullTerminated(std::string_view s) { return std::string(s); }

}  // namespace

void drawKeycaps(ImDrawList* draw_list, ImVec2 origin, float cap_px, float gap_px,
                 std::span<Keycap const> caps, bool show_key_names, ImU32 lit_color) {
    constexpr float k_label_font_px = 12.0f;
    constexpr float k_key_name_font_px = 9.0f;
    constexpr ImU32 k_unlit_fill = IM_COL32(40, 40, 40, 200);
    constexpr ImU32 k_border = IM_COL32(200, 200, 200, 255);
    constexpr ImU32 k_lit_text = IM_COL32(10, 10, 10, 255);
    constexpr ImU32 k_unlit_text = IM_COL32(200, 200, 200, 255);
    for (Keycap const& cap : caps) {
        ImVec2 const cell_origin(origin.x + static_cast<float>(cap.col) * (cap_px + gap_px),
                                 origin.y + static_cast<float>(cap.row) * (cap_px + gap_px));
        ImVec2 const cell_end(cell_origin.x + cap_px, cell_origin.y + cap_px);
        draw_list->AddRectFilled(cell_origin, cell_end, cap.lit ? lit_color : k_unlit_fill);
        draw_list->AddRect(cell_origin, cell_end, k_border);
        std::string const label = nullTerminated(cap.label);
        ImVec2 const label_size = calcTextSizeAt(label.c_str(), k_label_font_px);
        addTextAt(draw_list,
                  ImVec2(cell_origin.x + (cap_px - label_size.x) * 0.5f,
                         cell_origin.y + (cap_px - label_size.y) * 0.5f),
                  cap.lit ? k_lit_text : k_unlit_text, label.c_str(), k_label_font_px);
        if (show_key_names && !cap.key_name.empty()) {
            std::string const key_name = nullTerminated(cap.key_name);
            ImVec2 const key_name_size = calcTextSizeAt(key_name.c_str(), k_key_name_font_px);
            addTextAt(draw_list, ImVec2(cell_origin.x + 2.0f, cell_end.y - key_name_size.y - 1.0f),
                      cap.lit ? k_lit_text : k_unlit_text, key_name.c_str(), k_key_name_font_px);
        }
    }
}

std::vector<Keycap> keymapCaps(HudKeySet set, HudKeyLevels const& levels,
                               HudKeyLabels const& labels) {
    switch (set) {
        case HudKeySet::k_free:
            return {
                Keycap{"W", labels.move_forward, levels.move_forward, 0, 0},
                Keycap{"A", labels.move_left, levels.move_left, 1, 0},
                Keycap{"S", labels.move_back, levels.move_back, 2, 0},
                Keycap{"D", labels.move_right, levels.move_right, 3, 0},
                Keycap{"JUMP", labels.jump, levels.jump, 0, 1},
                Keycap{"SKI", labels.ski, levels.ski, 1, 1},
                Keycap{"JET", labels.jet, levels.jet, 2, 1},
                Keycap{"ATT", labels.attach, levels.attach, 3, 1},
            };
        case HudKeySet::k_slice:
            return {
                Keycap{"UP", labels.jump, levels.jump, 1, 0},
                Keycap{"LEFT", labels.move_left, levels.move_left, 0, 1},
                Keycap{"DOWN", labels.ski, levels.ski, 1, 1},
                Keycap{"RIGHT", labels.move_right, levels.move_right, 2, 1},
                Keycap{"JET", labels.jet, levels.jet, 3, 1},
            };
        case HudKeySet::k_auto:
            return keymapCaps(HudKeySet::k_free, levels, labels);
    }
    return {};
}

}  // namespace unbound::render
