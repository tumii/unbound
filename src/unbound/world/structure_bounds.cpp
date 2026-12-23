/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_bounds.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/structure_frame.hpp"

namespace unbound {

namespace {

/// \brief Half the vertical extent of `s` about `center_z_mm`, before the slack.
/// \detail The rule per kind is the one `structureBounds` documents.
/// \todo ISSUE 26-12-22-31 A concave arc with a negative thickness has bounds that are too low
double halfHeightMm(StructurePrimitive const& s) {
    double const r_out = s.radius_mm + (s.arc_concave ? s.thickness_mm : 0.0);
    switch (s.kind) {
        case StructureKind::k_box:
        case StructureKind::k_wedge:
        case StructureKind::k_frustum:
            return s.half_z_mm;
        case StructureKind::k_arc:
            return r_out + (std::abs(s.slope) * s.length_mm / 2.0);
        case StructureKind::k_sphere:
            return s.radius_mm;
        case StructureKind::k_bend:
            return r_out;
        case StructureKind::k_capsule:
            return s.half_z_mm * std::abs(std::cos(s.pitch_rad)) + s.radius_mm;
    }
    return s.half_z_mm;
}

}  // namespace

StructureBounds structureBounds(StructurePrimitive const& s) {
    StructureFootprint const footprint = structureFootprint(s);
    double min_x = footprint.corners[0].x_mm;
    double max_x = min_x;
    double min_y = footprint.corners[0].y_mm;
    double max_y = min_y;
    for (FootprintPoint const& corner : footprint.corners) {
        min_x = std::min(min_x, corner.x_mm);
        max_x = std::max(max_x, corner.x_mm);
        min_y = std::min(min_y, corner.y_mm);
        max_y = std::max(max_y, corner.y_mm);
    }
    double const slack = k_structure_bounds_slack_mm;
    StructureBounds bounds;
    if (structureTilted(s)) {
        StructureCorners const corners = structureCorners(s);
        double min_z = std::numeric_limits<double>::max();
        double max_z = std::numeric_limits<double>::lowest();
        for (std::size_t i = 0; i < corners.count; ++i) {
            double const z = structureWorldPoint(s, corners.points[i]).z;
            min_z = std::min(min_z, z);
            max_z = std::max(max_z, z);
        }
        bounds.min_mm = Vec3<double>{min_x - slack, min_y - slack, min_z - slack};
        bounds.max_mm = Vec3<double>{max_x + slack, max_y + slack, max_z + slack};
        return bounds;
    }
    double const half_z = halfHeightMm(s);
    bounds.min_mm = Vec3<double>{min_x - slack, min_y - slack, s.center_z_mm - half_z - slack};
    bounds.max_mm = Vec3<double>{max_x + slack, max_y + slack, s.center_z_mm + half_z + slack};
    return bounds;
}

}  // namespace unbound
