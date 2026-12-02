/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/map_view.hpp"

#include <algorithm>
#include <cmath>

namespace unbound::render {

void zoomMapView(MapViewState* state, double wheel_y) {
    if (wheel_y == 0.0) return;
    state->zoom = std::clamp(state->zoom * std::pow(k_map_zoom_step, wheel_y), 1.0, k_map_zoom_max);
    if (state->zoom == 1.0) {
        state->center_x_mm = 0.0;
        state->center_y_mm = 0.0;
    }
}

void panMapView(MapViewState* state, double dx_px, double dy_px, double fit_pixels_per_mm,
                double half_w_mm, double half_d_mm) {
    double const ppm = fit_pixels_per_mm * state->zoom;
    state->center_x_mm -= dx_px / ppm;
    state->center_y_mm += dy_px / ppm;

    double const clamp_x = half_w_mm * (1.0 - 1.0 / state->zoom);
    double const clamp_y = half_d_mm * (1.0 - 1.0 / state->zoom);
    state->center_x_mm = std::clamp(state->center_x_mm, -clamp_x, clamp_x);
    state->center_y_mm = std::clamp(state->center_y_mm, -clamp_y, clamp_y);
}

}  // namespace unbound::render
