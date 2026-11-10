#include "src/unbound/render/minimap_layout.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"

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

HudRect minimapDrawRect(HudElement const& e, float viewport_w, float viewport_h,
                        double map_width_mm, double map_depth_mm) {
    HudRect const r = resolveHudRect(e, viewport_w, viewport_h, 0.0f, 0.0f);
    if (e.range_m > 0.0f) return r;
    bool const width_bound =
        static_cast<double>(r.w) / map_width_mm <= static_cast<double>(r.h) / map_depth_mm;
    float const w =
        width_bound ? r.w
                    : static_cast<float>(map_width_mm * static_cast<double>(r.h) / map_depth_mm);
    float const h = width_bound
                        ? static_cast<float>(map_depth_mm * static_cast<double>(r.w) / map_width_mm)
                        : r.h;
    HudElement placed = e;
    placed.width = 0.0f;
    placed.height = 0.0f;
    return resolveHudRect(placed, viewport_w, viewport_h, w, h);
}

OverviewScreenPoint overviewToScreen(OverviewView const& view, double x_mm, double y_mm) {
    float const cx = view.left + view.width / 2.0f;
    float const cy = view.top + view.height / 2.0f;
    return OverviewScreenPoint{
        cx + static_cast<float>((x_mm - view.center_x_mm) * view.pixels_per_mm),
        cy - static_cast<float>((y_mm - view.center_y_mm) * view.pixels_per_mm),
    };
}

float overviewSymbolScale(OverviewView const& view) {
    float const limiting = std::min(view.width, view.height);
    return std::clamp(limiting / k_overview_reference_px, k_overview_symbol_scale_min,
                      k_overview_symbol_scale_max);
}

float overviewAgentRadiusPx(suit::SuitType suit, OverviewView const& view, float font_size_px) {
    float const floor_px = k_overview_em_per_font * font_size_px * 0.5f;
    float const true_scale_px =
        static_cast<float>(toMillimetersF64(suit::describe(suit).radius) * view.pixels_per_mm);
    return std::max(floor_px, true_scale_px);
}

std::pair<double, double> minimapHeadingDirection(OverviewAgent const& agent,
                                                  std::optional<double> viewer_heading_yaw) {
    if (viewer_heading_yaw.has_value()) {
        return {std::cos(*viewer_heading_yaw), std::sin(*viewer_heading_yaw)};
    }
    return {static_cast<double>(agent.heading_milli_x) / 1000.0,
            static_cast<double>(agent.heading_milli_y) / 1000.0};
}

std::array<MinimapFovRay, 2> minimapFovRays(double heading_x, double heading_y,
                                            double horizontal_fov_deg, float inner_radius_px,
                                            float outer_radius_px) {
    double const half_rad = horizontal_fov_deg * std::numbers::pi / 360.0;
    auto const edge = [&](double rotation_rad) {
        double const c = std::cos(rotation_rad);
        double const sn = std::sin(rotation_rad);
        double const wx = heading_x * c - heading_y * sn;
        double const wy = heading_x * sn + heading_y * c;
        double const sx = wx;
        double const sy = -wy;
        return MinimapFovRay{OverviewScreenPoint{static_cast<float>(sx * inner_radius_px),
                                                 static_cast<float>(sy * inner_radius_px)},
                             OverviewScreenPoint{static_cast<float>(sx * outer_radius_px),
                                                 static_cast<float>(sy * outer_radius_px)}};
    };
    return {edge(half_rad), edge(-half_rad)};
}

FovAlpha minimapFovAlpha(double radius_fraction) {
    float const f = static_cast<float>(std::clamp(radius_fraction, 0.0, 1.0));
    return FovAlpha{1.0f - (1.0f - k_fov_ray_far_alpha) * f, k_fov_fill_near_alpha * (1.0f - f)};
}

OverviewSuitGlyph overviewSuitGlyph(suit::SuitType suit, float radius_px, float scale) {
    OverviewSuitGlyph glyph;
    switch (suit) {
        case suit::SuitType::k_light: {
            float const min_dot_r = k_overview_light_dot_min_px / (k_overview_glyph_extent * 0.5f);
            float const dot_r = std::max(radius_px, min_dot_r);
            glyph.has_dot = true;
            glyph.dot_radius_px = k_overview_glyph_extent * dot_r * 0.5f;
            glyph.segment_count = 0;
            glyph.disc_radius_px = dot_r;
            break;
        }
        case suit::SuitType::k_medium: {
            float const r = std::max(radius_px, k_overview_glyph_min_px);
            float const e = k_overview_glyph_extent * r;
            float const thickness =
                std::max(k_overview_glyph_line_px * scale, k_overview_glyph_min_bar_thickness_px);
            glyph.segment_count = 1;
            glyph.segments[0] = OverviewGlyphSegment{
                OverviewScreenPoint{0.0f, -e},
                OverviewScreenPoint{0.0f, e},
                thickness,
            };
            glyph.disc_radius_px = r;
            break;
        }
        case suit::SuitType::k_heavy: {
            float const r = std::max(radius_px, k_overview_glyph_min_px);
            float const e = k_overview_glyph_extent * r;
            float const thickness =
                std::max(k_overview_heavy_bar_px * scale, k_overview_glyph_min_bar_thickness_px);
            float const o = std::max(k_overview_heavy_bar_offset * r,
                                     (thickness + k_overview_glyph_min_bar_gap_px) * 0.5f);
            glyph.segment_count = 2;
            glyph.segments[0] = OverviewGlyphSegment{
                OverviewScreenPoint{-e, -o},
                OverviewScreenPoint{e, -o},
                thickness,
            };
            glyph.segments[1] = OverviewGlyphSegment{
                OverviewScreenPoint{-e, o},
                OverviewScreenPoint{e, o},
                thickness,
            };
            glyph.disc_radius_px = std::max(r, o + thickness * 0.5f);
            break;
        }
        case suit::SuitType::k_count:
            break;
    }
    glyph.disc_grown = glyph.disc_radius_px > radius_px;
    return glyph;
}

float overviewGlyphRingPx(OverviewSuitGlyph const& glyph, float ring_px, float scale) {
    return glyph.disc_grown ? k_overview_glyph_min_ring_px : ring_px * scale;
}

OverviewFlagSymbol overviewFlagSymbol(OverviewScreenPoint base, float height_px) {
    OverviewFlagSymbol symbol;
    symbol.pole_base = base;
    symbol.pole_top = OverviewScreenPoint{base.x, base.y - height_px};
    symbol.pennant = {
        symbol.pole_top,
        OverviewScreenPoint{symbol.pole_top.x + 0.75f * height_px,
                            symbol.pole_top.y + 0.25f * height_px},
        OverviewScreenPoint{symbol.pole_top.x, symbol.pole_top.y + 0.5f * height_px},
    };
    return symbol;
}

std::optional<double> minimapViewerHeadingYaw(std::optional<double> own_heading_yaw,
                                              std::optional<std::uint16_t> followed_view_yaw) {
    if (own_heading_yaw.has_value()) return own_heading_yaw;
    if (followed_view_yaw.has_value()) return yawFromQuantum(*followed_view_yaw);
    return std::nullopt;
}

}  // namespace unbound::render
