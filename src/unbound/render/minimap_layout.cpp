/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

namespace {

/// \brief The view-centre coordinate on one axis: the AABB's midpoint when a window of half-size
///   `half` does not fit inside `[lo, hi]`, else `viewer` clamped so the window stays inside.
double clampedAxisCenter(double lo, double hi, double half, double viewer) {
    if (lo + half >= hi - half) return (lo + hi) / 2.0;
    return std::clamp(viewer, lo + half, hi - half);
}

}  // namespace

MinimapFrame minimapFrame(HudElement const& e, float viewport_w, float viewport_h,
                          PlayBoundsMm const& field, std::optional<MinimapViewer> const& viewer) {
    HudRect const r = resolveHudRect(e, viewport_w, viewport_h, 0.0f, 0.0f);
    PlayBoundsMm const box = boundsAabb(field);
    double const field_w = box.max_x_mm - box.min_x_mm;
    double const field_d = box.max_y_mm - box.min_y_mm;
    double const n = static_cast<double>(e.range_m) * 1000.0;
    MinimapFrame frame;
    if (e.heading_up && viewer.has_value() && viewer->heading_yaw.has_value()) {
        frame.rect = r;
        frame.view.rotation_rad = std::numbers::pi / 2.0 - *viewer->heading_yaw;
        frame.view.center_x_mm = viewer->x_mm;
        frame.view.center_y_mm = viewer->y_mm;
        frame.view.pixels_per_mm = static_cast<double>(std::min(r.w, r.h)) /
                                   (2.0 * std::min(n, std::max(field_w, field_d) / 2.0));
    } else {
        bool const width_bound =
            static_cast<double>(r.w) / field_w <= static_cast<double>(r.h) / field_d;
        float const w =
            width_bound ? r.w : static_cast<float>(field_w * static_cast<double>(r.h) / field_d);
        float const h =
            width_bound ? static_cast<float>(field_d * static_cast<double>(r.w) / field_w) : r.h;
        HudElement placed = e;
        placed.width = 0.0f;
        placed.height = 0.0f;
        frame.rect = resolveHudRect(placed, viewport_w, viewport_h, w, h);
        double const fit = std::min(static_cast<double>(frame.rect.w) / field_w,
                                    static_cast<double>(frame.rect.h) / field_d);
        frame.view.pixels_per_mm = fit;
        frame.view.center_x_mm = (box.min_x_mm + box.max_x_mm) / 2.0;
        frame.view.center_y_mm = (box.min_y_mm + box.max_y_mm) / 2.0;
        if (viewer.has_value()) {
            double const ppm = std::max(
                fit, static_cast<double>(std::min(frame.rect.w, frame.rect.h)) / (2.0 * n));
            frame.view.pixels_per_mm = ppm;
            frame.view.center_x_mm =
                clampedAxisCenter(box.min_x_mm, box.max_x_mm,
                                  static_cast<double>(frame.rect.w) / (2.0 * ppm), viewer->x_mm);
            frame.view.center_y_mm =
                clampedAxisCenter(box.min_y_mm, box.max_y_mm,
                                  static_cast<double>(frame.rect.h) / (2.0 * ppm), viewer->y_mm);
        }
        frame.round = field.shape == PlayBoundsShape::k_circle && frame.view.pixels_per_mm == fit;
    }
    frame.view.left = frame.rect.x;
    frame.view.top = frame.rect.y;
    frame.view.width = frame.rect.w;
    frame.view.height = frame.rect.h;
    return frame;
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

namespace {

/// \brief World offset (x, y) turned by `rotation_rad` (counter-clockwise), before the y flip.
std::pair<double, double> rotateOffset(double rotation_rad, double x, double y) {
    if (rotation_rad == 0.0) return {x, y};
    double const c = std::cos(rotation_rad);
    double const sn = std::sin(rotation_rad);
    return {x * c - y * sn, x * sn + y * c};
}

}  // namespace

OverviewScreenPoint overviewToScreen(OverviewView const& view, double x_mm, double y_mm) {
    float const cx = view.left + view.width / 2.0f;
    float const cy = view.top + view.height / 2.0f;
    auto const [rx, ry] =
        rotateOffset(view.rotation_rad, x_mm - view.center_x_mm, y_mm - view.center_y_mm);
    return OverviewScreenPoint{
        cx + static_cast<float>(rx * view.pixels_per_mm),
        cy - static_cast<float>(ry * view.pixels_per_mm),
    };
}

OverviewScreenPoint overviewDirectionToScreen(OverviewView const& view, double x, double y) {
    auto const [rx, ry] = rotateOffset(view.rotation_rad, x, y);
    return OverviewScreenPoint{static_cast<float>(rx), static_cast<float>(-ry)};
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

OverviewSymbolShape overviewSymbolShape(suit::SuitType suit, bool sparse) {
    if (sparse) return OverviewSymbolShape::k_ring;
    switch (suit) {
        case suit::SuitType::k_light:
            return OverviewSymbolShape::k_triangle;
        case suit::SuitType::k_heavy:
            return OverviewSymbolShape::k_rounded_square;
        case suit::SuitType::k_medium:
        case suit::SuitType::k_count:
            break;
    }
    return OverviewSymbolShape::k_disc;
}

std::vector<OverviewScreenPoint> overviewSymbolOutline(OverviewSymbolShape shape, float radius_px,
                                                       OverviewScreenPoint forward) {
    std::vector<OverviewScreenPoint> outline;
    double const r = static_cast<double>(radius_px);
    switch (shape) {
        case OverviewSymbolShape::k_disc:
        case OverviewSymbolShape::k_ring: {
            outline.reserve(k_overview_symbol_circle_segments);
            for (int i = 0; i < k_overview_symbol_circle_segments; ++i) {
                double const a = 2.0 * std::numbers::pi * static_cast<double>(i) /
                                 static_cast<double>(k_overview_symbol_circle_segments);
                outline.push_back(OverviewScreenPoint{static_cast<float>(r * std::cos(a)),
                                                      static_cast<float>(r * std::sin(a))});
            }
            break;
        }
        case OverviewSymbolShape::k_rounded_square: {
            double const c = static_cast<double>(k_overview_square_corner_fraction) * r;
            double const inner = r - c;
            std::array<std::pair<double, double>, 4> const corners{
                {{inner, inner}, {-inner, inner}, {-inner, -inner}, {inner, -inner}}};
            outline.reserve(4 * (k_overview_square_corner_segments + 1));
            for (std::size_t k = 0; k < corners.size(); ++k) {
                double const start = std::numbers::pi / 2.0 * static_cast<double>(k);
                for (int i = 0; i <= k_overview_square_corner_segments; ++i) {
                    double const a =
                        start + std::numbers::pi / 2.0 * static_cast<double>(i) /
                                    static_cast<double>(k_overview_square_corner_segments);
                    outline.push_back(OverviewScreenPoint{
                        static_cast<float>(corners[k].first + c * std::cos(a)),
                        static_cast<float>(corners[k].second + c * std::sin(a))});
                }
            }
            break;
        }
        case OverviewSymbolShape::k_triangle: {
            double fx = static_cast<double>(forward.x);
            double fy = static_cast<double>(forward.y);
            double const length = std::hypot(fx, fy);
            if (length > 0.0) {
                fx /= length;
                fy /= length;
            } else {
                fx = 0.0;
                fy = -1.0;
            }
            double const px = -fy;
            double const py = fx;
            outline = {
                OverviewScreenPoint{static_cast<float>(fx * r), static_cast<float>(fy * r)},
                OverviewScreenPoint{static_cast<float>((-fx + px) * r),
                                    static_cast<float>((-fy + py) * r)},
                OverviewScreenPoint{static_cast<float>((-fx - px) * r),
                                    static_cast<float>((-fy - py) * r)},
            };
            break;
        }
    }
    return outline;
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

bool spotPingActive(std::int64_t age_ns) { return age_ns >= 0 && age_ns < k_spot_ping_duration_ns; }

float spotPingRadiusPx(std::int64_t age_ns, double pixels_per_mm, float symbol_radius_px) {
    double const f = std::clamp(
        static_cast<double>(age_ns) / static_cast<double>(k_spot_ping_duration_ns), 0.0, 1.0);
    double const ring = k_spot_ping_radius_mm * (1.0 - f) * pixels_per_mm;
    return std::max(symbol_radius_px, static_cast<float>(ring));
}

bool spotPingPulseOn(std::int64_t age_ns) {
    return spotPingActive(age_ns) &&
           age_ns % k_spot_ping_pulse_period_ns < k_spot_ping_pulse_period_ns / 2;
}

std::optional<OverviewScreenSegment> clipSegmentToConvexPolygon(
    OverviewScreenPoint a, OverviewScreenPoint b, std::span<OverviewScreenPoint const> clip) {
    constexpr double k_tolerance_px = 1e-4;
    std::size_t const count = clip.size();
    if (count < 3) return std::nullopt;
    double twice_area = 0.0;
    for (std::size_t i = 0; i < count; ++i) {
        OverviewScreenPoint const& p = clip[i];
        OverviewScreenPoint const& q = clip[(i + 1) % count];
        twice_area += static_cast<double>(p.x) * q.y - static_cast<double>(q.x) * p.y;
    }
    double const winding = twice_area >= 0.0 ? 1.0 : -1.0;
    double t0 = 0.0;
    double t1 = 1.0;
    for (std::size_t i = 0; i < count; ++i) {
        OverviewScreenPoint const& p = clip[i];
        OverviewScreenPoint const& q = clip[(i + 1) % count];
        double const ex = static_cast<double>(q.x) - p.x;
        double const ey = static_cast<double>(q.y) - p.y;
        double const length = std::hypot(ex, ey);
        if (length <= 0.0) continue;
        double const nx = -ey * winding / length;
        double const ny = ex * winding / length;
        double const d0 =
            nx * (static_cast<double>(a.x) - p.x) + ny * (static_cast<double>(a.y) - p.y);
        double const d1 =
            nx * (static_cast<double>(b.x) - p.x) + ny * (static_cast<double>(b.y) - p.y);
        if (d0 == d1) {
            if (d0 < -k_tolerance_px) return std::nullopt;
            continue;
        }
        double const t = (-k_tolerance_px - d0) / (d1 - d0);
        if (d1 > d0) {
            t0 = std::max(t0, t);
        } else {
            t1 = std::min(t1, t);
        }
        if (t0 > t1) return std::nullopt;
    }
    auto const at = [&](double t) {
        return OverviewScreenPoint{static_cast<float>(a.x + t * (static_cast<double>(b.x) - a.x)),
                                   static_cast<float>(a.y + t * (static_cast<double>(b.y) - a.y))};
    };
    return OverviewScreenSegment{t0 <= 0.0 ? a : at(t0), t1 >= 1.0 ? b : at(t1)};
}

}  // namespace unbound::render
