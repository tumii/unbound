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
        case BodyPartShape::k_capsule:
        case BodyPartShape::k_cylinder: {
            double const end =
                part.shape == BodyPartShape::k_capsule ? mmOf(part.end_radius) : radius;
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
            return boundsAbout(a, half);
        }
    }
    return boundsAbout(a, {radius, radius, radius});
}

/// \brief The smallest full dimension of `part`: a sphere's diameter, a capsule's smaller end
///   diameter, an ellipsoid's or box's smallest full extent.
double smallestDimensionMm(BodyPart const& part) {
    switch (part.shape) {
        case BodyPartShape::k_sphere:
        case BodyPartShape::k_cylinder:
            return 2.0 * mmOf(part.radius);
        case BodyPartShape::k_capsule:
            return 2.0 * std::min(mmOf(part.radius), mmOf(part.end_radius));
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box: {
            double smallest =
                2.0 * std::min({mmOf(part.half_extents.right), mmOf(part.half_extents.forward),
                                mmOf(part.half_extents.up)});
            if (part.shape == BodyPartShape::k_box && part.taper_bottom_half_right > 0 * mm) {
                smallest = std::min(smallest, 2.0 * mmOf(part.taper_bottom_half_right));
            }
            return smallest;
        }
    }
    return 2.0 * mmOf(part.radius);
}

}  // namespace

EntityMeshData buildMannequinPartMesh(BodyPart const& part, FrameOffsetMm bone_joint) {
    double const cell = smallestDimensionMm(part) < k_mannequin_fine_dimension_mm
                            ? k_mannequin_fine_cell_mm
                            : k_mannequin_cell_mm;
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
