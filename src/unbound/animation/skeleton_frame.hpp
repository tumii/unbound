/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/animation/body_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

// The data of a posed skeleton (one frame per bone of //unbound/modelling:suit `suitSkeleton`) and
// its rest pose along the horizontal heading, plus the two maps every body-attached pose places
// through: a bone-frame direction to world space and a rest body-frame point carried rigidly by a
// bone; and the limb algorithm (`detail::limbFrames`) that rolls an arm's or leg's two bones with
// their elbow or knee hinge for `posedSkeleton` and `torsoSkeletonPose`. Presentation only; no
// simulation code reads it.
namespace unbound {

/// \brief One posed bone in world space: `origin` is its joint; `right`, `forward`, `up` are unit,
///   mutually orthogonal, and right-handed in the body-frame sense (`cross(right, forward) ==
///   up`).
struct BoneFrame {
    Vec3<Length> origin{};
    Vec3<double> right{};
    Vec3<double> forward{};
    Vec3<double> up{};
};

/// \brief Every bone of one suit, indexed by `Bone`.
struct SkeletonPose {
    std::array<BoneFrame, k_bone_count> bones{};
};

/// \brief The world point of `local`, an offset from the bone's joint along the bone's axes:
///   `frame.origin + frame.right * local.right + frame.forward * local.forward + frame.up *
///   local.up`. `bonePoint(frame, {})` is `frame.origin` exactly.
[[nodiscard]] inline Vec3<Length> bonePoint(BoneFrame const& frame, FrameOffsetMm local) {
    return frame.origin + frame.right * MilliMeterF64{local.right} +
           frame.forward * MilliMeterF64{local.forward} + frame.up * MilliMeterF64{local.up};
}

/// \brief The world direction of `d`, a direction in a bone's own axes `(right, forward, up)`:
///   `frame.right * d.x + frame.forward * d.y + frame.up * d.z`. Unit when `d` is unit and `frame`
///   orthonormal; linear in `d`. For a frame whose axes are `h.right`, `h.horizontal` and `(0, 0,
///   1)` of a heading basis `h` (every bone of `restSkeletonPose`) this is the heading-frame
///   direction `h.right * d.x + h.horizontal * d.y + (0, 0, 1) * d.z`, bit for bit. Pure.
[[nodiscard]] inline Vec3<double> boneDirection(BoneFrame const& frame, Vec3<double> const& d) {
    return frame.right * d.x + frame.forward * d.y + frame.up * d.z;
}

/// \brief The bend below which a limb counts as straight: when the sine of the angle between its
///   two segments (`|cross(d_a, d_b)|` of unit directions) is below this, its hinge is taken from
///   the reference side instead of from the segments (`detail::limbFrames`). Engineering: below
///   about one degree of bend.
inline constexpr double k_limb_straight_sine = 0.02;

namespace detail {

/// \brief The length (mm) below which a posed limb segment has no usable direction: `limbFrames`
///   then keeps the rest direction for it, gives its bone `parent`'s axes and takes the rest hinge.
///   Numerical: far below any drawn segment, only joints that coincide reach it.
/// \todo ISSUE 26-10-01-14 Limb roll snap and roll-bound tests
inline constexpr double k_limb_degenerate_length = 1e-9;

/// \brief The distance below which two unit directions of a limb count as the same: a bone whose
///   posed direction and hinge both lie within it of their rest values keeps `parent`'s axes
///   exactly (the rest shortcut of `limbFrames`), so a limb at rest is bit-identical to its parent.
///   Numerical: the rounding of normalizing a rest segment.
inline constexpr double k_limb_same_direction = 1e-12;

/// \brief The length below which the part of a unit hinge orthogonal to a unit segment direction
///   is too short to give a side (`limbSide` then returns its fallback): about 1e-6 radians from
///   parallel, which only a straight limb along its reference side reaches. Numerical.
inline constexpr double k_limb_hinge_min_length = 1e-6;

/// \brief Both bones of one posed limb: `first` (upper arm or thigh), `second` (forearm or shin).
struct LimbFrames {
    BoneFrame first{};
    BoneFrame second{};
};

/// \brief `v` turned by the rotation that takes the unit direction `from` onto the unit direction
///   `to` and the side `from_side` (made orthogonal to `from`) onto `to_side` (made orthogonal to
///   `to`).
/// \pre `from`, `to` unit; the parts of `from_side` orthogonal to `from` and of `to_side`
///   orthogonal to `to` are longer than 1e-6.
/// \detail With `e = from`, `f = unit(from_side - e dot(e, from_side))`, `g = cross(e, f)` and
///   `e'`, `f'`, `g'` the same from `to`, `to_side`, the result is `e' dot(v, e) + f' dot(v, f) +
///   g' dot(v, g)`. A proper rotation (orthogonal, determinant +1) for every such input; fully
///   determined, no roll left free.
[[nodiscard]] inline Vec3<double> pairTurned(Vec3<double> const& v, Vec3<double> const& from,
                                             Vec3<double> const& from_side, Vec3<double> const& to,
                                             Vec3<double> const& to_side) {
    Vec3<double> const f0 = normalized(from_side - from * dot(from, from_side));
    Vec3<double> const g0 = cross(from, f0);
    Vec3<double> const f1 = normalized(to_side - to * dot(to, to_side));
    Vec3<double> const g1 = cross(to, f1);
    return to * dot(v, from) + f1 * dot(v, f0) + g1 * dot(v, g0);
}

/// \brief The side a limb bone's hinge is made orthogonal to its posed direction `d` with:
///   `hinge` when its part orthogonal to `d` is at least 1e-6 long, else `fallback`.
/// \pre `d` unit; `fallback`'s part orthogonal to `d` longer than 1e-6 whenever `hinge`'s is not.
[[nodiscard]] inline Vec3<double> limbSide(Vec3<double> const& hinge, Vec3<double> const& d,
                                           Vec3<double> const& fallback) {
    Vec3<double> const across = hinge - d * dot(d, hinge);
    if (dot(across, across) >= k_limb_hinge_min_length * k_limb_hinge_min_length) return hinge;
    return fallback;
}

/// \brief The two bones of a limb whose joints are `posed` (shoulder, elbow, wrist; or hip, knee,
///   ankle), rolled with the limb's hinge: origins `posed[0]` and `posed[1]` exactly, axes the
///   parent's turned so that each bone's side follows the elbow's or knee's hinge.
/// \pre `parent` orthonormal and right-handed; `rest` are the same three joints at rest in the
///   same world (where the limb had exactly `parent`'s axes), each rest segment longer than 1e-9
///   mm and the rest limb bent (`|cross(d_a0, d_b0)| >= k_limb_straight_sine`).
/// \detail With `d_a0 = unit(rest[1] - rest[0])`, `d_b0 = unit(rest[2] - rest[1])`, `n0 =
///   unit(cross(d_a0, d_b0))` (the rest hinge; `r = n0` is the reference side), `d_a =
///   unit(posed[1] - posed[0])`, `d_b = unit(posed[2] - posed[1])`:
///   - Hinge `n = unit(cross(d_a, d_b))` (its sign is fixed by the rest joints: `n0` is built the
///     same way, so no per-pose flip); when `|cross(d_a, d_b)| <
///     k_limb_straight_sine` (or either posed segment is shorter than 1e-9 mm), `n = r`.
///   - Each bone (first with `d_a0`, `d_a`; second with `d_b0`, `d_b`): when its posed segment is
///     shorter than 1e-9 mm, or `|d - d0| < 1e-12` and `|n - n0| < 1e-12`, its axes are exactly
///     `parent`'s; otherwise each axis is `pairTurned(axis, d0, n0, d, side)` with `side =
///     limbSide(n, d, parent.forward)` (`n` itself unless it is within about 1e-6 of parallel to
///     `d`, which only a straight limb along `r` reaches).
///   Consequences: both frames orthonormal and right-handed within 1e-9; each bone maps `d0` onto
///   `d`; for a bent limb both bones map `n0` onto the same `n`, perpendicular to both segments;
///   a limb at rest relative to `parent` gets `parent`'s axes exactly. Continuity: the frames are
///   continuous in the joints while the limb stays bent (`|cross(d_a, d_b)| >=
///   k_limb_straight_sine`), whatever the limb's direction relative to the body; they may jump at
///   the straight threshold, where `n` switches between the bend's own normal and `r` (the bend's
///   normal near straight follows whatever plane the joints came from, not `r`, so the roll can
///   snap by tens of degrees, up to about 45 for an arm reaching forward), and where the limb
///   passes through straight with its bend reversing. While bent, a direction on a bone that is
///   on the positive side of the rest bend plane (`dot(., n0) > 0`, for example the rest outside
///   `parent.right` of a right limb whose `n0` points right) stays on the positive side of the
///   posed bend plane (`dot(., cross(d_a, d_b)) > 0`): it never crosses to the bend's other side.
[[nodiscard]] inline LimbFrames limbFrames(BoneFrame const& parent,
                                           std::array<Vec3<Length>, 3> const& rest,
                                           std::array<Vec3<Length>, 3> const& posed) {
    Vec3<double> const d_a0 = normalized(rest[1] - rest[0]);
    Vec3<double> const d_b0 = normalized(rest[2] - rest[1]);
    Vec3<double> const n0 = normalized(cross(d_a0, d_b0));
    Vec3<Length> const segment_a = posed[1] - posed[0];
    Vec3<Length> const segment_b = posed[2] - posed[1];
    bool const a_usable = magnitude(segment_a) >= k_limb_degenerate_length * mm;
    bool const b_usable = magnitude(segment_b) >= k_limb_degenerate_length * mm;
    Vec3<double> const d_a = a_usable ? normalized(segment_a) : d_a0;
    Vec3<double> const d_b = b_usable ? normalized(segment_b) : d_b0;
    Vec3<double> n = n0;
    if (a_usable && b_usable) {
        Vec3<double> const bend = cross(d_a, d_b);
        if (dot(bend, bend) >= k_limb_straight_sine * k_limb_straight_sine) {
            n = normalized(bend);
        }
    }
    auto const bone = [&](Vec3<Length> const& origin, bool usable, Vec3<double> const& d0,
                          Vec3<double> const& d) {
        BoneFrame frame = parent;
        frame.origin = origin;
        if (!usable) return frame;
        Vec3<double> const turn = d - d0;
        Vec3<double> const hinge_turn = n - n0;
        if (dot(turn, turn) < k_limb_same_direction * k_limb_same_direction &&
            dot(hinge_turn, hinge_turn) < k_limb_same_direction * k_limb_same_direction) {
            return frame;
        }
        Vec3<double> const side = limbSide(n, d, parent.forward);
        frame.right = pairTurned(parent.right, d0, n0, d, side);
        frame.forward = pairTurned(parent.forward, d0, n0, d, side);
        frame.up = pairTurned(parent.up, d0, n0, d, side);
        return frame;
    };
    return LimbFrames{.first = bone(posed[0], a_usable, d_a0, d_a),
                      .second = bone(posed[1], b_usable, d_b0, d_b)};
}

}  // namespace detail

/// \brief `state`'s skeleton at rest, facing the horizontal heading of `aim_dir`.
/// \pre `aim_dir` unit; `state.spawn.suit_type` valid.
/// \detail With `h = detail::headingBasis(aim_dir)` and `j =
///   suitSkeleton(state.spawn.suit_type).joint`, every bone `b` has `origin =
///   detail::bodyPoint(state, h, j[b])` (that is `feet + h.right * j[b].right + h.horizontal *
///   j[b].forward + (0, 0, 1) * j[b].up` with `feet = state.live.body.position`), `right =
///   h.right`, `forward = h.horizontal`, `up = (0, 0, 1)`. For `aim_dir == (1, 0, 0)`: `right = (0,
///   -1, 0)`, `forward = (1, 0, 0)` and `origin = feet + (j[b].forward, -j[b].right, j[b].up)`.
///   Pitch-invariant: only the heading of `aim_dir` matters, and a near-vertical `aim_dir` takes
///   `headingBasis`'s fallback and stays finite. Two unit `aim_dir`s of the same heading and
///   different pitch give the same pose up to the rounding of normalizing their horizontal part
///   (origins within 1e-9 mm, axes within 1e-12). Translating `state.live.body.position` translates
///   every origin and leaves every axis unchanged. Turning the heading of `aim_dir` by an angle
///   about world up rotates every origin about the vertical line through the feet by that angle and
///   every axis by that angle (`up` stays `(0, 0, 1)`).
[[nodiscard]] inline SkeletonPose restSkeletonPose(PlayerState const& state,
                                                   Vec3<double> const& aim_dir) {
    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    Skeleton const& skeleton = suitSkeleton(state.spawn.suit_type);
    SkeletonPose pose;
    for (std::size_t i = 0; i < k_bone_count; ++i) {
        pose.bones[i] = BoneFrame{.origin = detail::bodyPoint(state, heading, skeleton.joint[i]),
                                  .right = heading.right,
                                  .forward = heading.horizontal,
                                  .up = Vec3<double>{0.0, 0.0, 1.0}};
    }
    return pose;
}

/// \brief Where the rest body-frame point `offset` is when it moves rigidly with `bone` of
///   `pose`: `bonePoint(pose.bones[bone], offset - suitSkeleton(suit).joint[bone])` (componentwise
///   difference, exact in integer mm).
/// \pre `suit` valid; `bone != Bone::k_count`.
/// \detail For `pose == restSkeletonPose(state, aim_dir)` of a `state` with that suit this is
///   `detail::bodyPoint(state, detail::headingBasis(aim_dir), offset)` within 1e-6 mm (the same
///   terms summed in a different order), for every bone; `offset == joint[bone]` gives
///   `pose.bones[bone].origin` exactly. Only `pose.bones[bone]` is read: moving any other bone
///   leaves the result unchanged, and turning or translating that bone's frame turns or translates
///   the result rigidly with it (its distance to the bone's origin is `|offset - joint[bone]|`
///   for an orthonormal frame). Pure.
[[nodiscard]] inline Vec3<Length> restPointOn(suit::SuitType suit, SkeletonPose const& pose,
                                              Bone bone, FrameOffsetMm offset) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(bone)];
    return bonePoint(pose.bones[toUnderlying(bone)],
                     FrameOffsetMm{.right = offset.right - joint.right,
                                   .forward = offset.forward - joint.forward,
                                   .up = offset.up - joint.up});
}

}  // namespace unbound
