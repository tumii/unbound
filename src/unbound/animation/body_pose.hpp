#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// A suit's static body (//unbound/modelling:suit `suitBody`) placed in world space at a player's
// feet along the horizontal heading. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief One body part in world space. Sphere: centre `a`. Capsule/cylinder: axis `a` to `b`.
///   Box: `box` (centre, heading-frame basis, `half_extents` in the `WeaponBoxPose` convention
///   x = right, y = up, z = forward). `radius` is zero for a box. A sphere's or box's `b` is the
///   feet (`bodyPoint` of the zero offset, see `bodyPartPoses`); `box` is default (zero) for every
///   shape but a box. `taper_bottom_half_right`: the part's own (`BodyPart`), as a length, for a
///   box; zero otherwise.
struct BodyPartPose {
    BodyPartKind kind = BodyPartKind::k_head;
    BodySide side = BodySide::k_center;
    BodyPartShape shape = BodyPartShape::k_sphere;
    Vec3<Length> a{};
    Vec3<Length> b{};
    Length radius{};
    WeaponBoxPose box{};
    Length taper_bottom_half_right{};
};

/// \brief `count` valid entries of `parts`, in `suitBody` order.
struct BodyPartPoses {
    std::array<BodyPartPose, k_body_part_max> parts{};
    std::size_t count = 0;
};

/// \brief `state`'s static body in world space, facing the horizontal heading of `aim_dir`.
/// \pre `aim_dir` unit; `state.suit_type` valid.
/// \detail For each `suitBody(state.suit_type)` part, with `heading =
/// detail::headingBasis(aim_dir)`:
///   `a`/`b` are `detail::bodyPoint(state, heading, part.a / part.b)` (for a sphere or box `b` is
///   `bodyPoint` of the zero offset, the feet), `radius` the part's own, `kind`/`side`/`shape`
///   copied. A box gets `box.center = bodyPoint(part.a)`, `box.forward = heading.horizontal`,
///   `box.right = heading.right`, `box.up = world up (0, 0, 1)`, `box.half_extents =
///   weaponFrameVec(part.half_extents)` and copies `taper_bottom_half_right`; every other shape
///   leaves `box` default and `taper_bottom_half_right` zero. `count ==
///   k_body_part_max`. Pitch-invariant (only the heading matters; a near-vertical `aim_dir` takes
///   `headingBasis`'s fallback and stays finite). Rigid: rotating the heading by an angle rotates
///   every point about the vertical line through the feet by that angle; translating
///   `body.position` translates every point.
[[nodiscard]] inline BodyPartPoses bodyPartPoses(PlayerState const& state,
                                                 Vec3<double> const& aim_dir) {
    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    std::span<BodyPart const> const body = suitBody(state.suit_type);
    BodyPartPoses poses;
    for (BodyPart const& part : body) {
        BodyPartPose& pose = poses.parts[poses.count];
        pose.kind = part.kind;
        pose.side = part.side;
        pose.shape = part.shape;
        pose.a = detail::bodyPoint(state, heading, part.a);
        pose.b = detail::bodyPoint(state, heading, part.b);
        pose.radius = MilliMeterF64{part.radius};
        if (part.shape == BodyPartShape::k_box) {
            pose.box = WeaponBoxPose{pose.a, heading.horizontal, heading.right, world_up,
                                     weaponFrameVec(part.half_extents)};
            pose.taper_bottom_half_right = MilliMeterF64{part.taper_bottom_half_right};
        }
        ++poses.count;
    }
    return poses;
}

/// \brief `bodyPartPoses(state, aim.frame)` with the human arms posed by `humanArmPoses(state,
///   aim, now)`: per side, `k_upper_arm` is the capsule shoulder -> elbow, `k_elbow_joint` the
///   sphere at the elbow, `k_forearm` the capsule elbow -> wrist, `k_hand` the sphere at the
///   wrist. Radii, kinds, sides, order and every other part are `bodyPartPoses`'.
/// \pre as `bodyPartPoses` and `humanArmPoses`.
/// \detail When both arms are `k_ready` the result equals `bodyPartPoses(state, aim.frame)`. A
///   sphere's `b` stays the feet, as in `bodyPartPoses`.
[[nodiscard]] inline BodyPartPoses posedBodyPartPoses(PlayerState const& state,
                                                      WeaponAim const& aim, TickPoint now) {
    BodyPartPoses poses = bodyPartPoses(state, aim.frame);
    HumanArmPoses const arms = humanArmPoses(state, aim, now);
    for (std::size_t i = 0; i < poses.count; ++i) {
        BodyPartPose& part = poses.parts[i];
        if (part.side == BodySide::k_center) continue;
        HumanArmPose const& arm = part.side == BodySide::k_left ? arms.left : arms.right;
        switch (part.kind) {
            case BodyPartKind::k_upper_arm:
                part.a = arm.shoulder;
                part.b = arm.elbow;
                break;
            case BodyPartKind::k_elbow_joint:
                part.a = arm.elbow;
                break;
            case BodyPartKind::k_forearm:
                part.a = arm.elbow;
                part.b = arm.wrist;
                break;
            case BodyPartKind::k_hand:
                part.a = arm.wrist;
                break;
            default:
                break;
        }
    }
    return poses;
}

}  // namespace unbound
