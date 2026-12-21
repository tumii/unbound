/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/overview/overview_structure_levels.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

namespace {

/// \brief The least and greatest sin(theta) over theta in [start, start + sweep].
/// \detail -1 and 1 for a sweep of 2 pi or more; otherwise the extremes over both ends and every
///   odd multiple of pi / 2 inside the range.
std::array<double, 2> sinRange(double start, double sweep) {
    constexpr double k_pi = std::numbers::pi;
    if (sweep >= 2.0 * k_pi) return {-1.0, 1.0};
    double const end = start + sweep;
    double lo = std::min(std::sin(start), std::sin(end));
    double hi = std::max(std::sin(start), std::sin(end));
    for (double k = std::ceil((start - k_pi / 2.0) / k_pi); k_pi / 2.0 + k * k_pi <= end;
         k += 1.0) {
        double const v = std::sin(k_pi / 2.0 + k * k_pi);
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    return {lo, hi};
}

/// \brief The point at distance r in direction a from (cx, cy).
FootprintPoint polar(double cx, double cy, double r, double a) {
    return {.x_mm = cx + r * std::cos(a), .y_mm = cy + r * std::sin(a)};
}

}  // namespace

std::vector<std::array<FootprintPoint, 4>> overviewQuads(StructurePrimitive const& s) {
    if (s.kind != StructureKind::k_bend || s.bend_radius_mm <= 0.0) {
        return {structureFootprint(s).corners};
    }
    double const rho_a = s.arc_concave ? s.radius_mm : s.radius_mm - s.thickness_mm;
    double const rho_b = s.arc_concave ? s.radius_mm + s.thickness_mm : s.radius_mm;
    auto const [m, big_m] = sinRange(s.sweep_start_rad, s.sweep_rad);
    double const inner = std::max(0.0, s.bend_radius_mm + std::min(rho_a * m, rho_b * m));
    double const outer = s.bend_radius_mm + std::max(rho_a * big_m, rho_b * big_m);
    auto const n =
        static_cast<int>(std::max(1.0, std::ceil(s.bend_rad / (std::numbers::pi / 18.0))));
    double const d = s.bend_rad / n;
    double const outer_far = outer / std::cos(d / 2.0);
    std::vector<std::array<FootprintPoint, 4>> quads;
    quads.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        double const a0 = s.yaw_rad + i * d;
        double const a1 = s.yaw_rad + (i + 1) * d;
        double const cx = s.center_x_mm;
        double const cy = s.center_y_mm;
        quads.push_back({polar(cx, cy, inner, a0), polar(cx, cy, outer_far, a0),
                         polar(cx, cy, outer_far, a1), polar(cx, cy, inner, a1)});
    }
    return quads;
}

OverviewStructures const& OverviewStructureLevels::at(std::uint32_t level) const {
    static OverviewStructures const k_empty;
    return level < levels.size() ? levels[level] : k_empty;
}

// ISSUE 26-12-21-11 The cave minimap's four wall bars run across the bowl to the centre mark
OverviewStructureLevels buildOverviewStructureLevels(GameMap const& map,
                                                     std::span<std::uint32_t const> level_layers) {
    OverviewStructureLevels result;
    result.levels.resize(level_layers.size());
    for (StructurePrimitive const& structure : map.structures) {
        StructureFootprint const footprint = structureFootprint(structure);
        GroundSample const ground =
            sampleGround(map, structure.center_x_mm * mm, structure.center_y_mm * mm);
        if (footprint.top_z_mm < ground.height_mm.numerical_value_in(mm)) continue;

        LayerRgba const fill = structure.style.fill_color;
        LayerRgba const rim = {fill.r * k_overview_structure_rim_darken,
                               fill.g * k_overview_structure_rim_darken,
                               fill.b * k_overview_structure_rim_darken, 1.0f};
        for (std::array<FootprintPoint, 4> const& quad : overviewQuads(structure)) {
            double cx = 0.0;
            double cy = 0.0;
            for (FootprintPoint const& p : quad) {
                cx += p.x_mm / 4.0;
                cy += p.y_mm / 4.0;
            }
            std::size_t level = 0;
            for (std::size_t k = level_layers.size(); k-- > 0;) {
                LayerSurface const surface = layerSurfaceAt(map, level_layers[k], cx * mm, cy * mm);
                if (surface.height_mm.numerical_value_in(mm) <= footprint.top_z_mm) {
                    level = k;
                    break;
                }
            }
            result.levels[level].push_back({.corners = quad, .fill = fill, .rim = rim});
        }
    }
    return result;
}

}  // namespace unbound
