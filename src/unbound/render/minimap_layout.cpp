#include "src/unbound/render/minimap_layout.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace unbound::render {

OverviewView fitOverviewView(HudRect const& rect, double map_width_mm, double map_depth_mm,
                             double range_m, double center_x_mm, double center_y_mm) {
    OverviewView view;
    view.left = rect.x;
    view.top = rect.y;
    view.width = rect.w;
    view.height = rect.h;
    if (range_m > 0.0) {
        view.pixels_per_mm = static_cast<double>(rect.w) / (range_m * 1000.0);
        view.center_x_mm = center_x_mm;
        view.center_y_mm = center_y_mm;
    } else {
        view.pixels_per_mm = std::min(static_cast<double>(rect.w) / map_width_mm,
                                      static_cast<double>(rect.h) / map_depth_mm);
        view.center_x_mm = 0.0;
        view.center_y_mm = 0.0;
    }
    return view;
}

OverviewScreenPoint overviewToScreen(OverviewView const& view, double x_mm, double y_mm) {
    float const cx = view.left + view.width / 2.0f;
    float const cy = view.top + view.height / 2.0f;
    return OverviewScreenPoint{
        cx + static_cast<float>((x_mm - view.center_x_mm) * view.pixels_per_mm),
        cy + static_cast<float>((y_mm - view.center_y_mm) * view.pixels_per_mm),
    };
}

float overviewSymbolScale(OverviewView const& view) {
    float const limiting = std::min(view.width, view.height);
    return std::clamp(limiting / k_overview_reference_px, k_overview_symbol_scale_min,
                      k_overview_symbol_scale_max);
}

float overviewSuitRadiusPx(SuitType suit, float symbol_scale) {
    return k_overview_suit_radius_px[static_cast<std::size_t>(suit)] * symbol_scale;
}

std::pair<double, double> minimapHeadingDirection(OverviewAgent const& agent,
                                                  std::optional<double> viewer_heading_yaw) {
    if (viewer_heading_yaw.has_value()) {
        return {std::cos(*viewer_heading_yaw), -std::sin(*viewer_heading_yaw)};
    }
    return {static_cast<double>(agent.heading_milli_x) / 1000.0,
            static_cast<double>(agent.heading_milli_y) / 1000.0};
}

}  // namespace unbound::render
