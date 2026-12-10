/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/crosshair_tilt.hpp"

#include <cmath>

#include "src/unbound/render/fov.hpp"

namespace unbound::render {

std::vector<CrosshairSegment> crosshairTiltMarks(HudPoint centre, float offset_y_px,
                                                 bool out_of_reach) {
    std::vector<CrosshairSegment> marks;
    if (std::fabs(offset_y_px) >= 1.0f) {
        marks.push_back({{centre.x, centre.y + offset_y_px}, centre});
    }
    if (out_of_reach) {
        float const x = k_crosshair_out_of_reach_px;
        marks.push_back({{centre.x - x, centre.y - x}, {centre.x + x, centre.y + x}});
        marks.push_back({{centre.x - x, centre.y + x}, {centre.x + x, centre.y - x}});
    } else {
        float const t = k_crosshair_centre_tick_px;
        marks.push_back({{centre.x - t, centre.y}, {centre.x + t, centre.y}});
    }
    return marks;
}

double crosshairReachDropPx(double crosshair_elevation_rad, double max_range_elevation_rad,
                            double camera_pitch_rad, double vertical_fov_rad,
                            double viewport_h_px) {
    return crosshairOffsetYPx(crosshair_elevation_rad - max_range_elevation_rad, camera_pitch_rad,
                              vertical_fov_rad, viewport_h_px) -
           crosshairOffsetYPx(crosshair_elevation_rad, camera_pitch_rad, vertical_fov_rad,
                              viewport_h_px);
}

}  // namespace unbound::render
