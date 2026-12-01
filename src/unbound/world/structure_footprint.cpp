/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_footprint.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>

#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/structure_frame.hpp"

namespace unbound {

namespace {

std::array<FootprintPoint, 4> rotatedRect(double center_x_mm, double center_y_mm,
                                          BoxSectionMm const& local, double yaw_rad) {
    double const cos_yaw = std::cos(yaw_rad);
    double const sin_yaw = std::sin(yaw_rad);
    auto const to_world = [&](double local_x, double local_y) -> FootprintPoint {
        return {center_x_mm + cos_yaw * local_x - sin_yaw * local_y,
                center_y_mm + sin_yaw * local_x + cos_yaw * local_y};
    };
    return {to_world(local.max_x_mm, local.max_y_mm), to_world(local.min_x_mm, local.max_y_mm),
            to_world(local.min_x_mm, local.min_y_mm), to_world(local.max_x_mm, local.min_y_mm)};
}

std::array<FootprintPoint, 4> rotatedRect(double center_x_mm, double center_y_mm, double half_x_mm,
                                          double half_y_mm, double yaw_rad) {
    return rotatedRect(center_x_mm, center_y_mm,
                       BoxSectionMm{.min_x_mm = -half_x_mm,
                                    .max_x_mm = half_x_mm,
                                    .min_y_mm = -half_y_mm,
                                    .max_y_mm = half_y_mm},
                       yaw_rad);
}

BoxSectionMm boxPlanExtent(StructurePrimitive const& s) {
    return {.min_x_mm = -s.half_x_mm + std::min(0.0, s.top_inset_neg_x_mm),
            .max_x_mm = s.half_x_mm - std::min(0.0, s.top_inset_pos_x_mm),
            .min_y_mm = -s.half_y_mm + std::min(0.0, s.top_inset_neg_y_mm),
            .max_y_mm = s.half_y_mm - std::min(0.0, s.top_inset_pos_y_mm)};
}

bool piWithinSweep(double sweep_start_rad, double sweep_rad) {
    constexpr double k_two_pi = 2.0 * std::numbers::pi;
    if (sweep_rad >= k_two_pi - 1e-9) return true;
    double d = std::fmod(std::numbers::pi - sweep_start_rad, k_two_pi);
    if (d < 0.0) d += k_two_pi;
    return d <= sweep_rad + 1e-9;
}

double arcTopZOffset(double sweep_start_rad, double sweep_rad) {
    double top = std::max(-std::cos(sweep_start_rad), -std::cos(sweep_start_rad + sweep_rad));
    if (piWithinSweep(sweep_start_rad, sweep_rad)) {
        top = std::max(top, -std::cos(std::numbers::pi));
    }
    return top;
}

/// \brief The bounding rectangle, in the bend's yaw frame, of the plan-view sector its tube
///   covers: radii [R - r_out, R + r_out] (a bowl: [0, r_out]) over the revolution range on the
///   section's side.
BoxSectionMm bendPlanExtent(StructurePrimitive const& s, double r_out) {
    constexpr double k_quarter = 0.5 * std::numbers::pi;
    double const a0 = bendSectionSide(s) > 0.0 ? 0.0 : std::numbers::pi;
    double const a1 = a0 + s.bend_rad;
    double const r_in = s.bend_radius_mm > 0.0 ? std::max(0.0, s.bend_radius_mm - r_out) : 0.0;
    double const r_outer = s.bend_radius_mm + r_out;
    BoxSectionMm box{.min_x_mm = std::numeric_limits<double>::max(),
                     .max_x_mm = std::numeric_limits<double>::lowest(),
                     .min_y_mm = std::numeric_limits<double>::max(),
                     .max_y_mm = std::numeric_limits<double>::lowest()};
    auto const include = [&](double r, double a) {
        double const x = r * std::cos(a);
        double const y = r * std::sin(a);
        box = {.min_x_mm = std::min(box.min_x_mm, x),
               .max_x_mm = std::max(box.max_x_mm, x),
               .min_y_mm = std::min(box.min_y_mm, y),
               .max_y_mm = std::max(box.max_y_mm, y)};
    };
    for (double const a : {a0, a1}) {
        include(r_in, a);
        include(r_outer, a);
    }
    for (double k = std::ceil(a0 / k_quarter); k * k_quarter <= a1; k += 1.0) {
        include(r_outer, k * k_quarter);
    }
    return box;
}

/// \brief The footprint of a tilted box or wedge: the yaw-frame rectangle around its world
///   corners' plan positions, topped by their greatest world z.
StructureFootprint tiltedFootprint(StructurePrimitive const& s) {
    double const cos_yaw = std::cos(s.yaw_rad);
    double const sin_yaw = std::sin(s.yaw_rad);
    StructureCorners const corners = structureCorners(s);
    BoxSectionMm extent{.min_x_mm = std::numeric_limits<double>::max(),
                        .max_x_mm = std::numeric_limits<double>::lowest(),
                        .min_y_mm = std::numeric_limits<double>::max(),
                        .max_y_mm = std::numeric_limits<double>::lowest()};
    double top_z = std::numeric_limits<double>::lowest();
    for (std::size_t i = 0; i < corners.count; ++i) {
        Vec3<double> const w = structureWorldPoint(s, corners.points[i]);
        double const dx = w.x - s.center_x_mm;
        double const dy = w.y - s.center_y_mm;
        double const u = dx * cos_yaw + dy * sin_yaw;
        double const v = -dx * sin_yaw + dy * cos_yaw;
        extent = {.min_x_mm = std::min(extent.min_x_mm, u),
                  .max_x_mm = std::max(extent.max_x_mm, u),
                  .min_y_mm = std::min(extent.min_y_mm, v),
                  .max_y_mm = std::max(extent.max_y_mm, v)};
        top_z = std::max(top_z, w.z);
    }
    StructureFootprint result;
    result.corners = rotatedRect(s.center_x_mm, s.center_y_mm, extent, s.yaw_rad);
    result.top_z_mm = top_z;
    return result;
}

}  // namespace

StructureFootprint structureFootprint(StructurePrimitive const& s) {
    if (structureTilted(s)) return tiltedFootprint(s);
    StructureFootprint result;
    switch (s.kind) {
        case StructureKind::k_box:
            result.corners = rotatedRect(s.center_x_mm, s.center_y_mm, boxPlanExtent(s), s.yaw_rad);
            result.top_z_mm = s.center_z_mm + s.half_z_mm;
            break;
        case StructureKind::k_wedge:
            result.corners =
                rotatedRect(s.center_x_mm, s.center_y_mm, s.half_x_mm, s.half_y_mm, s.yaw_rad);
            result.top_z_mm = s.center_z_mm + s.half_z_mm;
            break;
        case StructureKind::k_arc: {
            double const r_out =
                s.radius_mm + (s.arc_concave ? std::max(0.0, s.thickness_mm) : 0.0);
            result.corners =
                rotatedRect(s.center_x_mm, s.center_y_mm, r_out, s.length_mm * 0.5, s.yaw_rad);
            result.top_z_mm = s.center_z_mm +
                              r_out * arcTopZOffset(s.sweep_start_rad, s.sweep_rad) +
                              std::abs(s.slope) * s.length_mm * 0.5;
            break;
        }
        case StructureKind::k_frustum: {
            double const half_extent_mm = std::max(s.radius_mm, s.top_radius_mm);
            result.corners =
                rotatedRect(s.center_x_mm, s.center_y_mm, half_extent_mm, half_extent_mm, 0.0);
            result.top_z_mm = s.center_z_mm + s.half_z_mm;
            break;
        }
        case StructureKind::k_sphere:
            result.corners =
                rotatedRect(s.center_x_mm, s.center_y_mm, s.radius_mm, s.radius_mm, 0.0);
            result.top_z_mm = s.center_z_mm + s.radius_mm;
            break;
        case StructureKind::k_bend: {
            double const r_out =
                s.radius_mm + (s.arc_concave ? std::max(0.0, s.thickness_mm) : 0.0);
            result.corners =
                rotatedRect(s.center_x_mm, s.center_y_mm, bendPlanExtent(s, r_out), s.yaw_rad);
            result.top_z_mm = s.center_z_mm + r_out;
            break;
        }
        case StructureKind::k_capsule:
            result.corners =
                rotatedRect(s.center_x_mm, s.center_y_mm,
                            s.half_z_mm * std::abs(std::sin(s.pitch_rad)) + s.radius_mm,
                            s.radius_mm, s.yaw_rad);
            result.top_z_mm =
                s.center_z_mm + s.half_z_mm * std::abs(std::cos(s.pitch_rad)) + s.radius_mm;
            break;
    }
    return result;
}

}  // namespace unbound
