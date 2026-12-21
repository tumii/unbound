/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// The seat carry: how far each point of the pelvis follows the thigh beside it, so the glutes
// (render/seat_form.hpp, render/female_form.hpp) move with the legs, and the posed frames it
// follows. Drawn only. Body frame `(right, forward, up)` at rest, mm.

namespace unbound::render3d {

/// \brief The weight in [0, 1] with which body-frame point `(right, forward, up)` of `suit`'s
///   body of `gender` follows the thigh on its side (right for `right > 0`, left for `right < 0`).
///   With `B = genderCoreBody(suit, gender)`, `H` the `a` of `B`'s right `k_hip_joint`, `Th`
///   `B`'s right `k_thigh`, `G` the right glute (`femaleGluteForm(suit)` for `k_female`,
///   `seatForm(suit)` for `k_male`; centre `c`, radii `r`), `S(t) = t²(3 - 2t)` of `t` clamped to
///   [0, 1] and `o = bodyPartOutsideMm(Th, |right|, forward, up)`:
///   `S(1 - max(o, 0) / (2 r[2])) · S(2 |right| / c[0]) · S(2 (H.forward - forward) / (H.forward -
///   c[1]))`. Pure, deterministic.
/// \pre `suit` valid; `gender` declared; finite point.
/// \detail Even in `right`. 0 at `right = 0` and wherever `forward >= H.forward`; 1 inside the
///   thigh solid where `|right| >= c[0] / 2` and `forward <= (H.forward + c[1]) / 2`; 0 wherever
///   the point lies `2 r[2]` or more outside the thigh solid. Continuous in the point.
[[nodiscard]] double seatCarryWeight(suit::SuitType suit, Gender gender, double right,
                                     double forward, double up);

/// \brief Gives every vertex of `pelvis_mesh`, a mesh in the `k_pelvis` bone's rest frame of
///   `suit` (local `(x, y, z) = (right, up, forward)` of the body frame minus
///   `suitSkeleton(suit).joint[k_pelvis]`), its carry: `tone = blendTone(tone, seatCarryWeight(
///   suit, gender, J.right + x, J.forward + z, J.up + y), x < 0)`, `J` that joint. Positions,
///   normals, skin fields and indices unchanged.
/// \pre `suit` valid; `gender` declared.
void bakeSeatCarry(EntityMeshData& pelvis_mesh, suit::SuitType suit, Gender gender);

/// \brief One posed frame: origin and unit axes, as a `BodyPartPose`'s bone frame.
struct CarryFrame {
    unbound::Vec3<Length> origin{};
    unbound::Vec3<double> right{};
    unbound::Vec3<double> up{};
    unbound::Vec3<double> forward{};
};

/// \brief The frames the right and the left weighted pelvis vertices follow.
struct SeatCarry {
    CarryFrame right;
    CarryFrame left;
};

/// \brief The seat carry of `poses` (`bodyPartPosesOn` of a `suit` body, either layer): per side,
///   with `T` the posed `k_thigh` part of that side and `d = J[k_pelvis] - J[thigh]` (`J =
///   suitSkeleton(suit).joint`, the side's thigh bone), origin `T.frame_origin + T.frame_right
///   d.right + T.frame_forward d.forward + T.frame_up d.up` and `T`'s axes. Pure.
/// \pre `suit` valid; `poses` holds a right and a left `k_thigh` part.
/// \detail Where a thigh frame has the pelvis frame's axes and its origin at the pelvis origin
///   plus those axes applied to `J[thigh] - J[k_pelvis]` (the rest relation), that side's carry
///   frame equals the pelvis frame (origin within 1e-6 mm).
[[nodiscard]] SeatCarry seatCarryFrames(suit::SuitType suit, BodyPartPoses const& poses);

}  // namespace unbound::render3d
