/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/ui_scale.hpp"

// The ImGui side of the one UI scale: points each frame at the logical viewport and installs the
// scalable font that stays crisp at every scale.
namespace unbound::render {

/// \brief Points the coming ImGui frame at `ui`: `io.DisplaySize = {ui.width, ui.height}`,
///   `io.DisplayFramebufferScale = {ui.scale, ui.scale}`. ImGui then lays out in logical px,
///   bakes fonts at `ui.scale` and the renderer backends scale geometry to the drawable.
/// \pre An ImGui context exists; called after the platform backend's NewFrame (which overwrites
///   both fields) and before ImGui::NewFrame; ui.scale > 0.
void applyUiViewport(UiViewport const& ui);

/// \brief Makes ImGui's scalable default font (AddFontDefaultVector, 13 px) the context's font
///   and sets `style.FontSizeBase` to 13, so `ImGui::GetFontSize()` is 13 logical px. The
///   no-break, thin and narrow no-break spaces (U+00A0, U+2009, U+202F), which the font lacks,
///   draw as a plain space instead of the fallback glyph.
/// \pre An ImGui context exists, no font was added and no frame has started.
void installUiFont();

}  // namespace unbound::render
