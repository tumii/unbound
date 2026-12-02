/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

namespace unbound {

/// \brief A straight RGBA colour in 0..1, the map's own vocabulary (world never sees a renderer
///   type).
struct LayerRgba {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
    [[nodiscard]] constexpr bool operator==(LayerRgba const&) const = default;
};

/// \brief How one heightmap layer is drawn by the 3D terrain pass: a fill blended over the height
///   palette by its alpha, the x/y grid and height-line colours whose alpha is the line strength,
///   and an optional fade toward `fade_color` with height.
/// \detail The defaults ARE today's terrain.frag constants (grid (0.5, 0.5, 0.6) at 0.20, height
///   lines (0.3, 0.3, 0.3) at 0.30, no fill), so an unstyled layer renders exactly as the shader's
///   built-in
///   constants do. `fill_color.a == 0` leaves the height palette untouched; `a == 1` replaces it.
///   Fade: at a fragment of height z (world mm), the unlit colour (fill and paints over the
///   palette) is mixed toward fade_color.rgb by fade_color.a * smoothstep(fade_start_mm,
///   fade_full_mm, z): nothing at or below fade_start_mm, fade_color.a at or above fade_full_mm.
///   fade_color.a == 0 (the default) draws no fade, whatever the two heights. A style with
///   fade_color.a > 0 has fade_start_mm < fade_full_mm, both finite (the manifest parse in
///   world/map_compile_lib enforces it on the stored float values).
///   Read by render only; the sim never sees it.
struct LayerStyle {
    LayerRgba fill_color{0.0f, 0.0f, 0.0f, 0.0f};
    LayerRgba grid_color{0.5f, 0.5f, 0.6f, 0.20f};
    LayerRgba height_line_color{0.3f, 0.3f, 0.3f, 0.30f};
    LayerRgba fade_color{1.0f, 1.0f, 1.0f, 0.0f};
    float fade_start_mm = 0.0f;
    float fade_full_mm = 0.0f;
    [[nodiscard]] constexpr bool operator==(LayerStyle const&) const = default;
};

}  // namespace unbound
