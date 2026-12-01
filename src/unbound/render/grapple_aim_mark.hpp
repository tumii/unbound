/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

// The look of a grapple aim cast that would not attach: the line's translucency and the red X
// drawn at the cast's end, with the X's screen geometry. Pure, ImGui- and SDL-free.
namespace unbound::render {

/// \brief Alpha of a grapple aim line whose cast would not attach (engineering choice: half
///   translucent).
inline constexpr float k_grapple_aim_no_attach_alpha = 0.5f;
/// \todo ISSUE 26-11-30-12 Grapple aim: fixed red X, line enters from the top right in first person
/// \brief Half the side of the square the no-attach X's diagonals span, logical px.
inline constexpr float k_grapple_no_attach_mark_half_px = 9.0f;
/// \brief Line thickness of the no-attach X, logical px.
inline constexpr float k_grapple_no_attach_mark_thickness_px = 3.0f;
/// \brief Dark halo added on each side of the X's lines, logical px.
inline constexpr float k_grapple_no_attach_mark_halo_px = 1.0f;
/// \brief The X's colour, RGBA in [0, 1] (red).
inline constexpr std::array<float, 4> k_grapple_no_attach_mark_color{1.0f, 0.15f, 0.15f, 1.0f};

/// \brief One screen segment, pixels, y down.
struct MarkLine {
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

/// \brief The two diagonals of the no-attach X centred on (`cx`, `cy`): with
///   h = k_grapple_no_attach_mark_half_px, first (cx - h, cy - h) to (cx + h, cy + h), then
///   (cx - h, cy + h) to (cx + h, cy - h). Both pass through the centre at their midpoint and are
///   perpendicular. Any finite centre, on or off the viewport. Pure.
[[nodiscard]] constexpr std::array<MarkLine, 2> grappleNoAttachMarkLines(float cx, float cy) {
    float const h = k_grapple_no_attach_mark_half_px;
    return {MarkLine{cx - h, cy - h, cx + h, cy + h}, MarkLine{cx - h, cy + h, cx + h, cy - h}};
}

}  // namespace unbound::render
