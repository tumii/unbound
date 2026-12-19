/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/mannequin_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <span>

#include "src/unbound/render/female_form.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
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

/// \brief `bounds` joined with `extra` grown by `grow` on every side.
BodyBounds joinedBounds(BodyBounds bounds, SeatBounds const& extra, double grow) {
    for (std::size_t axis = 0; axis < 3; ++axis) {
        bounds.low[axis] = std::min(bounds.low[axis], extra.low[axis] - grow);
        bounds.high[axis] = std::max(bounds.high[axis], extra.high[axis] + grow);
    }
    return bounds;
}

/// \brief Surface nets of `outside` (body-frame `(right, forward, up)` mm) over `bounds` grown by
///   two cells on every side (rounded up to whole cells, centred on the box), cell `cell`, in the
///   frame of the bone whose rest joint is `bone_joint`, every vertex `tone`.
EntityMeshData meshSolid(std::function<double(double, double, double)> const& outside,
                         BodyBounds const& bounds, double cell, FrameOffsetMm bone_joint,
                         MeshTone tone) {
    std::array<double, 3> const joint = bodyPointOf(bone_joint);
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
    auto const local_outside = [&](std::array<double, 3> const& local) {
        return outside(local[0] + joint[0], local[2] + joint[1], local[1] + joint[2]);
    };
    return buildSurfaceNets(local_outside, grid, tone);
}

// ISSUE 26-12-17-12 Mannequin copies the female seat helpers
/// \brief The smooth minimum `min(x, y) - max(k - |x - y|, 0)^2 / (4k)`.
/// \pre `k > 0`.
double smoothMin(double x, double y, double k) {
    double const reach = std::max(k - std::fabs(x - y), 0.0);
    return std::min(x, y) - (reach * reach / (4.0 * k));
}

/// \brief `form` grown by `g`: every semi-axis and `radius_down` plus `g`.
EggForm grownEgg(EggForm form, double g) {
    for (double& radius : form.radii) radius += g;
    form.radius_down += g;
    return form;
}

/// \brief One cheek of `form`: its egg value with `right` taken as is instead of `|right|`.
double cheekOutsideMm(EggForm const& form, double right, double forward, double up) {
    double const qr = (right - form.center[0]) / form.radii[0];
    double const qf = (forward - form.center[1]) / form.radii[1];
    double const qu =
        (up - form.center[2]) / (up >= form.center[2] ? form.radii[2] : form.radius_down);
    double const m = std::min({form.radii[0], form.radii[1], form.radii[2], form.radius_down});
    return (std::sqrt((qr * qr) + (qf * qf) + (qu * qu)) - 1.0) * m;
}

/// \brief The female mannequin part `part` of `suit`: the chest joined with the grown bust, the
///   pelvis with the grown seat, every other part plain (`buildMannequinMeshes(suit, k_female)`).
EntityMeshData femaleMannequinPartMesh(suit::SuitType suit, BodyPart const& part,
                                       FrameOffsetMm bone_joint) {
    double const g = mmOf(
        drawnInflation(BodyPartKind::k_chest, genderProportions(suit, Gender::k_female).inflation));
    double const cell = mannequinCellMm(part);
    MeshTone const tone = mannequinTone(part.kind);
    if (part.kind == BodyPartKind::k_chest) {
        EggForm const bust = grownEgg(bustForm(suit), g);
        double const blend = bustBlendMm(suit);
        auto const outside = [&](double right, double forward, double up) {
            return smoothMin(bodyPartOutsideMm(part, right, forward, up),
                             eggFormOutsideMm(bust, right, forward, up), blend);
        };
        return meshSolid(outside, joinedBounds(partBounds(part), bustBounds(suit), g), cell,
                         bone_joint, tone);
    }
    if (part.kind == BodyPartKind::k_pelvis) {
        EggForm glute = grownEgg(femaleGluteForm(suit), g);
        glute.center[1] += g;
        EggForm const flare = grownEgg(hipFlareForm(suit), g);
        auto const outside = [&](double right, double forward, double up) {
            double const cheeks =
                smoothMin(cheekOutsideMm(glute, right, forward, up),
                          cheekOutsideMm(glute, -right, forward, up), k_glute_midline_blend_mm);
            double const seat =
                smoothMin(cheeks, eggFormOutsideMm(flare, right, forward, up), k_flare_blend_mm);
            return smoothMin(bodyPartOutsideMm(part, right, forward, up), seat,
                             k_female_seat_blend_mm);
        };
        return meshSolid(outside, joinedBounds(partBounds(part), femaleSeatJoinBounds(suit), g),
                         cell, bone_joint, tone);
    }
    return buildMannequinPartMesh(part, bone_joint);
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
    auto const outside = [&](double right, double forward, double up) {
        return bodyPartOutsideMm(part, right, forward, up);
    };
    return meshSolid(outside, partBounds(part), mannequinCellMm(part), bone_joint,
                     mannequinTone(part.kind));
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

std::array<EntityMeshData, k_body_part_max> buildMannequinMeshes(suit::SuitType suit,
                                                                 Gender gender) {
    if (gender == Gender::k_male) return buildMannequinMeshes(suit);
    std::span<BodyPart const> const body = genderBody(suit, Gender::k_female);
    Skeleton const& skeleton = suitSkeleton(suit);
    std::array<EntityMeshData, k_body_part_max> meshes{};
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        BodyPart const& part = body[i];
        Bone const bone = bodyPartBones(part.kind, part.side).bone;
        meshes[i] = femaleMannequinPartMesh(suit, part, skeleton.joint[toUnderlying(bone)]);
    }
    return meshes;
}

}  // namespace unbound::render3d
