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
///   palette by its alpha, and the x/y grid and height-line colours whose alpha is the line
///   strength.
/// \detail The defaults ARE today's terrain.frag constants (grid (0.5, 0.5, 0.6) at 0.20, height
///   lines (0.3, 0.3, 0.3) at 0.30, no fill), so an unstyled layer renders exactly as the shader's
///   built-in
///   constants do. `fill_color.a == 0` leaves the height palette untouched; `a == 1` replaces it.
///   Read by render only; the sim never sees it.
struct LayerStyle {
    LayerRgba fill_color{0.0f, 0.0f, 0.0f, 0.0f};
    LayerRgba grid_color{0.5f, 0.5f, 0.6f, 0.20f};
    LayerRgba height_line_color{0.3f, 0.3f, 0.3f, 0.30f};
    [[nodiscard]] constexpr bool operator==(LayerStyle const&) const = default;
};

}  // namespace unbound
