/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/anatomy_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

#include "src/unbound/render/female_form.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "src/unbound/render/neck_form.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

using Point = std::array<double, 3>;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `offset` as `(right, forward, up)` millimetres.
Point pointOf(FrameOffsetMm const& offset) {
    return {mmOf(offset.right), mmOf(offset.forward), mmOf(offset.up)};
}

/// \brief An axis-aligned box in the body frame, `(right, forward, up)` mm.
struct Bounds {
    Point low;
    Point high;
};

/// \brief The axis-aligned bounds of `part`'s solid in the body frame.
Bounds boundsOf(BodyPart const& part) {
    Point const a = pointOf(part.a);
    auto const about = [](Point const& center, Point const& half) {
        return Bounds{{center[0] - half[0], center[1] - half[1], center[2] - half[2]},
                      {center[0] + half[0], center[1] + half[1], center[2] + half[2]}};
    };
    double const radius = mmOf(part.radius);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return about(a, {radius, radius, radius});
        case BodyPartShape::k_ellipsoid:
            return about(a, pointOf(part.half_extents));
        case BodyPartShape::k_capsule: {
            double const end = mmOf(part.end_radius);
            Bounds const start = about(a, {radius, radius, radius});
            Bounds const finish = about(pointOf(part.b), {end, end, end});
            Bounds both{};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                both.low[axis] = std::min(start.low[axis], finish.low[axis]);
                both.high[axis] = std::max(start.high[axis], finish.high[axis]);
            }
            return both;
        }
        case BodyPartShape::k_box: {
            Point half = pointOf(part.half_extents);
            half[0] = std::max(half[0], mmOf(part.taper_bottom_half_right));
            half[1] = std::max(half[1], mmOf(part.taper_bottom_half_forward));
            return about(a, half);
        }
    }
    return about(a, {radius, radius, radius});
}

/// \brief The surface-nets grid over `bounds` (body frame) shifted into the frame whose origin is
///   `joint` (body frame) with local axes `(right, up, forward)`, grown by two cells of `cell` on
///   every side, rounded up to whole cells and centred on the bounds.
SurfaceNetsGrid gridAround(Bounds const& bounds, Point const& joint, double cell) {
    Point const low{bounds.low[0] - joint[0], bounds.low[2] - joint[2], bounds.low[1] - joint[1]};
    Point const high{bounds.high[0] - joint[0], bounds.high[2] - joint[2],
                     bounds.high[1] - joint[1]};
    SurfaceNetsGrid grid{.min_mm = {}, .cell_mm = cell, .cells = {}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        double const extent = high[axis] - low[axis] + (4.0 * cell);
        int const cells = static_cast<int>(std::ceil(extent / cell));
        grid.cells[axis] = cells;
        grid.min_mm[axis] = ((low[axis] + high[axis]) * 0.5) - (0.5 * cell * cells);
    }
    return grid;
}

/// \brief The rest joint (body frame) of the bone that carries `part`.
Point boneJointOf(suit::SuitType suit, BodyPart const& part) {
    return pointOf(
        suitSkeleton(suit).joint[toUnderlying(bodyPartBones(part.kind, part.side).bone)]);
}

/// \brief The smooth minimum `min(x, y) - max(k - |x - y|, 0)^2 / (4k)`.
/// \pre `k > 0`.
double smoothMin(double x, double y, double k) {
    double const h = std::max(k - std::fabs(x - y), 0.0);
    return std::min(x, y) - (h * h / (4.0 * k));
}

/// \brief `bounds` joined with `extra`.
template <typename Box>
void joinBounds(Bounds& bounds, Box const& extra) {
    for (std::size_t axis = 0; axis < 3; ++axis) {
        bounds.low[axis] = std::min(bounds.low[axis], extra.low[axis]);
        bounds.high[axis] = std::max(bounds.high[axis], extra.high[axis]);
    }
}

}  // namespace

double undersuitCellMm(suit::SuitType suit, Gender gender, std::size_t part_index) {
    return mannequinCellMm(anatomyHost(suit, gender, part_index));
}

double undersuitCellMm(suit::SuitType suit, std::size_t part_index) {
    return undersuitCellMm(suit, Gender::k_male, part_index);
}

EntityMeshData buildUndersuitPartMesh(suit::SuitType suit, Gender gender, std::size_t part_index) {
    BodyPart const& drawn = genderBody(suit, gender)[part_index];
    Point const joint = boneJointOf(suit, drawn);
    double const cell = undersuitCellMm(suit, gender, part_index);
    bool const female = gender == Gender::k_female;
    bool const seated = drawn.kind == BodyPartKind::k_pelvis;
    bool const filleted = drawn.kind == BodyPartKind::k_yoke;
    bool const bust = female && drawn.kind == BodyPartKind::k_chest;
    EggForm const breast = bust ? bustForm(suit) : EggForm{};
    double const bust_blend = bust ? bustBlendMm(suit) : 0.0;
    auto const outside = [&](std::array<double, 3> const& local) {
        Point const p{local[0] + joint[0], local[2] + joint[1], local[1] + joint[2]};
        double const plain = undersuitOutsideMm(suit, gender, part_index, p[0], p[1], p[2]);
        if (filleted) {
            return smoothMin(plain, neckFormOutsideMm(suit, p[0], p[1], p[2]),
                             k_neck_fillet_blend_mm);
        }
        if (bust) return smoothMin(plain, eggFormOutsideMm(breast, p[0], p[1], p[2]), bust_blend);
        if (!seated) return plain;
        // ISSUE 26-12-18-04 torn lattice where the female seat meets the waist
        if (female) {
            return smoothMin(plain, femaleSeatJoinOutsideMm(suit, p[0], p[1], p[2]),
                             k_female_seat_blend_mm);
        }
        return smoothMin(plain, seatJoinOutsideMm(suit, p[0], p[1], p[2]), k_seat_blend_mm);
    };
    Bounds bounds = boundsOf(drawn);
    if (seated) {
        if (female) {
            joinBounds(bounds, femaleSeatJoinBounds(suit));
        } else {
            joinBounds(bounds, seatJoinBounds(suit));
        }
    }
    if (bust) joinBounds(bounds, bustBounds(suit));
    if (filleted) joinBounds(bounds, neckFormBounds(suit));
    return buildSurfaceNets(outside, gridAround(bounds, joint, cell), MeshTone::k_undersuit);
}

EntityMeshData buildUndersuitPartMesh(suit::SuitType suit, std::size_t part_index) {
    return buildUndersuitPartMesh(suit, Gender::k_male, part_index);
}

EntityMeshData buildHelmetShellMesh(suit::SuitType suit) {
    std::span<BodyPart const> const core = suitCoreBody(suit);
    MilliMeterI32 const grow =
        suitGeometry(suit).body_proportions.inflation - armorLayout(suit).plate_thickness;
    BodyPart head{};
    BodyPart jaw{};
    for (BodyPart const& part : core) {
        if (part.kind == BodyPartKind::k_head) head = inflatedPart(part, grow);
        if (part.kind == BodyPartKind::k_jaw) jaw = inflatedPart(part, grow);
    }
    Bounds const head_bounds = boundsOf(head);
    Bounds const jaw_bounds = boundsOf(jaw);
    Bounds both{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        both.low[axis] = std::min(head_bounds.low[axis], jaw_bounds.low[axis]);
        both.high[axis] = std::max(head_bounds.high[axis], jaw_bounds.high[axis]);
    }
    Point const joint = boneJointOf(suit, head);
    auto const outside = [&](std::array<double, 3> const& local) {
        return helmetShellOutsideMm(suit, local[0] + joint[0], local[2] + joint[1],
                                    local[1] + joint[2]);
    };
    return buildSurfaceNets(outside, gridAround(both, joint, mannequinCellMm(head)),
                            MeshTone::k_primary);
}

EntityMeshData buildHandPartMesh(suit::SuitType suit, HandPart part) {
    HandGeometry const& hand = suitHand(suit);
    auto const digit_of = [&]() -> DigitGeometry const& {
        switch (part) {
            case HandPart::k_thumb_proximal:
            case HandPart::k_thumb_distal:
                return hand.digits[toUnderlying(Digit::k_thumb)];
            case HandPart::k_index_proximal:
            case HandPart::k_index_distal:
                return hand.digits[toUnderlying(Digit::k_index)];
            case HandPart::k_palm:
            case HandPart::k_mitt_proximal:
            case HandPart::k_mitt_distal:
            case HandPart::k_count:
                break;
        }
        return hand.digits[toUnderlying(Digit::k_mitt)];
    };
    bool const proximal = part == HandPart::k_thumb_proximal ||
                          part == HandPart::k_index_proximal || part == HandPart::k_mitt_proximal;
    DigitGeometry const& digit = digit_of();
    FrameOffsetMm const half =
        part == HandPart::k_palm
            ? hand.palm_half
            : FrameOffsetMm{.right = digit.half_width,
                            .forward = (proximal ? digit.proximal_length : digit.distal_length) / 2,
                            .up = digit.half_thickness};
    MilliMeterI32 const rounding = hand.digits[toUnderlying(Digit::k_index)].half_thickness *
                                   k_hand_rounding_numerator / k_hand_rounding_denominator;
    BodyPart const box = detail::bodyBox(BodyPartKind::k_hand, BodySide::k_right, FrameOffsetMm{},
                                         half, 0 * mm, rounding);
    EntityMeshData mesh = buildMannequinPartMesh(box, FrameOffsetMm{});
    for (EntityVertex& vertex : mesh.vertices) {
        vertex.tone = static_cast<std::uint32_t>(MeshTone::k_undersuit);
    }
    return mesh;
}

}  // namespace unbound::render3d
