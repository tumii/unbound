/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/mannequin_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief An axis-aligned box in the body frame, `(right, forward, up)` mm.
struct BodyBounds {
    std::array<double, 3> low;
    std::array<double, 3> high;
};

/// \brief `offset` as `(right, forward, up)` millimetres.
std::array<double, 3> bodyPointOf(FrameOffsetMm const& offset) {
    return {mmOf(offset.right), mmOf(offset.forward), mmOf(offset.up)};
}

/// \brief The box `center +- half`.
BodyBounds boundsAbout(std::array<double, 3> const& center, std::array<double, 3> const& half) {
    return {{center[0] - half[0], center[1] - half[1], center[2] - half[2]},
            {center[0] + half[0], center[1] + half[1], center[2] + half[2]}};
}

/// \brief The axis-aligned bounds of `part`'s solid in the body frame.
BodyBounds partBounds(BodyPart const& part) {
    std::array<double, 3> const a = bodyPointOf(part.a);
    double const radius = mmOf(part.radius);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return boundsAbout(a, {radius, radius, radius});
        case BodyPartShape::k_ellipsoid:
            return boundsAbout(a, bodyPointOf(part.half_extents));
        case BodyPartShape::k_capsule: {
            double const end = mmOf(part.end_radius);
            BodyBounds const start = boundsAbout(a, {radius, radius, radius});
            BodyBounds const finish = boundsAbout(bodyPointOf(part.b), {end, end, end});
            BodyBounds both{};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                both.low[axis] = std::min(start.low[axis], finish.low[axis]);
                both.high[axis] = std::max(start.high[axis], finish.high[axis]);
            }
            return both;
        }
        case BodyPartShape::k_box: {
            std::array<double, 3> half = bodyPointOf(part.half_extents);
            half[0] = std::max(half[0], mmOf(part.taper_bottom_half_right));
            half[1] = std::max(half[1], mmOf(part.taper_bottom_half_forward));
            return boundsAbout(a, half);
        }
    }
    return boundsAbout(a, {radius, radius, radius});
}

}  // namespace

double mannequinCellMm(BodyPart const& part) {
    double curvature = mmOf(part.radius);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            break;
        case BodyPartShape::k_capsule:
            curvature = std::min(mmOf(part.radius), mmOf(part.end_radius));
            break;
        case BodyPartShape::k_ellipsoid: {
            std::array<double, 3> const h = bodyPointOf(part.half_extents);
            double const smallest = std::min({h[0], h[1], h[2]});
            curvature = smallest * smallest / std::max({h[0], h[1], h[2]});
            break;
        }
        case BodyPartShape::k_box: {
            curvature = mmOf(part.rounding);
            if (curvature > 0.0) break;
            std::array<double, 3> const h = bodyPointOf(part.half_extents);
            curvature = std::min({h[0], h[1], h[2]});
            if (part.taper_bottom_half_right > 0 * mm) {
                curvature = std::min(curvature, mmOf(part.taper_bottom_half_right));
            }
            if (part.taper_bottom_half_forward > 0 * mm) {
                curvature = std::min(curvature, mmOf(part.taper_bottom_half_forward));
            }
            break;
        }
    }
    double const cell = std::clamp(curvature / k_mannequin_cells_per_curvature,
                                   k_mannequin_cell_min_mm, k_mannequin_cell_max_mm);
    return part.kind == BodyPartKind::k_backpack ? std::max(cell, k_mannequin_pack_cell_min_mm)
                                                 : cell;
}

EntityMeshData buildMannequinPartMesh(BodyPart const& part, FrameOffsetMm bone_joint) {
    double const cell = mannequinCellMm(part);
    std::array<double, 3> const joint = bodyPointOf(bone_joint);
    BodyBounds const bounds = partBounds(part);
    std::array<double, 3> const low_local{bounds.low[0] - joint[0], bounds.low[2] - joint[2],
                                          bounds.low[1] - joint[1]};
    std::array<double, 3> const high_local{bounds.high[0] - joint[0], bounds.high[2] - joint[2],
                                           bounds.high[1] - joint[1]};
    SurfaceNetsGrid grid{.min_mm = {}, .cell_mm = cell, .cells = {}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        double const extent = high_local[axis] - low_local[axis] + (4.0 * cell);
        int const cells = static_cast<int>(std::ceil(extent / cell));
        double const middle = (low_local[axis] + high_local[axis]) * 0.5;
        grid.cells[axis] = cells;
        grid.min_mm[axis] = middle - (0.5 * cell * cells);
    }
    auto const outside = [&](std::array<double, 3> const& local) {
        return bodyPartOutsideMm(part, local[0] + joint[0], local[2] + joint[1],
                                 local[1] + joint[2]);
    };
    return buildSurfaceNets(outside, grid, mannequinTone(part.kind));
}

std::array<EntityMeshData, k_body_part_max> buildMannequinMeshes(suit::SuitType suit) {
    std::span<BodyPart const> const body = suitBody(suit);
    Skeleton const& skeleton = suitSkeleton(suit);
    std::array<EntityMeshData, k_body_part_max> meshes{};
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        BodyPart const& part = body[i];
        Bone const bone = bodyPartBones(part.kind, part.side).bone;
        meshes[i] = buildMannequinPartMesh(part, skeleton.joint[toUnderlying(bone)]);
    }
    return meshes;
}

}  // namespace unbound::render3d
