/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/imgui_ui_scale.hpp"

#include <imgui.h>

namespace unbound::render {

namespace {

/// \brief Size, in logical px, of the UI font.
constexpr float k_ui_font_px = 13.0f;

/// \brief Space characters the UI text uses (no-break, thin, narrow no-break) that the vector font
///   has no glyph for; each draws as a plain space.
constexpr ImWchar k_space_codepoints[] = {0x00A0, 0x2009, 0x202F};

}  // namespace

void applyUiViewport(UiViewport const& ui) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(ui.width, ui.height);
    io.DisplayFramebufferScale = ImVec2(ui.scale, ui.scale);
}

void installUiFont() {
    ImFontConfig cfg;
    cfg.SizePixels = k_ui_font_px;
    ImFont* const font = ImGui::GetIO().Fonts->AddFontDefaultVector(&cfg);
    for (ImWchar const space : k_space_codepoints) font->AddRemapChar(space, ' ');
    ImGui::GetStyle().FontSizeBase = k_ui_font_px;
}

}  // namespace unbound::render
