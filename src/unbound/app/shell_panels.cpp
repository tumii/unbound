/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/shell_panels.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/render/hud_row_geometry.hpp"
#include "src/unbound/render/keycaps.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/ui/funnel_keys.hpp"
#include "src/unbound/ui/role_counts.hpp"
#include "src/unbound/ui/voice_grid.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/team_palette.hpp"

namespace unbound::app {

void drawModalDim() {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("##modal_dim", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav);
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize,
                                              IM_COL32(0, 0, 0, 120));
    ImGui::End();
}

void drawConnectingBox(std::string const& host, std::uint16_t port, int window_width,
                       int window_height, ConnectProgress const& progress) {
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) * 0.5f, static_cast<float>(window_height) * 0.5f),
        ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::Begin("Connecting", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    std::string const title = connectBoxTitle(progress, host, port);
    ImGui::TextUnformatted(title.c_str());
    for (std::string const& line : connectHintLines(progress, port)) {
        ImGui::TextUnformatted(line.c_str());
    }
    ImGui::End();
}

void drawMapLoadBox(std::string const& title, std::vector<std::string> const& lines, float fraction,
                    int window_width, int window_height) {
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) * 0.5f, static_cast<float>(window_height) * 0.5f),
        ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::Begin("Loading map", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoInputs);
    ImGui::TextUnformatted(title.c_str());
    ImGui::ProgressBar(fraction, ImVec2(k_map_load_bar_width, 0.0f), "");
    for (std::string const& line : lines) {
        ImGui::TextUnformatted(line.c_str());
    }
    ImGui::End();
}

namespace {

/// \brief `c` as an ImGui packed colour.
ImU32 voiceColorU32(render::HudColor const& c) { return IM_COL32(c.r, c.g, c.b, c.a); }

/// \brief Opens the input-transparent, undecorated ImGui window `name` over `rect` with the
///   background and outline of `style`: style.fill when set, else the HUD panel plate
///   (k_hud_panel_bg_alpha); a style.border_px outline in style.border when border_px > 0, else
///   the default window border. The caller ends the window.
void beginVoiceBoxWindow(char const* name, render::HudRect rect,
                         render::VoiceBoxStyle const& style) {
    ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y), ImGuiCond_Always, ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h), ImGuiCond_Always);
    int colors = 0;
    int vars = 0;
    if (style.fill.has_value()) {
        ImGui::PushStyleColor(ImGuiCol_WindowBg, voiceColorU32(*style.fill));
        ++colors;
    } else {
        ImGui::SetNextWindowBgAlpha(k_hud_panel_bg_alpha);
    }
    if (style.border_px > 0.0f) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, style.border_px);
        ImGui::PushStyleColor(ImGuiCol_Border, voiceColorU32(style.border));
        ++vars;
        ++colors;
    }
    ImGui::Begin(name, nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::PopStyleColor(colors);
    ImGui::PopStyleVar(vars);
}

/// \brief The gap between two grid cells' text boxes, px.
constexpr float k_voice_cell_gap_px = 3.0f;
/// \brief The gap between two neighbouring cell backdrops in a row, px.
constexpr float k_voice_gutter_px = 2.0f;
/// \brief How much shorter than its grid row a cell's backdrop is, px: the dark line that parts
///   two grid rows, taken from the row's spare height so the rows keep their pitch.
constexpr float k_voice_row_gap_px = 1.0f;
/// \brief The gap between two entries of the extra row, px.
constexpr float k_voice_extra_gap_px = 12.0f;
/// \brief How far a cell's backdrop reaches left of the cell's text box, px.
constexpr float k_voice_cell_bleed_left_px = 1.0f;
/// \brief The codepoint of the mark that ends a cell's second line when text was dropped.
constexpr ImWchar k_voice_cut_codepoint = 0x2026;

/// \brief The end of the text line that starts at `line` and is at most `width` px wide at
///   `font_px`: the last space-bounded break that fits, but never before `min_end` and never
///   before the end of the first word (an over-wide word stays whole; the caller clips it).
char const* voiceLineEnd(ImFont* font, float font_px, char const* line, char const* end,
                         char const* min_end, float width) {
    char const* const word_end = std::find(std::max(line, min_end), end, ' ');
    return std::max(font->CalcWordWrapPosition(font_px, line, end, width), word_end);
}

/// \brief Draws [`begin`, `end`) at (`x`, `y`): the part before `key_end` in `key_color`, the
///   rest in `label_color`. Returns the x after the text.
float drawVoiceText(ImDrawList* draw_list, ImFont* font, float font_px, float x, float y,
                    ImU32 key_color, ImU32 label_color, char const* begin, char const* key_end,
                    char const* end) {
    char const* const split = std::clamp(key_end, begin, end);
    if (split > begin) {
        draw_list->AddText(font, font_px, ImVec2(x, y), key_color, begin, split);
        x += font->CalcTextSizeA(font_px, FLT_MAX, 0.0f, begin, split).x;
    }
    if (end > split) {
        draw_list->AddText(font, font_px, ImVec2(x, y), label_color, split, end);
        x += font->CalcTextSizeA(font_px, FLT_MAX, 0.0f, split, end).x;
    }
    return x;
}

/// \brief [`line`, `line_end`) shortened until it and `mark` together are at most `width` px
///   wide at `font_px`, with `mark` appended: cut back to the last whole space-bounded word, or
///   the last hyphen-ended part of a word (the hyphen kept), that fits, or by whole characters
///   when no such break fits. Trailing spaces are removed.
std::string voiceCutLine(ImFont* font, float font_px, char const* line, char const* line_end,
                         std::string_view mark, float width) {
    float const mark_w =
        font->CalcTextSizeA(font_px, FLT_MAX, 0.0f, mark.data(), mark.data() + mark.size()).x;
    char const* end = line_end;
    while (end > line &&
           (end[-1] == ' ' ||
            font->CalcTextSizeA(font_px, FLT_MAX, 0.0f, line, end).x + mark_w > width)) {
        --end;
    }
    if (end < line_end && *end != ' ') {
        char const* word_end = end;
        while (word_end > line && word_end[-1] != ' ' && word_end[-1] != '-') --word_end;
        while (word_end > line && word_end[-1] == ' ') --word_end;
        if (word_end > line) end = word_end;
    }
    return std::string(line, end) + std::string(mark);
}

}  // namespace

void drawVoiceMenu(ui::VoiceMenuView const& view, render::HudRect rect,
                   render::VoiceBoxStyle const& style) {
    beginVoiceBoxWindow("##voice_menu", rect, style);
    ImU32 const key_color = voiceColorU32(style.key);
    ImDrawList* const draw_list = ImGui::GetWindowDrawList();
    ImFont* const font = ImGui::GetFont();
    float const font_px = k_voice_menu_font_px;
    ImVec2 const pad = ImGui::GetStyle().WindowPadding;
    float const left = rect.x + pad.x;
    float const right = rect.x + rect.w - pad.x;
    float const bottom = rect.y + rect.h - pad.y;
    float const row_h = font_px + 3.0f;
    ImU32 const text_color = ImGui::GetColorU32(ImGuiCol_Text);
    float y = rect.y + pad.y;
    draw_list->PushClipRect(ImVec2(rect.x, rect.y), ImVec2(rect.x + rect.w, rect.y + rect.h), true);
    if (y + row_h <= bottom) {
        draw_list->PushClipRect(ImVec2(left, y), ImVec2(right, y + row_h), true);
        draw_list->AddText(font, font_px, ImVec2(left, y), text_color, view.title.c_str());
        draw_list->PopClipRect();
    }
    y += row_h;

    std::array<ui::VoiceMenuRow const*, ui::k_voice_grid_size> cells{};
    std::vector<ui::VoiceMenuRow const*> extra;
    for (ui::VoiceMenuRow const& row : view.rows) {
        if (std::optional<std::size_t> const index = ui::voiceGridIndex(row.letter)) {
            cells[*index] = &row;
        } else {
            extra.push_back(&row);
        }
    }
    float const columns = static_cast<float>(ui::k_voice_grid_columns);
    float const cell_w =
        std::floor((right - left - (columns - 1.0f) * k_voice_cell_gap_px) / columns);
    float const cell_h = 2.0f * row_h;
    float const scale = ImGui::GetIO().DisplayFramebufferScale.x;
    auto const device = [&](float logical) { return std::floor(logical * scale); };
    float const bleed_device = std::max(1.0f, std::floor(k_voice_cell_bleed_left_px * scale));
    float const gutter_device = std::max(1.0f, std::floor(k_voice_gutter_px * scale));
    float const row_gap_device = std::max(1.0f, std::floor(k_voice_row_gap_px * scale));
    float const grid_left = std::round(left);
    char const* const cut_mark =
        font->IsGlyphInFont(k_voice_cut_codepoint) ? "\xE2\x80\xA6" : "...";
    for (std::size_t i = 0; i < cells.size(); ++i) {
        std::size_t const column = i % ui::k_voice_grid_columns;
        if (column == 0 && i > 0) y += cell_h;
        if (y + cell_h > bottom) break;
        float const pitch = cell_w + k_voice_cell_gap_px;
        float const x = grid_left + static_cast<float>(column) * pitch;
        draw_list->AddRectFilled(
            ImVec2((device(x) - bleed_device) / scale, device(y) / scale),
            ImVec2((device(x + pitch) - bleed_device - gutter_device) / scale,
                   (device(y + cell_h) - row_gap_device) / scale),
            voiceColorU32(cells[i] != nullptr ? style.cell : style.empty_cell));
        if (cells[i] == nullptr) continue;
        std::string const text = "[" + cells[i]->key + "] " + cells[i]->label;
        char const* const text_end = text.data() + text.size();
        char const* const key_end = text.data() + cells[i]->key.size() + 2;
        char const* line = text.data();
        draw_list->PushClipRect(ImVec2(x, y), ImVec2(x + cell_w, y + cell_h), true);
        for (int n = 0; n < 2 && line < text_end; ++n) {
            char const* const line_end =
                voiceLineEnd(font, font_px, line, text_end, key_end, cell_w);
            char const* const next =
                std::find_if(line_end, text_end, [](char c) { return c != ' '; });
            float const line_y = y + static_cast<float>(n) * row_h + 1.0f;
            if (n == 1 && next < text_end) {
                std::string const cut =
                    voiceCutLine(font, font_px, line, line_end, cut_mark, cell_w);
                draw_list->AddText(font, font_px, ImVec2(x, line_y), text_color, cut.c_str());
            } else {
                drawVoiceText(draw_list, font, font_px, x, line_y, key_color, text_color, line,
                              key_end, line_end);
            }
            line = next;
        }
        draw_list->PopClipRect();
    }
    y += cell_h;

    if (!extra.empty() && y + row_h <= bottom) {
        draw_list->PushClipRect(ImVec2(left, y), ImVec2(right, y + row_h), true);
        float x = left;
        for (ui::VoiceMenuRow const* const row : extra) {
            std::string const text = "[" + row->key + "] " + row->label;
            char const* const key_end = text.data() + row->key.size() + 2;
            x = drawVoiceText(draw_list, font, font_px, x, y + 1.0f, key_color, text_color,
                              text.data(), key_end, text.data() + text.size()) +
                k_voice_extra_gap_px;
        }
        draw_list->PopClipRect();
    }
    draw_list->PopClipRect();
    ImGui::End();
}

namespace {

/// \brief The open cells' grey, the weapon rows' bar track.
constexpr ImU32 k_poll_track_color = IM_COL32(40, 40, 40, 200);
/// \brief The dividers between cells.
constexpr ImU32 k_poll_divider_color = IM_COL32(0, 0, 0, 200);
/// \brief A cell must be at least this wide for dividers to be drawn, px.
constexpr float k_poll_divider_min_cell_px = 4.0f;
/// \brief The marker's width and its overhang above and below the bar, px.
constexpr float k_poll_marker_px = 2.0f;
/// \brief The width a ready bar's team label takes left of its bar, px.
constexpr float k_poll_label_w_px = 48.0f;

/// \brief `color` as an ImGui colour.
ImU32 pollColor(SDL_FColor color) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(color.r, color.g, color.b, color.a));
}

/// \brief Draws `bar` into `draw_list` over the box at (`x`, `y`) of `w` x `h` px.
void drawPollBar(ImDrawList* draw_list, ui::PollBar const& bar, float x, float y, float w,
                 float h) {
    draw_list->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), k_poll_track_color);
    if (bar.cells == 0) return;
    float const cell_w = w / static_cast<float>(bar.cells);
    for (int i = 0; i < bar.cells; ++i) {
        float const x0 = x + cell_w * static_cast<float>(i);
        if (i < bar.left) {
            draw_list->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + cell_w, y + h),
                                     pollColor(k_banner_good_color));
        } else if (i >= bar.cells - bar.right) {
            draw_list->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + cell_w, y + h),
                                     pollColor(k_banner_bad_color));
        }
    }
    if (cell_w >= k_poll_divider_min_cell_px) {
        for (int i = 1; i < bar.cells; ++i) {
            float const xd = std::floor(x + cell_w * static_cast<float>(i));
            draw_list->AddRectFilled(ImVec2(xd, y), ImVec2(xd + 1.0f, y + h), k_poll_divider_color);
        }
    }
    float const xm = x + cell_w * static_cast<float>(bar.marker) - k_poll_marker_px / 2.0f;
    draw_list->AddRectFilled(ImVec2(xm, y - k_poll_marker_px),
                             ImVec2(xm + k_poll_marker_px, y + h + k_poll_marker_px),
                             IM_COL32(255, 255, 255, 255));
}

}  // namespace

// ISSUE 26-11-11-03 Poll panel: open cells barely differ from the panel; several states unstaged
void drawPollPanel(ui::PollPanelView const& view, render::HudRect rect,
                   render::VoiceBoxStyle const& style) {
    beginVoiceBoxWindow("##poll_panel", rect, style);
    ImDrawList* const draw_list = ImGui::GetWindowDrawList();
    ImFont* const font = ImGui::GetFont();
    float const font_px = render::k_hud_row_caption_font_px;
    ImVec2 const pad = ImGui::GetStyle().WindowPadding;
    float const left = rect.x + pad.x;
    float const right = rect.x + rect.w - pad.x;
    float const bottom = rect.y + rect.h - pad.y;
    float const row_h = font_px + 3.0f;
    ImU32 const text_color = ImGui::GetColorU32(ImGuiCol_Text);
    float y = rect.y + pad.y;
    auto const fits = [&](float h) { return y + h <= bottom; };
    auto const text_at = [&](float x, std::string const& text) {
        draw_list->AddText(font, font_px, ImVec2(x, y), text_color, text.c_str());
    };
    auto const text_right = [&](std::string const& text) {
        float const w = font->CalcTextSizeA(font_px, FLT_MAX, 0.0f, text.c_str()).x;
        text_at(right - w, text);
    };
    draw_list->PushClipRect(ImVec2(rect.x, rect.y), ImVec2(rect.x + rect.w, rect.y + rect.h), true);
    if (fits(row_h)) {
        text_at(left, view.title);
        if (!view.own.empty()) text_right(view.own);
        y += row_h;
    }
    char const* line = view.question.data();
    char const* const question_end = line + view.question.size();
    while (line < question_end && fits(row_h)) {
        char const* const word_end = std::find(line, question_end, ' ');
        char const* const line_end = std::max(
            font->CalcWordWrapPosition(font_px, line, question_end, right - left), word_end);
        draw_list->PushClipRect(ImVec2(left, y), ImVec2(right, y + row_h), true);
        draw_list->AddText(font, font_px, ImVec2(left, y), text_color, line, line_end);
        draw_list->PopClipRect();
        y += row_h;
        line = std::find_if(line_end, question_end, [](char c) { return c != ' '; });
    }
    float const bar_h = render::k_hud_row_bar_h_px;
    for (ui::PollBar const& bar : view.bars) {
        if (bar.label.empty()) {
            if (!fits(bar_h + 2.0f * k_poll_marker_px)) break;
            drawPollBar(draw_list, bar, left, y + k_poll_marker_px, right - left, bar_h);
            y += bar_h + 2.0f * k_poll_marker_px + 1.0f;
        } else {
            float const h = std::max(row_h, bar_h + 2.0f * k_poll_marker_px);
            if (!fits(h)) break;
            text_at(left, bar.label);
            drawPollBar(draw_list, bar, left + k_poll_label_w_px, y + (h - bar_h) / 2.0f,
                        right - left - k_poll_label_w_px, bar_h);
            y += h;
        }
    }
    if ((!view.counts.empty() || !view.time.empty()) && fits(row_h)) {
        text_at(left, view.counts);
        text_right(view.time);
        y += row_h;
    }
    if (!view.hint.empty() && fits(row_h)) {
        text_at(left, view.hint);
        y += row_h;
    }
    draw_list->PopClipRect();
    ImGui::End();
}

namespace {

/// \brief A collapsed panel's title size, as a multiple of the font size (the SPAWN NOW label's).
constexpr float k_panel_title_font_scale = 2.0f;
/// \brief The panels' backdrop alpha.
constexpr float k_funnel_panel_bg_alpha = 0.72f;
/// \brief The text colour on a glowing button.
constexpr ImVec4 k_glow_text{0.06f, 0.06f, 0.08f, 1.0f};
/// \brief The fill of a glowing button that is not a team button, and of a lit key cap.
constexpr ImVec4 k_glow_fill = render::k_keycap_glow_fill;
/// \brief The colour of a role count nobody holds: the refusal red.
constexpr ImU32 k_role_empty_color = IM_COL32(255, 80, 64, 255);
/// \brief The colour of a role count held by more than half the team.
constexpr ImU32 k_role_crowded_color = IM_COL32(255, 210, 64, 255);
/// \brief The nag border's thickness, px.
constexpr float k_nag_border_px = 3.0f;
/// \brief The flags every window of the column shares.
constexpr ImGuiWindowFlags k_funnel_window_flags =
    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
    ImGuiWindowFlags_NoScrollWithMouse;

/// \brief Places the next window on `rect`.
void placeNextWindow(ui::PanelRect const& rect) {
    ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h), ImGuiCond_Always);
}

/// \brief A button that glows in `glow_fill` when set: fill, hover and active take that colour,
///   the text k_glow_text. Returns whether it was clicked.
bool glowButton(char const* label, ImVec2 size, std::optional<ImVec4> glow_fill) {
    if (glow_fill.has_value()) {
        ImGui::PushStyleColor(ImGuiCol_Button, *glow_fill);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, *glow_fill);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, *glow_fill);
        ImGui::PushStyleColor(ImGuiCol_Text, k_glow_text);
    }
    bool const clicked = ImGui::Button(label, size);
    if (glow_fill.has_value()) ImGui::PopStyleColor(4);
    return clicked;
}

/// \brief k_glow_fill when `glowing`, else nullopt.
std::optional<ImVec4> plainGlow(bool glowing) {
    return glowing ? std::optional<ImVec4>(k_glow_fill) : std::nullopt;
}

/// \brief A key box showing `digit` followed by a glowButton labelled `label`, as one click target.
///   Returns whether the box or the button was clicked; sets `*hovered` (when non-null) to whether
///   either is hovered.
/// \detail The box is a square of side `size.y` at the cursor, drawn with render::drawKeycaps and
///   lit in `*glow_fill` (else unlit) when `glow_fill` is set; an InvisibleButton over it takes its
///   click. The button takes the rest of `size.x` after the box and the item spacing (at least 0).
bool keyedButton(char const* label, int digit, ImVec2 size, std::optional<ImVec4> glow_fill,
                 bool* hovered) {
    ImVec2 const origin = ImGui::GetCursorScreenPos();
    render::Keycap const cap{std::to_string(digit), {}, glow_fill.has_value(), 0, 0};
    render::drawKeycaps(
        ImGui::GetWindowDrawList(), ImVec2(std::round(origin.x), std::round(origin.y)), size.y,
        0.0f, std::span(&cap, 1), false,
        ImGui::ColorConvertFloat4ToU32(glow_fill.value_or(k_glow_fill)), ImGui::GetStyle().Alpha);
    bool const box_clicked = ImGui::InvisibleButton("##key", ImVec2(size.y, size.y));
    bool const box_hovered = ImGui::IsItemHovered();
    ImGui::SameLine();
    float const button_w = std::max(0.0f, size.x - size.y - ImGui::GetStyle().ItemSpacing.x);
    bool const button_clicked = glowButton(label, ImVec2(button_w, size.y), glow_fill);
    if (hovered != nullptr) *hovered = box_hovered || ImGui::IsItemHovered();
    return box_clicked || button_clicked;
}

/// \brief `team`'s effect colour, opaque.
ImVec4 teamGlowFill(ColorPalette const& palette, std::uint8_t team) {
    Color const effect = paletteTeam(palette, team).effect;
    return ImVec4(static_cast<float>(effect.r) / 255.0f, static_cast<float>(effect.g) / 255.0f,
                  static_cast<float>(effect.b) / 255.0f, 1.0f);
}

/// \brief Draws `title` centred in `rect` at k_panel_title_font_scale, in the current window's
///   text colour and style alpha.
void drawPanelTitle(char const* title, ui::PanelRect const& rect) {
    float const size = ImGui::GetFontSize() * k_panel_title_font_scale;
    ImVec2 const text_size =
        ImGui::GetFont()->CalcTextSizeA(size, std::numeric_limits<float>::max(), 0.0f, title);
    ImVec2 const position{rect.x + ((rect.w - text_size.x) * 0.5f),
                          rect.y + ((rect.h - text_size.y) * 0.5f)};
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), size, position,
                                        ImGui::GetColorU32(ImGuiCol_Text), title);
}

/// \brief The active team panel's contents; reports the hovered team through `hovered`.
void drawTeamPanelBody(FunnelColumnView const& view, FunnelColumnActions const& actions,
                       std::optional<std::uint8_t>* hovered) {
    ui::JoinFunnel const& funnel = view.funnel;
    float const inner_w = ImGui::GetContentRegionAvail().x;
    int const team_rows = funnel.team_count > 0 ? funnel.team_count : 1;
    for (int row = 0; row < team_rows; ++row) {
        std::uint8_t const team =
            funnel.team_count > 0 ? static_cast<std::uint8_t>(row + 1) : k_merc_team;
        std::string const label = teamDisplayName(team);
        bool const glowing = !funnel.watching && funnel.team == team;
        ImGui::PushID(team);
        bool team_hovered = false;
        bool const clicked = keyedButton(
            label.c_str(), ui::teamDigit(team, funnel.team_count),
            ImVec2(inner_w, ui::k_funnel_team_button_height_px),
            glowing ? std::optional<ImVec4>(teamGlowFill(*view.palette, team)) : std::nullopt,
            &team_hovered);
        if (team_hovered) *hovered = team;
        ImGui::PopID();
        if (clicked && actions.request_team) actions.request_team(team);
    }
    bool const teamed = funnel.team_count > 0;
    float const half_w = (inner_w - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (teamed) {
        ImGui::PushID("auto");
        bool const auto_clicked = keyedButton("AUTO", ui::k_auto_team_digit,
                                              ImVec2(half_w, ui::k_funnel_auto_spectate_height_px),
                                              plainGlow(funnel.auto_pending), nullptr);
        ImGui::PopID();
        if (auto_clicked && actions.request_auto_team) actions.request_auto_team();
        ImGui::SameLine();
    }
    std::string spectate_word(ui::spectateActionWord(*view.match));
    std::ranges::transform(spectate_word, spectate_word.begin(), [](unsigned char letter) {
        return static_cast<char>(std::toupper(letter));
    });
    ImGui::PushID("spectate");
    bool const spectate_clicked =
        keyedButton(spectate_word.c_str(), ui::k_spectate_digit,
                    ImVec2(teamed ? half_w : inner_w, ui::k_funnel_auto_spectate_height_px),
                    plainGlow(funnel.watching), nullptr);
    ImGui::PopID();
    if (spectate_clicked && actions.request_spectate) actions.request_spectate();
}

/// \brief Draws `label` over `count_text` centred in the rect `min`..`max` (the pair centred
///   vertically), in `color`; twice, one px apart horizontally, when `bold`.
void drawRoleLines(ImVec2 min, ImVec2 max, char const* label, char const* count_text, ImU32 color,
                   bool bold) {
    ImDrawList* const draw_list = ImGui::GetWindowDrawList();
    float const line_h = ImGui::GetFontSize();
    float const top = min.y + ((max.y - min.y - (2.0f * line_h)) * 0.5f);
    std::array<char const*, 2> const lines{label, count_text};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        float const x = min.x + ((max.x - min.x - ImGui::CalcTextSize(lines[i]).x) * 0.5f);
        ImVec2 const position(std::round(x), std::round(top + (static_cast<float>(i) * line_h)));
        draw_list->AddText(position, color, lines[i]);
        if (bold) draw_list->AddText(ImVec2(position.x + 1.0f, position.y), color, lines[i]);
    }
}

/// \brief The role step's contents in the active team panel: two rows of two half-width role
///   buttons, then AUTO/FLEX at full width, each behind a key box showing its ui::roleDigit; a
///   click on the box or the button calls request_role. Each named role button shows its label
///   over its count (view.role_counts) in the count's tone colour; AUTO/FLEX shows its label only.
void drawRolePanelBody(FunnelColumnView const& view, FunnelColumnActions const& actions) {
    float const inner_w = ImGui::GetContentRegionAvail().x;
    float const half_w = (inner_w - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    auto const role_button = [&](PlayerRole role, float width, float height, bool counted) {
        std::string const label(playerRoleLabel(role));
        ImGui::PushID(static_cast<int>(role));
        bool const clicked = keyedButton(counted ? "" : label.c_str(), ui::roleDigit(role),
                                         ImVec2(width, height), std::nullopt, nullptr);
        if (counted) {
            ui::RoleCount const& count = view.role_counts[static_cast<std::size_t>(role)];
            ui::RoleCountTone const tone = ui::roleCountTone(count);
            ImU32 color = ImGui::GetColorU32(ImGuiCol_Text);
            if (tone == ui::RoleCountTone::k_empty) color = k_role_empty_color;
            if (tone == ui::RoleCountTone::k_crowded) color = k_role_crowded_color;
            drawRoleLines(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), label.c_str(),
                          ui::roleCountText(count).c_str(), color,
                          tone == ui::RoleCountTone::k_empty);
        }
        ImGui::PopID();
        if (clicked && actions.request_role) actions.request_role(role);
    };
    role_button(PlayerRole::k_capper, half_w, ui::k_funnel_team_button_height_px, true);
    ImGui::SameLine();
    role_button(PlayerRole::k_offense, half_w, ui::k_funnel_team_button_height_px, true);
    role_button(PlayerRole::k_defense, half_w, ui::k_funnel_team_button_height_px, true);
    ImGui::SameLine();
    role_button(PlayerRole::k_on_flag, half_w, ui::k_funnel_team_button_height_px, true);
    role_button(PlayerRole::k_flex, inner_w, ui::k_funnel_auto_spectate_height_px, false);
}

/// \brief The active loadout panel's contents: nine rows and EDIT LOADOUTS.
void drawLoadoutPanelBody(FunnelColumnView const& view, FunnelColumnActions const& actions) {
    float const inner_w = ImGui::GetContentRegionAvail().x;
    float const spacing = ImGui::GetStyle().ItemSpacing.x;
    ui::LoadoutRowColumns const columns = ui::loadoutRowColumns(inner_w, spacing);
    for (int i = 1; i <= 9; ++i) {
        Loadout const loadout = loadoutFromConfig(*view.config, i);
        auto const suit_index = static_cast<std::size_t>(loadout.suit);
        std::string const label = loadoutName(*view.config, i);
        std::string const number = std::to_string(i);
        bool const glowing = view.funnel.loadout_confirmed && view.selected_loadout == i;
        ImGui::PushID(i);
        ImGui::BeginDisabled(!view.suit_open[suit_index] || !view.funnel.team.has_value());
        ImVec2 const row_origin = ImGui::GetCursorScreenPos();
        render::Keycap const cap{number, {}, glowing, 0, 0};
        render::drawKeycaps(
            ImGui::GetWindowDrawList(),
            ImVec2(std::round(row_origin.x + columns.key_x), std::round(row_origin.y)),
            columns.key_w, 0.0f, std::span(&cap, 1), false,
            ImGui::ColorConvertFloat4ToU32(k_glow_fill), ImGui::GetStyle().Alpha);
        bool const key_clicked = ImGui::InvisibleButton(
            "##key", ImVec2(columns.key_w, ui::k_funnel_loadout_row_height_px));
        ImGui::SameLine();
        bool const button_clicked =
            glowButton(label.c_str(), ImVec2(columns.button_w, ui::k_funnel_loadout_row_height_px),
                       plainGlow(glowing));
        ImVec2 const row_min = ImGui::GetItemRectMin();
        ImVec2 const row_max = ImGui::GetItemRectMax();
        float const text_y = row_min.y + ((row_max.y - row_min.y - ImGui::GetFontSize()) * 0.5f);
        char const letter[2] = {ui::suitLetter(loadout.suit), '\0'};
        float const letter_x =
            row_origin.x + columns.letter_x +
            ((ui::k_funnel_suit_letter_column_px - ImGui::CalcTextSize(letter).x) * 0.5f);
        std::string const readout = ui::suitCountText(view.suit_counts[suit_index]);
        float const readout_x = row_origin.x + columns.count_x + ui::k_funnel_suit_count_column_px -
                                ImGui::CalcTextSize(readout.c_str()).x;
        ImU32 const text_color = ImGui::GetColorU32(ImGuiCol_Text);
        ImDrawList* const draw_list = ImGui::GetWindowDrawList();
        draw_list->AddText(ImVec2(letter_x, text_y), text_color, letter);
        draw_list->AddText(ImVec2(readout_x, text_y), text_color, readout.c_str());
        ImGui::EndDisabled();
        ImGui::PopID();
        if ((key_clicked || button_clicked) && actions.choose_loadout) {
            actions.choose_loadout(i, loadout);
        }
    }
    std::string const edit_label = "EDIT LOADOUTS  (" + view.edit_key + ")";
    ImGui::BeginDisabled(!view.edit_loadouts_enabled);
    if (ImGui::Button(edit_label.c_str(), ImVec2(inner_w, ui::k_funnel_edit_loadouts_height_px)) &&
        actions.open_loadout_editor) {
        actions.open_loadout_editor();
    }
    ImGui::EndDisabled();
}

/// \brief The active spawn panel's contents: `text` centred, wrapped at the inner width.
void drawSpawnPanelBody(char const* text) {
    ImVec2 const avail = ImGui::GetContentRegionAvail();
    ImVec2 const start = ImGui::GetCursorPos();
    ImVec2 const block = ImGui::CalcTextSize(text, nullptr, false, avail.x);
    float const text_x = start.x + ((avail.x - block.x) * 0.5f);
    ImGui::SetCursorPos(ImVec2(text_x, start.y + ((avail.y - block.y) * 0.5f)));
    ImGui::PushTextWrapPos(text_x + block.x + 1.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
}

/// \brief Opens a column panel window at `rect` and `state`'s alpha and draws what its state asks
///   for; `body` draws an active panel's contents. Draws the nag border when `nagging`.
template <typename Body>
void drawColumnPanel(char const* window_name, char const* title, ui::PanelRect const& rect,
                     ui::PanelState state, bool nagging, FunnelColumnActions const& actions,
                     Body const& body) {
    placeNextWindow(rect);
    ImGui::SetNextWindowBgAlpha(k_funnel_panel_bg_alpha * ui::panelAlpha(state));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ui::panelAlpha(state));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ImVec2(ui::k_funnel_panel_padding_px, ui::k_funnel_panel_padding_px));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                        ImVec2(ImGui::GetStyle().ItemSpacing.x, ui::k_funnel_row_gap_px));
    ImGuiWindowFlags const flags =
        k_funnel_window_flags |
        (state == ui::PanelState::k_locked ? ImGuiWindowFlags_NoInputs : ImGuiWindowFlags_None);
    ImGui::Begin(window_name, nullptr, flags);
    if (state == ui::PanelState::k_active) {
        body();
    } else {
        drawPanelTitle(title, rect);
    }
    if (state == ui::PanelState::k_done) {
        ImGui::SetCursorScreenPos(ImVec2(rect.x, rect.y));
        if (ImGui::InvisibleButton("##reopen", ImVec2(rect.w, rect.h)) && actions.open_team_panel) {
            actions.open_team_panel();
        }
    }
    ImGui::PopStyleVar(3);
    if (nagging) {
        float const inset = k_nag_border_px * 0.5f;
        ImDrawList* const draw_list = ImGui::GetWindowDrawList();
        ImVec2 const rect_min{rect.x, rect.y};
        ImVec2 const rect_max{rect.x + rect.w, rect.y + rect.h};
        ImVec4 const nag_color{k_banner_alert_color.r, k_banner_alert_color.g,
                               k_banner_alert_color.b, k_banner_alert_color.a};
        draw_list->PushClipRect(rect_min, rect_max, false);
        draw_list->AddRect(ImVec2(rect_min.x + inset, rect_min.y + inset),
                           ImVec2(rect_max.x - inset, rect_max.y - inset),
                           ImGui::ColorConvertFloat4ToU32(nag_color), 0.0f, 0, k_nag_border_px);
        draw_list->PopClipRect();
    }
    ImGui::End();
}

}  // namespace

// ISSUE 26-12-19-01 2D backend: stray tick marks in the loadout panel at 1920x1080
void drawFunnelColumn(FunnelColumnView const& view, FunnelColumnActions const& actions) {
    bool const nag_shows = view.nag_panel.has_value() && !view.nag_blink_on;
    auto const nagging = [&](ui::FunnelPanelId panel) {
        return nag_shows && *view.nag_panel == panel;
    };

    std::optional<std::uint8_t> hovered;
    drawColumnPanel("##funnel_team", ui::k_team_panel_title, view.layout.team, view.panels.team,
                    nagging(ui::FunnelPanelId::k_team), actions, [&] {
                        if (view.panels.role_step) {
                            drawRolePanelBody(view, actions);
                        } else {
                            drawTeamPanelBody(view, actions, &hovered);
                        }
                    });
    if (actions.hovered_team) actions.hovered_team(hovered);

    if (!view.panels.scoreboard_over_lower) {
        drawColumnPanel("##funnel_loadout", ui::k_loadout_panel_title, view.layout.loadout,
                        view.panels.loadout, nagging(ui::FunnelPanelId::k_loadout), actions,
                        [&] { drawLoadoutPanelBody(view, actions); });
        drawColumnPanel("##funnel_spawn", ui::k_spawn_panel_title, view.layout.spawn,
                        view.panels.spawn, nagging(ui::FunnelPanelId::k_spawn), actions,
                        [&] { drawSpawnPanelBody(view.spawn_text); });
    }

    placeNextWindow(view.layout.settings);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("##funnel_settings", nullptr,
                 k_funnel_window_flags | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    if (ImGui::Button("Settings", ImVec2(view.layout.settings.w, view.layout.settings.h)) &&
        actions.open_settings) {
        actions.open_settings();
    }
    ImGui::End();
}

namespace {

/// \brief The body wrap width of a tutorial popup, px.
constexpr float k_tutorial_popup_wrap_px = 520.0f;

/// \brief `channel` (0..1) as a 0..255 integer, rounded.
int byteChannel(float channel) {
    return static_cast<int>(std::lround(std::clamp(channel, 0.0f, 1.0f) * 255.0f));
}

/// \brief Whether Enter (either Enter key) was pressed this frame.
bool enterPressed() {
    return ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
           ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
}

/// \brief Positions the next window at the centre of the viewport, pivot at its own centre.
void centreNextWindow(int window_width, int window_height) {
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) * 0.5f, static_cast<float>(window_height) * 0.5f),
        ImGuiCond_Always, ImVec2(0.5f, 0.5f));
}

}  // namespace

std::optional<tutorial::NameDialogResult> drawTutorialNameDialog(NameDialogState* state,
                                                                 int window_width,
                                                                 int window_height) {
    centreNextWindow(window_width, window_height);
    ImGui::Begin("WELCOME", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    ImGui::TextUnformatted("WELCOME");
    ImGui::Separator();
    ImGui::TextUnformatted("What should we call you?");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputText("##tutorial_name", state->name.data(), state->name.size());
    if (ImGui::RadioButton("Male", state->gender == Gender::k_male)) state->gender = Gender::k_male;
    ImGui::SameLine();
    if (ImGui::RadioButton("Female", state->gender == Gender::k_female)) {
        state->gender = Gender::k_female;
    }
    ImGui::SameLine();
    ImGui::TextUnformatted("Gender");
    ImGui::ColorEdit3("Suit colour", state->suit_rgb.data());
    ImGui::ColorEdit3("Effect colour", state->effect_rgb.data());
    bool const valid = ui::tutorialNameFromInput(state->name.data()).has_value();
    ImGui::BeginDisabled(!valid);
    bool const start_clicked = ImGui::Button("Start");
    ImGui::EndDisabled();
    bool const confirmed = valid && (start_clicked || enterPressed());
    ImGui::End();
    if (!confirmed) return std::nullopt;
    return tutorial::NameDialogResult{
        std::string(state->name.data()),
        {byteChannel(state->suit_rgb[0]), byteChannel(state->suit_rgb[1]),
         byteChannel(state->suit_rgb[2])},
        {byteChannel(state->effect_rgb[0]), byteChannel(state->effect_rgb[1]),
         byteChannel(state->effect_rgb[2])},
        state->gender};
}

TutorialPopupChoice drawTutorialPopup(ui::TutorialPopup const& popup, bool dismissible,
                                      int window_width, int window_height) {
    centreNextWindow(window_width, window_height);
    ImGui::Begin("##tutorial_popup", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    ImGui::TextUnformatted(popup.title.c_str());
    ImGui::Separator();
    ImGui::PushTextWrapPos(k_tutorial_popup_wrap_px);
    ImGui::TextUnformatted(popup.body.c_str());
    ImGui::PopTextWrapPos();
    ImGui::BeginDisabled(!dismissible);
    bool quit_clicked = false;
    bool dismiss_clicked = false;
    if (ui::tutorialPopupOffersQuit(popup.kind)) {
        dismiss_clicked = ImGui::Button("Roam on");
        ImGui::SameLine();
        quit_clicked = ImGui::Button("Quit");
    } else {
        dismiss_clicked = ImGui::Button("Got it");
    }
    ImGui::EndDisabled();
    ImGui::End();
    if (!dismissible) return TutorialPopupChoice::k_none;
    if (quit_clicked) return TutorialPopupChoice::k_quit;
    if (dismiss_clicked || enterPressed()) return TutorialPopupChoice::k_dismiss;
    return TutorialPopupChoice::k_none;
}

void drawCentredText(std::string const& text, float font_scale, float centre_x, float centre_y,
                     ImU32 color) {
    float const size = ImGui::GetFontSize() * font_scale;
    ImVec2 const text_size = ImGui::GetFont()->CalcTextSizeA(
        size, std::numeric_limits<float>::max(), 0.0f, text.c_str());
    ImVec2 const position{centre_x - (text_size.x * 0.5f), centre_y - (text_size.y * 0.5f)};
    ImGui::GetForegroundDrawList()->AddText(ImGui::GetFont(), size, position, color, text.c_str());
}

void drawKillCamLabel(std::string const& label) {
    constexpr float k_killcam_label_top_fraction = 0.18f;
    constexpr ImU32 k_killcam_label_color = IM_COL32(255, 80, 64, 255);
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    float const size = ImGui::GetFontSize() * k_killcam_label_font_scale;
    drawCentredText(
        label, k_killcam_label_font_scale, viewport->Pos.x + (viewport->Size.x * 0.5f),
        viewport->Pos.y + (viewport->Size.y * k_killcam_label_top_fraction) + (size * 0.5f),
        k_killcam_label_color);
}

}  // namespace unbound::app
