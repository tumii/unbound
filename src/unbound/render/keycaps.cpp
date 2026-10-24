#include "src/unbound/render/keycaps.hpp"

#include <algorithm>
#include <array>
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

// A handful of common scancode/mouse-button names (config/game_config.hpp's Binding values, see
// app/binding_resolve.cpp and app/config_menu.cpp's mouseButtonName) run wide even at 9 px --
// short-formed here before falling back to character truncation, so the everyday case (a mouse
// button or a modifier-qualified key) reads as a recognisable abbreviation rather than "Mo...".
struct ShortForm {
    std::string_view full;
    std::string_view short_form;
};
constexpr std::array<ShortForm, 11> k_short_forms = {{
    {"Mouse Left", "LMB"},
    {"Mouse Right", "RMB"},
    {"Mouse Middle", "MMB"},
    {"Mouse X1", "MX1"},
    {"Mouse X2", "MX2"},
    {"Left Ctrl", "LCtrl"},
    {"Right Ctrl", "RCtrl"},
    {"Left Shift", "LShift"},
    {"Right Shift", "RShift"},
    {"Left Alt", "LAlt"},
    {"Right Alt", "RAlt"},
}};

std::string_view shortKeyName(std::string_view name) {
    for (ShortForm const& form : k_short_forms) {
        if (form.full == name) return form.short_form;
    }
    return name;
}

/// \brief The font size `text` draws at within `max_width_px`: `font_px` when it fits there,
///   otherwise the size that makes it exactly `max_width_px` wide, never below `min_font_px`.
float fittedFontPx(std::string_view text, float max_width_px, float font_px, float min_font_px) {
    float const width = calcTextSizeAt(nullTerminated(text).c_str(), font_px).x;
    if (width <= max_width_px || width <= 0.0f) return font_px;
    return std::max(min_font_px, font_px * max_width_px / width);
}

// `text` if it already fits within `max_width_px` at `font_px`; otherwise the longest prefix of
// `text` with a trailing "..." that does fit; empty when not even "..." fits.
std::string fitTextToWidth(std::string_view text, float max_width_px, float font_px) {
    std::string full = nullTerminated(text);
    if (calcTextSizeAt(full.c_str(), font_px).x <= max_width_px) return full;
    constexpr std::string_view k_ellipsis = "...";
    if (calcTextSizeAt(std::string(k_ellipsis).c_str(), font_px).x > max_width_px) return {};
    for (std::size_t n = full.size(); n > 0; --n) {
        std::string candidate = full.substr(0, n) + std::string(k_ellipsis);
        if (calcTextSizeAt(candidate.c_str(), font_px).x <= max_width_px) return candidate;
    }
    return std::string(k_ellipsis);
}

}  // namespace

void drawKeycaps(ImDrawList* draw_list, ImVec2 origin, float cap_px, float gap_px,
                 float group_gap_px, std::span<Keycap const> caps, bool show_key_names,
                 ImU32 lit_color) {
    constexpr float k_label_font_px = 12.0f;
    constexpr float k_label_min_font_px = 9.0f;
    constexpr float k_key_name_font_px = 9.0f;
    constexpr float k_key_name_min_font_px = 7.0f;
    // The centred label's own margin -- generous fitTextToWidth headroom so a common 5-character
    // bound-key name ("Right", "Space", "Shift") stays whole at cap_px ~= 36 px (the 5-column
    // free-set re-sort's own shrunk cap): NOT the tag's margin below, which needs to be bigger.
    constexpr float k_label_margin_px = 2.0f;
    // The lower-left key-name tag's own margin: bigger than the label's, because a tag drawn
    // flush at only 2 px from the cell's own left edge clips the first glyph's own left-side
    // bearing against the cell's clip rect (e.g. "JET" reading as ")ET").
    constexpr float k_tag_margin_px = 4.0f;
    constexpr ImU32 k_unlit_fill = IM_COL32(40, 40, 40, 200);
    constexpr ImU32 k_border = IM_COL32(200, 200, 200, 255);
    constexpr ImU32 k_lit_text = IM_COL32(10, 10, 10, 255);
    constexpr ImU32 k_unlit_text = IM_COL32(200, 200, 200, 255);
    float const max_label_width_px = cap_px - 2.0f * k_label_margin_px;
    float const max_tag_width_px = cap_px - 2.0f * k_tag_margin_px;
    for (Keycap const& cap : caps) {
        ImVec2 const cell_origin(origin.x + static_cast<float>(cap.col) * (cap_px + gap_px) +
                                     static_cast<float>(cap.group) * group_gap_px,
                                 origin.y + static_cast<float>(cap.row) * (cap_px + gap_px));
        ImVec2 const cell_end(cell_origin.x + cap_px, cell_origin.y + cap_px);
        draw_list->AddRectFilled(cell_origin, cell_end, cap.lit ? lit_color : k_unlit_fill);
        draw_list->AddRect(cell_origin, cell_end, k_border);
        ImU32 const text_color = cap.lit ? k_lit_text : k_unlit_text;
        draw_list->PushClipRect(cell_origin, cell_end, true);
        std::string_view const short_label = shortKeyName(cap.label);
        float const label_font_px =
            fittedFontPx(short_label, max_label_width_px, k_label_font_px, k_label_min_font_px);
        std::string const label = fitTextToWidth(short_label, max_label_width_px, label_font_px);
        if (!label.empty()) {
            ImVec2 const label_size = calcTextSizeAt(label.c_str(), label_font_px);
            addTextAt(draw_list,
                      ImVec2(cell_origin.x + (cap_px - label_size.x) * 0.5f,
                             cell_origin.y + (cap_px - label_size.y) * 0.5f),
                      text_color, label.c_str(), label_font_px);
        }
        if (show_key_names && !cap.key_name.empty()) {
            std::string_view const short_name = shortKeyName(cap.key_name);
            float const key_name_font_px = fittedFontPx(short_name, max_tag_width_px,
                                                        k_key_name_font_px, k_key_name_min_font_px);
            std::string const key_name =
                fitTextToWidth(short_name, max_tag_width_px, key_name_font_px);
            if (!key_name.empty()) {
                ImVec2 const key_name_size = calcTextSizeAt(key_name.c_str(), key_name_font_px);
                addTextAt(
                    draw_list,
                    ImVec2(cell_origin.x + k_tag_margin_px, cell_end.y - key_name_size.y - 1.0f),
                    text_color, key_name.c_str(), key_name_font_px);
            }
        }
        draw_list->PopClipRect();
    }
}

std::vector<Keycap> keymapCaps(HudKeySet set, HudKeyLevels const& levels,
                               HudKeyLabels const& labels) {
    switch (set) {
        case HudKeySet::k_free:
            return {
                Keycap{labels.jump, "UP", levels.jump, 0, 0, 0},
                Keycap{labels.ski, "DOWN", levels.ski, 0, 1, 0},
                Keycap{labels.move_left, "LEFT", levels.move_left, 1, 1, 1},
                Keycap{labels.move_forward, "FWD", levels.move_forward, 2, 0, 1},
                Keycap{labels.move_back, "BACK", levels.move_back, 2, 1, 1},
                Keycap{labels.move_right, "RIGHT", levels.move_right, 3, 1, 1},
                Keycap{labels.jet, "JET", levels.jet, 4, 0, 2},
                Keycap{labels.attach, "ATT", levels.attach, 4, 1, 2},
            };
        case HudKeySet::k_slice:
            return {
                Keycap{"UP", labels.jump, levels.jump, 1, 0, 0},
                Keycap{"LEFT", labels.move_left, levels.move_left, 0, 1, 0},
                Keycap{"DOWN", labels.ski, levels.ski, 1, 1, 0},
                Keycap{"RIGHT", labels.move_right, levels.move_right, 2, 1, 0},
                Keycap{"JET", labels.jet, levels.jet, 3, 1, 1},
            };
        case HudKeySet::k_auto:
            return keymapCaps(HudKeySet::k_free, levels, labels);
    }
    return {};
}

}  // namespace unbound::render
