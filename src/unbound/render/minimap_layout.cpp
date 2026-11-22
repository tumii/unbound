#include "src/unbound/render/minimap_layout.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound::render {

PlayBoundsMm minimapField(std::optional<PlayBoundsMm> const& play_field, double map_width_mm,
                          double map_depth_mm) {
    if (play_field.has_value()) return *play_field;
    return PlayBoundsMm{-map_width_mm / 2.0, map_width_mm / 2.0, -map_depth_mm / 2.0,
                        map_depth_mm / 2.0};
}

bool minimapRound(HudElement const& e, PlayBoundsMm const& field) {
    return e.range_m <= 0.0f && field.shape == PlayBoundsShape::k_circle;
}

OverviewView fitOverviewView(HudRect const& rect, PlayBoundsMm const& field, double range_m,
                             double center_x_mm, double center_y_mm) {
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
        PlayBoundsMm const box = boundsAabb(field);
        view.pixels_per_mm = std::min(static_cast<double>(rect.w) / (box.max_x_mm - box.min_x_mm),
                                      static_cast<double>(rect.h) / (box.max_y_mm - box.min_y_mm));
        view.center_x_mm = (box.min_x_mm + box.max_x_mm) / 2.0;
        view.center_y_mm = (box.min_y_mm + box.max_y_mm) / 2.0;
    }
    return view;
}

HudRect minimapDrawRect(HudElement const& e, float viewport_w, float viewport_h,
                        PlayBoundsMm const& field) {
    HudRect const r = resolveHudRect(e, viewport_w, viewport_h, 0.0f, 0.0f);
    if (e.range_m > 0.0f) return r;
    PlayBoundsMm const box = boundsAabb(field);
    double const field_w = box.max_x_mm - box.min_x_mm;
    double const field_d = box.max_y_mm - box.min_y_mm;
    bool const width_bound =
        static_cast<double>(r.w) / field_w <= static_cast<double>(r.h) / field_d;
    float const w =
        width_bound ? r.w : static_cast<float>(field_w * static_cast<double>(r.h) / field_d);
    float const h =
        width_bound ? static_cast<float>(field_d * static_cast<double>(r.w) / field_w) : r.h;
    HudElement placed = e;
    placed.width = 0.0f;
    placed.height = 0.0f;
    return resolveHudRect(placed, viewport_w, viewport_h, w, h);
}

std::vector<OverviewScreenPoint> minimapFieldOutline(OverviewView const& view,
                                                     PlayBoundsMm const& field) {
    std::vector<OverviewScreenPoint> outline;
    if (field.shape == PlayBoundsShape::k_circle) {
        outline.reserve(k_minimap_circle_segments);
        for (int i = 0; i < k_minimap_circle_segments; ++i) {
            double const angle = -2.0 * std::numbers::pi * static_cast<double>(i) /
                                 static_cast<double>(k_minimap_circle_segments);
            outline.push_back(
                overviewToScreen(view, field.center_x_mm + field.radius_mm * std::cos(angle),
                                 field.center_y_mm + field.radius_mm * std::sin(angle)));
        }
        return outline;
    }
    outline = {
        overviewToScreen(view, field.min_x_mm, field.max_y_mm),
        overviewToScreen(view, field.max_x_mm, field.max_y_mm),
        overviewToScreen(view, field.max_x_mm, field.min_y_mm),
        overviewToScreen(view, field.min_x_mm, field.min_y_mm),
    };
    return outline;
}

namespace {

/// \brief Twice the signed area of `polygon` in screen coordinates (the shoelace sum
///   `sum(x_i * y_(i+1) - x_(i+1) * y_i)`); positive for a screen-clockwise polygon.
double shoelaceSum(std::span<OverviewScreenPoint const> polygon) {
    double sum = 0.0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        OverviewScreenPoint const& a = polygon[i];
        OverviewScreenPoint const& b = polygon[(i + 1) % polygon.size()];
        sum += static_cast<double>(a.x) * static_cast<double>(b.y) -
               static_cast<double>(b.x) * static_cast<double>(a.y);
    }
    return sum;
}

/// \brief The cross product `(b - a) x (p - a)` in double precision.
double edgeSide(OverviewScreenPoint a, OverviewScreenPoint b, OverviewScreenPoint p) {
    return (static_cast<double>(b.x) - a.x) * (static_cast<double>(p.y) - a.y) -
           (static_cast<double>(b.y) - a.y) * (static_cast<double>(p.x) - a.x);
}

/// \brief Whether `a` and `b` are closer than the clip result's merge tolerance (1e-4).
bool nearlySame(OverviewScreenPoint a, OverviewScreenPoint b) {
    double const dx = static_cast<double>(a.x) - b.x;
    double const dy = static_cast<double>(a.y) - b.y;
    return dx * dx + dy * dy < 1e-8;
}

}  // namespace

std::vector<OverviewScreenPoint> clipConvexPolygon(std::span<OverviewScreenPoint const> subject,
                                                   std::span<OverviewScreenPoint const> clip) {
    if (subject.size() < 3 || clip.size() < 3) return {};
    double const clip_sign = shoelaceSum(clip) >= 0.0 ? 1.0 : -1.0;
    std::vector<OverviewScreenPoint> current(subject.begin(), subject.end());
    std::vector<OverviewScreenPoint> next;
    for (std::size_t e = 0; e < clip.size() && !current.empty(); ++e) {
        OverviewScreenPoint const a = clip[e];
        OverviewScreenPoint const b = clip[(e + 1) % clip.size()];
        next.clear();
        for (std::size_t i = 0; i < current.size(); ++i) {
            OverviewScreenPoint const p = current[i];
            OverviewScreenPoint const q = current[(i + 1) % current.size()];
            double const sp = clip_sign * edgeSide(a, b, p);
            double const sq = clip_sign * edgeSide(a, b, q);
            if (sp >= 0.0) next.push_back(p);
            if ((sp >= 0.0) != (sq >= 0.0)) {
                double const t = sp / (sp - sq);
                next.push_back(OverviewScreenPoint{
                    static_cast<float>(p.x + t * (static_cast<double>(q.x) - p.x)),
                    static_cast<float>(p.y + t * (static_cast<double>(q.y) - p.y))});
            }
        }
        current.swap(next);
    }
    std::vector<OverviewScreenPoint> merged;
    merged.reserve(current.size());
    for (OverviewScreenPoint const& p : current) {
        if (merged.empty() || !nearlySame(merged.back(), p)) merged.push_back(p);
    }
    while (merged.size() > 1 && nearlySame(merged.back(), merged.front())) merged.pop_back();
    if (merged.size() < 3 || std::abs(shoelaceSum(merged)) / 2.0 < 1e-6) return {};
    return merged;
}

bool minimapCellInsideField(PlayBoundsMm const& field, double x0_mm, double y0_mm, double x1_mm,
                            double y1_mm) {
    std::array<std::pair<double, double>, 4> const corners{
        {{x0_mm, y0_mm}, {x1_mm, y0_mm}, {x1_mm, y1_mm}, {x0_mm, y1_mm}}};
    if (field.shape == PlayBoundsShape::k_circle) {
        double const inradius =
            field.radius_mm *
            std::cos(std::numbers::pi / static_cast<double>(k_minimap_circle_segments));
        double const inradius_sq = inradius * inradius;
        return std::ranges::all_of(corners, [&](auto const& c) {
            double const dx = c.first - field.center_x_mm;
            double const dy = c.second - field.center_y_mm;
            return dx * dx + dy * dy <= inradius_sq;
        });
    }
    return std::ranges::all_of(
        corners, [&](auto const& c) { return boundsContain(field, c.first, c.second); });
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
