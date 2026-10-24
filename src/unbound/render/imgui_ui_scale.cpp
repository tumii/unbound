#include "src/unbound/render/imgui_ui_scale.hpp"

#include <imgui.h>

namespace unbound::render {

namespace {

/// \brief Size, in logical px, of the UI font.
constexpr float k_ui_font_px = 13.0f;

}  // namespace

void applyUiViewport(UiViewport const& ui) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(ui.width, ui.height);
    io.DisplayFramebufferScale = ImVec2(ui.scale, ui.scale);
}

void installUiFont() {
    ImFontConfig cfg;
    cfg.SizePixels = k_ui_font_px;
    ImGui::GetIO().Fonts->AddFontDefaultVector(&cfg);
    ImGui::GetStyle().FontSizeBase = k_ui_font_px;
}

}  // namespace unbound::render
