/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The map/spawn screen's zoom and pan state relative to its whole-map fit -- a dependency-free
// leaf shared by both 3D and 2D backends' map cameras (render/view_cameras.hpp's applyMapView,
// render/renderer.hpp's applyMapView) and by app/main.cpp's input handling. No render3d, no SDL.

namespace unbound::render {

// Kept separate from view_tuning.hpp's k_chase_dolly_step (equal by design, see
// map_view_test.cc) so this leaf carries no dependency on that header.
inline constexpr double k_map_zoom_step = 1.15;
inline constexpr double k_map_zoom_max = 8.0;

/// \brief Zoom and centre of a map screen relative to its whole-map fit.
struct MapViewState {
    double zoom = 1.0;         ///< 1 = the fit, k_map_zoom_max = closest
    double center_x_mm = 0.0;  ///< world point at the fit view's centre
    double center_y_mm = 0.0;
    friend bool operator==(MapViewState const&, MapViewState const&) = default;
};

/// \brief Applies `wheel_y` notches: `zoom = clamp(zoom * k_map_zoom_step^wheel_y, 1,
///   k_map_zoom_max)`; when the result is exactly 1 the centre snaps to (0, 0). Pure.
/// \detail wheel_y == 0 is a no-op. A fractional wheel_y (touchpad) is honoured as a fractional
///   power.
void zoomMapView(MapViewState* state, double wheel_y);

/// \brief Pans by a screen delta: `center_x -= dx_px / ppm`, `center_y += dy_px / ppm` with
///   `ppm = fit_pixels_per_mm * zoom` (north-up: screen down is world -y), then clamps
///   `|center_x| <= half_w_mm * (1 - 1 / zoom)` and `|center_y| <= half_d_mm * (1 - 1 / zoom)`.
/// \detail At zoom 1 the clamp is 0 on both axes, so panning is a no-op there. Pure.
/// \pre fit_pixels_per_mm > 0 && half_w_mm > 0 && half_d_mm > 0 && state->zoom >= 1.
void panMapView(MapViewState* state, double dx_px, double dy_px, double fit_pixels_per_mm,
                double half_w_mm, double half_d_mm);

}  // namespace unbound::render
