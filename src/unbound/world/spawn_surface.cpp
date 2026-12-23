/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/spawn_surface.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/structure_section.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

namespace {

// An admissible range of t (t = 0 bottom, 1 top); empty when hi < lo.
struct TaperRange {
    double lo = 0.0;
    double hi = 1.0;
};

// `range` narrowed by one side constraint `bottom_slack + t * inset_slack >= 0`, where
// bottom_slack is the point's distance inside the side at the bottom and inset_slack how fast
// that distance changes with t.
TaperRange narrowTaperRange(TaperRange range, double bottom_slack, double inset_slack) {
    if (inset_slack == 0.0) {
        if (bottom_slack < 0.0) range.hi = -1.0;
        return range;
    }
    double const t_edge = -bottom_slack / inset_slack;
    if (inset_slack > 0.0) {
        range.lo = std::max(range.lo, t_edge);
    } else {
        range.hi = std::min(range.hi, t_edge);
    }
    return range;
}

// Top z (mm) of a tapered box at local (lx, ly): the highest local height whose cross-section
// (boxSectionAt) still holds the point, or nullopt when no height in [-half_z, half_z] does.
std::optional<double> taperedBoxTopMm(StructurePrimitive const& s, double lx, double ly) {
    TaperRange range;
    range = narrowTaperRange(range, lx + s.half_x_mm, -s.top_inset_neg_x_mm);
    range = narrowTaperRange(range, s.half_x_mm - lx, -s.top_inset_pos_x_mm);
    range = narrowTaperRange(range, ly + s.half_y_mm, -s.top_inset_neg_y_mm);
    range = narrowTaperRange(range, s.half_y_mm - ly, -s.top_inset_pos_y_mm);
    if (range.hi < range.lo) return std::nullopt;
    if (range.hi >= 1.0) return s.center_z_mm + s.half_z_mm;
    return s.center_z_mm - s.half_z_mm + range.hi * 2.0 * s.half_z_mm;
}

// Whether sweep angle `phi` (0 at local -z, increasing toward local +x) lies within
// [start, start + sweep], ends included up to k_sweep_tolerance_rad.
bool angleInSweep(double phi, double start, double sweep) {
    constexpr double k_two_pi = 2.0 * std::numbers::pi;
    constexpr double k_sweep_tolerance_rad = 1e-9;
    double offset = std::fmod(phi - start, k_two_pi);
    if (offset < 0.0) offset += k_two_pi;
    return offset <= sweep + k_sweep_tolerance_rad || offset >= k_two_pi - k_sweep_tolerance_rad;
}

// Highest local z (relative to the axis, before the slope lift) of an arc's wall cross-section --
// the shell band [r_in, r_out] within the sweep -- on the vertical line at radial offset lx, or
// nullopt when the line misses it. The maximum lies on the band's boundary: a shell circle or a
// sweep-end ray, so those crossings are the only candidates.
std::optional<double> arcSectionTopMm(StructurePrimitive const& s, double lx) {
    double const thickness = std::max(0.0, s.thickness_mm);
    double const r_in = s.arc_concave ? s.radius_mm : std::max(0.0, s.radius_mm - thickness);
    double const r_out = s.arc_concave ? s.radius_mm + thickness : s.radius_mm;
    if (std::abs(lx) > r_out) return std::nullopt;
    double const outer_z = std::sqrt(r_out * r_out - lx * lx);
    if (s.sweep_rad >= 2.0 * std::numbers::pi - 1e-9) return outer_z;

    std::optional<double> best;
    auto const consider = [&](double z) { best = std::max(best.value_or(z), z); };
    auto const consider_on_circle = [&](double z) {
        if (angleInSweep(std::atan2(lx, -z), s.sweep_start_rad, s.sweep_rad)) consider(z);
    };
    consider_on_circle(outer_z);
    consider_on_circle(-outer_z);
    if (std::abs(lx) <= r_in) {
        double const inner_z = std::sqrt(r_in * r_in - lx * lx);
        consider_on_circle(inner_z);
        consider_on_circle(-inner_z);
    }
    for (double const end_rad : {s.sweep_start_rad, s.sweep_start_rad + s.sweep_rad}) {
        double const sin_end = std::sin(end_rad);
        if (std::abs(sin_end) < 1e-12) continue;
        double const r = lx / sin_end;
        if (r >= r_in && r <= r_out) consider(-r * std::cos(end_rad));
    }
    return best;
}

// Top z (mm) of `s`'s surface at world (x, y), or nullopt when the point lies
// outside its horizontal footprint. Local frame per the primitive convention:
// lx along the yawed local x (an arc's radial direction), ly along local y
// (an arc's extrusion axis).
std::optional<double> structureTopMm(StructurePrimitive const& s, double x_mm, double y_mm) {
    if (structureTilted(s)) {
        std::optional<ColumnSpan> const span = structureColumnSpan(s, x_mm, y_mm);
        if (!span) return std::nullopt;
        return span->top_mm;
    }
    double const cos_yaw = std::cos(s.yaw_rad);
    double const sin_yaw = std::sin(s.yaw_rad);
    double const dx = x_mm - s.center_x_mm;
    double const dy = y_mm - s.center_y_mm;
    double const lx = cos_yaw * dx + sin_yaw * dy;
    double const ly = -sin_yaw * dx + cos_yaw * dy;
    switch (s.kind) {
        case StructureKind::k_box:
            if (boxIsTapered(s)) return taperedBoxTopMm(s, lx, ly);
            if (std::abs(lx) > s.half_x_mm || std::abs(ly) > s.half_y_mm) return std::nullopt;
            return s.center_z_mm + s.half_z_mm;
        case StructureKind::k_wedge:
            // The top face slopes from -half_z at local -x to +half_z at +x.
            if (std::abs(lx) > s.half_x_mm || std::abs(ly) > s.half_y_mm || s.half_x_mm <= 0.0) {
                return std::nullopt;
            }
            return s.center_z_mm + s.half_z_mm * (lx / s.half_x_mm);
        case StructureKind::k_arc: {
            if (std::abs(ly) > 0.5 * s.length_mm) return std::nullopt;
            std::optional<double> const top = arcSectionTopMm(s, lx);
            if (!top) return std::nullopt;
            return s.center_z_mm + *top + s.slope * ly;
        }
        case StructureKind::k_frustum: {
            double const rho = std::sqrt(dx * dx + dy * dy);
            double const top_z_mm = s.center_z_mm + s.half_z_mm;
            if (rho <= s.top_radius_mm) return top_z_mm;
            if (rho > s.radius_mm) return std::nullopt;
            double const bottom_z_mm = s.center_z_mm - s.half_z_mm;
            return bottom_z_mm +
                   (s.radius_mm - rho) / (s.radius_mm - s.top_radius_mm) * 2.0 * s.half_z_mm;
        }
        case StructureKind::k_sphere: {
            double const rho_sq = dx * dx + dy * dy;
            if (rho_sq > s.radius_mm * s.radius_mm) return std::nullopt;
            return s.center_z_mm + std::sqrt(s.radius_mm * s.radius_mm - rho_sq);
        }
        case StructureKind::k_bend: {
            BendMeridian const m = bendMeridianAt(s, x_mm, y_mm);
            if (!m.in_range) return std::nullopt;
            std::optional<double> const top = arcSectionTopMm(s, m.s_mm);
            if (!top) return std::nullopt;
            return s.center_z_mm + *top;
        }
        case StructureKind::k_capsule: {
            std::optional<ColumnSpan> const span = structureColumnSpan(s, x_mm, y_mm);
            if (!span) return std::nullopt;
            return span->top_mm;
        }
    }
    return std::nullopt;
}

}  // namespace

MilliMeterF64 spawnSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm) {
    double const x = x_mm.numerical_value_in(mm);
    double const y = y_mm.numerical_value_in(mm);
    std::optional<ZSpanMm> band;
    for (SpawnZone const& zone : map.spawn_zones) {
        if (zone.z_span.has_value() && pointInOrOnPlanShape(map, zone.footprint, x, y)) {
            band = zone.z_span;
            break;
        }
    }
    std::uint32_t const spawn_layer = map.spawn_layer.value_or(0);
    MilliMeterF64 const layer_mm = spawn_layer == 0
                                       ? sampleGround(map, x_mm, y_mm).height_mm
                                       : layerSurfaceAt(map, spawn_layer, x_mm, y_mm).height_mm;
    double ground_mm = layer_mm.numerical_value_in(mm);
    for (SolidInterval const& run : solidIntervals(map, x_mm, y_mm)) {
        if (!run.upper.has_value()) continue;
        double const top_mm = run.upper->height_mm.numerical_value_in(mm);
        bool const below_top = ground_mm < top_mm - k_buried_tolerance_mm;
        bool const above_bottom =
            !run.lower.has_value() || run.lower->height_mm.numerical_value_in(mm) <= ground_mm;
        if (below_top && above_bottom) {
            ground_mm = top_mm;
            break;
        }
    }
    double best_mm = ground_mm;
    std::optional<double> best_in_band;
    auto const consider = [&](double candidate_mm) {
        best_mm = std::max(best_mm, candidate_mm);
        if (band.has_value() && band->min_mm <= candidate_mm && candidate_mm <= band->max_mm) {
            best_in_band = std::max(best_in_band.value_or(candidate_mm), candidate_mm);
        }
    };
    consider(ground_mm);
    auto const consider_top = [&](StructurePrimitive const& s) {
        if (std::optional<double> const top = structureTopMm(s, x, y)) consider(*top);
    };
    if (structureGridCovers(map.structure_grid, map.structures.size())) {
        thread_local std::vector<std::uint32_t> candidates;
        StructureBox const column{Vec3<double>{x, y, std::numeric_limits<double>::lowest()},
                                  Vec3<double>{x, y, std::numeric_limits<double>::max()}};
        structureGridCandidates(map.structure_grid, column, &candidates);
        for (std::uint32_t const i : candidates) consider_top(map.structures[i]);
    } else {
        for (StructurePrimitive const& s : map.structures) consider_top(s);
    }
    return best_in_band.value_or(best_mm) * mm;
}

}  // namespace unbound
