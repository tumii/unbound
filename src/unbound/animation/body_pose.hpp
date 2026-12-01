/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// A suit's static body (//unbound/modelling:suit `suitBody`) placed in world space through the
// frames of its skeleton (skeleton_pose.hpp): at rest at a player's feet along the horizontal
// heading, or with the arms posed. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief Which layer of the mannequin to pose: the drawn parts of
///   `suitBody` (inflated by `drawnInflation`) or the core (un-inflated) parts of `suitCoreBody`.
enum class BodyLayer : U8 { k_drawn, k_core };

/// \brief One body part in world space. Sphere: centre `a`. Capsule: axis `a` to `b`.
///   Box and ellipsoid: `box` (centre, the bone frame's axes, `half_extents` the box's half
///   extents or the ellipsoid's semi-axes in the `WeaponBoxPose` convention x = right, y = up, z =
///   forward). `radius`: a sphere's, a capsule's at `a`; zero for a box or an
///   ellipsoid. `end_radius`: a capsule's at `b`; zero otherwise. A sphere's, ellipsoid's or box's
///   `b` is the feet (`bodyPoint` of the zero offset, see `bodyPartPoses`); `box` is default
///   (zero) for every shape but a box or an ellipsoid. `taper_bottom_half_right`, `rounding` and
///   `taper_bottom_half_forward`: the part's own (`BodyPart`), as lengths, for a box; zero
///   otherwise. `index`: the part's index
///   in its layer (`suitBody` or `suitCoreBody`). `frame_*`: the posed frame of the part's bone,
///   in which the part's generated mesh is rigid.
struct BodyPartPose {
    BodyPartKind kind = BodyPartKind::k_head;
    BodySide side = BodySide::k_center;
    BodyPartShape shape = BodyPartShape::k_sphere;
    Vec3<Length> a{};
    Vec3<Length> b{};
    Length radius{};
    Length end_radius{};
    WeaponBoxPose box{};
    Length taper_bottom_half_right{};
    Length rounding{};
    std::size_t index = 0;
    /// The posed frame of the part's bone (`bodyPartBones(kind, side).bone`): its joint and its
    /// unit, orthogonal axes. A part's mesh is rigid in this frame.
    Vec3<Length> frame_origin{};
    Vec3<double> frame_right{};
    Vec3<double> frame_forward{};
    Vec3<double> frame_up{};
    /// A box's `taper_bottom_half_forward` (`BodyPart`), as a length; zero for every other shape
    /// and for a box untapered in depth.
    Length taper_bottom_half_forward{};
};

/// \brief `count` valid entries of `parts`, in `suitBody` order.
struct BodyPartPoses {
    std::array<BodyPartPose, k_body_part_max> parts{};
    std::size_t count = 0;
};

namespace detail {

/// \brief `point - origin`, componentwise.
[[nodiscard]] constexpr FrameOffsetMm offsetFrom(FrameOffsetMm point, FrameOffsetMm origin) {
    return FrameOffsetMm{.right = point.right - origin.right,
                         .forward = point.forward - origin.forward,
                         .up = point.up - origin.up};
}

}  // namespace detail

/// \brief The parts of `state`'s suit in `layer` (`suitBody` for `k_drawn`, `suitCoreBody` for
///   `k_core`) placed on `pose`, in that layer's order. `bodyPartPosesOn(state, pose)` poses the
///   drawn layer.
/// \pre `state.spawn.suit_type` valid.
/// \detail For each part of the layer, with `bones = bodyPartBones(part.kind, part.side)`, `j =
///   suitSkeleton(state.spawn.suit_type).joint`, `F = pose.bones[bones.bone]` and `E =
///   pose.bones[bones.end_bone]` (`x - y` of two `FrameOffsetMm` is componentwise):
///   - `kind`, `side`, `shape`, `radius` and `end_radius` are the part's (as lengths); `index` is
///     the part's index in the layer.
///   - `a = bonePoint(F, part.a - j[bones.bone])`.
///   - capsule: `b = bonePoint(E, part.b - j[bones.end_bone])`, which is `E.origin`
///     for every part whose segment ends on its end bone's joint.
///   - sphere, ellipsoid or box: `b` is the feet, `state.live.body.position` (unchanged legacy
///     field).
///   - box or ellipsoid: `box.center = a`, `box.right = F.right`, `box.forward = F.forward`,
///     `box.up = F.up`, `box.half_extents = weaponFrameVec(part.half_extents)`; a box also copies
///     `taper_bottom_half_right`, `rounding` and `taper_bottom_half_forward`. Every other shape
///     leaves `box` default and the three zero, and so does an ellipsoid for the three box-only
///     fields.
///   - every shape: `frame_origin = F.origin`, `frame_right = F.right`, `frame_forward =
///     F.forward`, `frame_up = F.up`.
///   `count == k_body_part_max`. The two layers give the same kinds, sides, shapes, indices,
///   centres and frames; their sizes differ by `drawnInflation(kind, inflation)` of the suit (the
///   full `inflation` on the head and the feet, half of it on every other part, none on the
///   backpack). The frames of `pose` are used as given and not checked: a frame that is not
///   orthonormal gives points and box axes that follow its axes as they are (a sheared or scaled
///   body), never an error.
[[nodiscard]] inline BodyPartPoses bodyPartPosesOn(PlayerState const& state,
                                                   SkeletonPose const& pose,
                                                   BodyLayer layer = BodyLayer::k_drawn) {
    std::span<BodyPart const> const body = layer == BodyLayer::k_core
                                               ? suitCoreBody(state.spawn.suit_type)
                                               : suitBody(state.spawn.suit_type);
    Skeleton const& skeleton = suitSkeleton(state.spawn.suit_type);
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    BodyPartPoses poses;
    for (BodyPart const& part : body) {
        BodyPartBones const bones = bodyPartBones(part.kind, part.side);
        std::size_t const bone = toUnderlying(bones.bone);
        std::size_t const end_bone = toUnderlying(bones.end_bone);
        BoneFrame const& frame = pose.bones[bone];
        bool const segment = part.shape == BodyPartShape::k_capsule;
        BodyPartPose& placed = poses.parts[poses.count];
        placed.kind = part.kind;
        placed.side = part.side;
        placed.shape = part.shape;
        placed.index = poses.count;
        placed.a = bonePoint(frame, detail::offsetFrom(part.a, skeleton.joint[bone]));
        placed.b = segment ? bonePoint(pose.bones[end_bone],
                                       detail::offsetFrom(part.b, skeleton.joint[end_bone]))
                           : feet;
        placed.radius = MilliMeterF64{part.radius};
        placed.end_radius = MilliMeterF64{part.end_radius};
        if (part.shape == BodyPartShape::k_box || part.shape == BodyPartShape::k_ellipsoid) {
            placed.box = WeaponBoxPose{placed.a, frame.forward, frame.right, frame.up,
                                       weaponFrameVec(part.half_extents)};
        }
        if (part.shape == BodyPartShape::k_box) {
            placed.taper_bottom_half_right = MilliMeterF64{part.taper_bottom_half_right};
            placed.rounding = MilliMeterF64{part.rounding};
            placed.taper_bottom_half_forward = MilliMeterF64{part.taper_bottom_half_forward};
        }
        placed.frame_origin = frame.origin;
        placed.frame_right = frame.right;
        placed.frame_forward = frame.forward;
        placed.frame_up = frame.up;
        ++poses.count;
    }
    return poses;
}

/// \brief How far world point `p` lies outside posed part `part` of `state`'s suit in `layer`:
///   `bodyPartOutsideMm` (body_solid.hpp) of the rest part (`part.index` of the layer's parts) at
///   the body-frame point `j[bone] + (dot(p - frame_origin, frame_right), dot(p - frame_origin,
///   frame_forward), dot(p - frame_origin, frame_up))` (mm), `j[bone]` the rest joint of the
///   part's bone. Sign as `bodyPartOutsideMm`; with an orthonormal frame the value keeps that
///   function's exactness and lower-bound property in world space.
/// \pre `part` from `bodyPartPosesOn(state, ·, layer)`; its frame orthonormal.
/// \detail Rigid in the start bone: a capsule's far end is the rest offset carried by that bone,
///   which equals the posed `b` for every pose that keeps bone lengths (all poses the game makes).
[[nodiscard]] inline double posedBodyPartOutsideMm(PlayerState const& state, BodyLayer layer,
                                                   BodyPartPose const& part,
                                                   Vec3<Length> const& p) {
    std::span<BodyPart const> const body = layer == BodyLayer::k_core
                                               ? suitCoreBody(state.spawn.suit_type)
                                               : suitBody(state.spawn.suit_type);
    BodyPart const& rest = body[part.index];
    FrameOffsetMm const joint = suitSkeleton(state.spawn.suit_type)
                                    .joint[toUnderlying(bodyPartBones(rest.kind, rest.side).bone)];
    Vec3<double> const rel{(p.x - part.frame_origin.x).numerical_value_in(mm),
                           (p.y - part.frame_origin.y).numerical_value_in(mm),
                           (p.z - part.frame_origin.z).numerical_value_in(mm)};
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    return bodyPartOutsideMm(rest, mm_of(joint.right) + dot(rel, part.frame_right),
                             mm_of(joint.forward) + dot(rel, part.frame_forward),
                             mm_of(joint.up) + dot(rel, part.frame_up));
}

/// \brief `state`'s static body in world space, facing the horizontal heading of `aim_dir`:
///   `bodyPartPosesOn(state, restSkeletonPose(state, aim_dir))`.
/// \pre `aim_dir` unit; `state.spawn.suit_type` valid.
/// \detail For each `suitBody(state.spawn.suit_type)` part, with `heading =
///   detail::headingBasis(aim_dir)`: every point (`a`, and `b` of a capsule) is
///   the point `detail::bodyPoint` places at `heading` for the part's body-frame offset (`part.a` /
///   `part.b`), within 1e-6 mm; for a sphere, ellipsoid or box `b` is the feet (`bodyPoint` of
///   the zero offset, `state.live.body.position`, exactly). `radius` and `end_radius` are the
///   part's own, `kind`/`side`/`shape` are copied. A box or ellipsoid gets `box.center = a`,
///   `box.forward = heading.horizontal`, `box.right = heading.right`, `box.up = world up (0, 0,
///   1)`, `box.half_extents = weaponFrameVec(part.half_extents)`; a box also copies
///   `taper_bottom_half_right`, `rounding` and `taper_bottom_half_forward`; every other shape
///   leaves `box` default, and every shape but a box leaves those three zero. `count ==
///   k_body_part_max`, in `suitBody` order. Pitch-invariant (only the heading matters; a
///   near-vertical `aim_dir` takes `headingBasis`'s fallback and stays finite). Rigid: rotating the
///   heading by an angle rotates every point about the vertical line through the feet by that
///   angle; translating `body.position` translates every point.
[[nodiscard]] inline BodyPartPoses bodyPartPoses(PlayerState const& state,
                                                 Vec3<double> const& aim_dir) {
    return bodyPartPosesOn(state, restSkeletonPose(state, aim_dir));
}

/// \brief The body moved by `motion` with the human arms posed by `humanArmPoses(state, aim, now,
///   motion)`: `bodyPartPosesOn(state, posedSkeleton(state, aim, now, motion))`. Per side,
///   `k_shoulder_joint` is the sphere at the shoulder, `k_upper_arm` the capsule shoulder -> elbow,
///   `k_elbow_joint` the sphere at the elbow, `k_forearm` the capsule elbow -> wrist,
///   `k_hand` the ellipsoid whose centre is `palmCenter(suit, arm)` on the hand bone, each
///   exactly on `humanArmPoses`' points. Radii, kinds, sides, order and every other part equal
///   `bodyPartPoses(state, aim.frame)`'s.
/// \pre as `bodyPartPoses` and `humanArmPoses` (every field of `motion` finite).
/// \detail When both arms are `k_ready` and `motion` is zero the result equals
///   `bodyPartPoses(state, aim.frame)` within 1e-6 mm, except each `k_hand`: it rides the ready
///   hand's frame (its forward along the ready forearm, so its centre is `palmCenter(suit, arm)`),
///   while the rest skeleton's hand bone keeps the body axes. A sphere's `b` stays the feet, as in
///   `bodyPartPoses`. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. Every part that is not an arm part (`k_shoulder_joint` .. `k_hand` of either
///   side) is `bodyPartPosesOn(state, torsoSkeletonPose(state, aim.frame, motion))`'s; so
///   `head_pitch` moves only the parts on the head bone.
[[nodiscard]] inline BodyPartPoses posedBodyPartPoses(PlayerState const& state,
                                                      WeaponAim const& aim, TickPoint now,
                                                      BodyMotion const& motion = {},
                                                      AgentPresentation const& presentation = {}) {
    return bodyPartPosesOn(state, posedSkeleton(state, aim, now, motion, presentation));
}

/// \brief One posed eye orb: its world centre and radius.
struct EyeOrbPose {
    Vec3<Length> center{};
    Length radius{};
};

/// \brief Which helmet the optics sit on: the mid model's drawn helmet
///   (`suitEyeOrbs`) or the mesh model's helmet shell (`suitHelmetOptics`).
enum class EyeSeat : U8 { k_drawn, k_mesh };

/// \brief Posed optics, the first `count` valid; the rest value-initialised.
struct EyeOrbPoses {
    std::array<EyeOrbPose, k_eye_orb_max> orbs{};
    std::size_t count = 0;
};

/// \brief `suitEyeOrbs(state.spawn.suit_type)` (`seat == k_drawn`, the default) or
///   `suitHelmetOptics(state.spawn.suit_type)` (`k_mesh`) placed through the head bone of `pose`,
///   in the same order and count: each centre `bonePoint(pose.bones[k_head], orb.center -
///   j[k_head])` (`j = suitSkeleton(state.spawn.suit_type).joint`, the offset componentwise), each
///   radius the orb's as a length. So the orbs move rigidly with the head bone: a `head_pitch`
///   turns them about the head joint, and with `restSkeletonPose(state, aim_dir)` each centre is
///   `detail::bodyPoint` of the orb's body-frame centre at the heading of `aim_dir`.
/// \pre `state.spawn.suit_type` valid.
[[nodiscard]] inline EyeOrbPoses eyeOrbPosesOn(PlayerState const& state, SkeletonPose const& pose,
                                               EyeSeat seat = EyeSeat::k_drawn) {
    std::span<EyeOrb const> const orbs = seat == EyeSeat::k_mesh
                                             ? suitHelmetOptics(state.spawn.suit_type)
                                             : suitEyeOrbs(state.spawn.suit_type);
    std::size_t const head = toUnderlying(Bone::k_head);
    FrameOffsetMm const joint = suitSkeleton(state.spawn.suit_type).joint[head];
    EyeOrbPoses placed;
    for (std::size_t i = 0; i < placed.orbs.size() && i < orbs.size(); ++i) {
        placed.orbs[i] = EyeOrbPose{
            .center = bonePoint(pose.bones[head], detail::offsetFrom(orbs[i].center, joint)),
            .radius = MilliMeterF64{orbs[i].radius}};
        ++placed.count;
    }
    return placed;
}

}  // namespace unbound
