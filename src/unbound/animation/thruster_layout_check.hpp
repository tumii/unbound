/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/state/agent.hpp"

// The checks of a thruster layout:
// whether each orb stays in the hit capsule, whether the stows fit, which exhausts meet a stowed
// gun, and which orbs the firing rule (animation/thruster_firing.hpp) fires over a pose set. Every
// function reads the suit's table (`suitThrusters`), skeleton and stows. The frame is the body
// frame read as world coordinates (`x` right, `y` forward, `z` up, mm, feet at the origin, heading
// `(0, 1, 0)`), as animation/arm_layout.hpp's. Presentation and tooling only; no simulation code
// reads it. Pure, deterministic.
namespace unbound {

/// \brief Signed exact Euclidean distance (mm, negative inside) from body-frame point `p` (mm) to
///   the oriented box `box` (`WeaponBoxPose` convention: centre, unit axes `right`, `up`,
///   `forward`, `half_extents` `(x, y, z)` along them, lengths in mm): outside the distance to the
///   nearest point of the box (to a face, an edge or a corner), inside minus the distance to the
///   nearest face (at the centre minus the smallest half extent), 0 on the surface. Pure.
/// \pre `box` axes orthonormal; half extents >= 0.
[[nodiscard]] double weaponBoxOutsideMm(WeaponBoxPose const& box, Vec3<double> const& p);

/// \brief How far (whole mm, >= 0) `pod` pokes horizontally outside `suit`'s hit capsule:
///   `max(0, ceil(sqrt(right² + forward²)) + radius - describe(suit).radius)` of its centre. Pure.
/// \pre `suit` valid.
[[nodiscard]] I64 thrusterCapsulePokeMm(suit::SuitType suit, ThrusterGeometry const& pod);

/// \brief One pose of the check set: a name, the motion (used when `!standing_target`), the view
///   pitch in degrees, and whether the motion is the standing `bodyMotionTarget` at that pitch.
struct ThrusterCheckPose {
    char const* name;
    BodyMotion motion;
    double view_pitch_deg;
    bool standing_target;
};

/// \brief The 9 poses of the fired-flame check, in this order: "rest" (zero
///   motion), "root_pitch+" and "root_roll+" (`root_pitch`, `root_roll` `+k_air_lean_max`),
///   "stand_view+60", "root_pitch-", "root_roll-" (`-k_air_lean_max`), "stand_view-60",
///   "stand_view-89", "stand_view+89" (standing targets at those view pitches). The non-standing
///   poses have view pitch 0. So the first seven are the coverage set in its
///   order and the last two the look-pitch extremes (the torso bent at -89, leaning back at +89).
///   Pure.
[[nodiscard]] std::vector<ThrusterCheckPose> thrusterCheckPoses();

/// \brief The scene of one check pose: the agent, its aim, its motion and the torso it is posed on.
struct ThrusterCheckScene {
    PlayerState state;
    WeaponAim aim;
    BodyMotion motion;
    SkeletonPose torso;
};

/// \brief The scene of check pose `pose` on `suit`: `state` (suit `suit`, feet at the origin, zero
///   velocity, `body.jetting` true, `body.grounded == pose.standing_target`, every other field
///   default), `aim` (`frame = (0, cos p, sin p)` for the view pitch `p`, so the heading is `(0, 1,
///   0)`; `target` the feet plus `frame` times 10 m), `motion` (`bodyMotionTarget(state, aim)` when
///   `pose.standing_target`, else `pose.motion`) and `torso = torsoSkeletonPose(state, aim.frame,
///   motion)`. Pure.
/// \pre `suit` valid.
[[nodiscard]] ThrusterCheckScene thrusterCheckScene(suit::SuitType suit,
                                                    ThrusterCheckPose const& pose);

/// \brief The orbs of a suit as posed in a check scene (`centers`, mm) and the firing rule's
///   decision for each (`fires`); `count` valid entries.
struct ThrusterCheckFiring {
    std::array<Vec3<double>, k_max_thrusters> centers{};
    std::array<ThrusterFire, k_max_thrusters> fires{};
    std::size_t count = 0;
};

/// \brief The suit's orbs posed on `scene.torso` and the firing rule's decision for the world
///   exhaust `normalized(k_jet_directions[exhaust])` (read as `(x, y, z)`): `count =
///   suitThrusters(suit).size()`; orb `i` (bone `B_i = thrusterBone`) has `centers[i] =
///   restPointOn(suit, scene.torso, B_i, its centre)` (mm) and input axes those of
///   `scene.torso.bones[B_i]`; `fires = thrusterFiring(suit, clearance, inputs, (0, 1, 0), that
///   exhaust, true, length)`. These are `render::thrusterPodPoses`' centres, firing flags and the
///   axes of firing pods for the scene's state, aim and motion with the thrust opposite the
///   exhaust. Pure.
/// \pre `suit` valid; `clearance == buildThrusterClearance(suit, length)`; `exhaust < 26`;
///   `length >= 0`.
[[nodiscard]] ThrusterCheckFiring thrusterCheckFiring(suit::SuitType suit,
                                                      ThrusterClearance const& clearance,
                                                      ThrusterCheckScene const& scene,
                                                      std::size_t exhaust, MilliMeterF64 length);

/// \brief The stow fit depth of `suit` (mm, >= 0) over the stows `armLayoutStowsAt(suit,
///   suitGeometry(suit).stow_floor_up)`: 0 on a suit without both small and medium carriers
///   (`describe(suit).capacity`); otherwise the sum over every pair of a small-carrier stow solid
///   and a medium-carrier stow solid of `ceil` of how far the small solid must move down along body
///   `up` to lie below the medium solid: the translations along `up` at which the two oriented
///   boxes overlap form an interval `(low, high)` (separating-axis test over the 15 axes; touching
///   is disjoint), and the pair's depth is `max(0, -low)`, 0 when the interval is empty (the boxes
///   never meet moving along `up`, e.g. they lie side by side). So it is 0 exactly when every small
///   stow solid lies below or beside every medium stow solid, and positive when a small solid
///   enters a medium one or lies above it. Pure. It measures the stow solids, not the drawn parts;
///   the drawn parts at rest are `measureSwitchParts`' (`tube_layout.hpp`).
/// \pre `suit` valid.
[[nodiscard]] I64 stowFitDepthMm(suit::SuitType suit);

/// \brief Every exhaust of `suit` at rest that meets one of `solids`: for every orb `i` of
///   `suitThrusters(suit)` (centre `c_i` in mm, radius `r`, side `s_i`) and every jet direction `k`
///   allowed for its role (bit clear in `thrusterForbiddenMask(suit, role_i)`), with `d =
///   thrusterJetDirection(k, s_i)`, samples `a_m = min(k_exhaust_sample_step_mm * m, length)` for
///   `m = 0, 1, ...` up to and including `length`, points `p_m = c_i + thrusterJetSlideMm(suit,
///   role_i, s_i, k) + d (k_pod_outlet_depth_share r + a_m)` (the slid outlet,
///   modelling/suit/thruster_slide.hpp): `{i, k, k_stow, j}` once per solid `j` (index into
///   `solids`) for which some sample has `weaponBoxOutsideMm(solids[j], p_m) <
///   k_pod_outlet_radius_share * r + k_thruster_clearance_margin_mm` (equality clears). Sorted by
///   `(pod, direction, obstacle)`; empty when `solids` is empty. Pure, deterministic.
/// \pre `suit` valid; `length >= 0`; every solid's axes orthonormal and half extents >= 0.
[[nodiscard]] std::vector<FieldViolation> suitThrusterStowViolations(
    suit::SuitType suit, MilliMeterF64 length, std::span<WeaponBoxPose const> solids);

/// \brief Every exhaust of `suit` at rest that meets a stowed gun: the overload over `solids` with
///   `solids` the concatenation, in order, of the first `solid_count` `solids` of every entry of
///   `armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up)`, so `obstacle` indexes that
///   concatenation. Empty on a suit without stows and on every suit's rows at
///   `k_thruster_flame_length`. Pure, deterministic.
/// \pre `suit` valid; `length >= 0`.
[[nodiscard]] std::vector<FieldViolation> suitThrusterStowViolations(suit::SuitType suit,
                                                                     MilliMeterF64 length);

/// \brief How many rest exhausts of `suit` meet the arm socket under `root`: the count of pairs
///   `(orb i, allowed jet direction k)` of `suitThrusters(suit)` (centre `c_i` in mm, radius `r`,
///   side `s_i`; `k` allowed when its bit is clear in `thrusterForbiddenMask(suit, role_i)`) for
///   which, with `d = thrusterJetDirection(k, s_i)` and the exhaust column's samples `a_m =
///   min(k_exhaust_sample_step_mm * m, k_thruster_flame_length)` for `m = 0, 1, ...` up to and
///   including the flame length, some point `p_m = c_i + thrusterJetSlideMm(suit, role_i, s_i, k) +
///   d (k_pod_outlet_depth_share r + a_m)` (the slid outlet) has
///   `armSocketOutsideMm(S, p_m) < k_pod_outlet_radius_share * r + k_thruster_clearance_margin_mm`
///   for the socket `S = ArmSocket{root, j}` (`j` the joint radius `armSockets` gives the utility
///   arm, `segment_radius * k_arm_elbow_joint_radius_scale`) or, on a suit with a large carrier
///   (`describe(suit).capacity.large > 0`), for its mirror `ArmSocket{mirroredAcrossRight(root),
///   j}`. Each pair counts once. The body is at rest (the sockets and orbs in the body frame).
///   Pure, deterministic.
/// \pre `suit` valid.
[[nodiscard]] std::size_t armSocketFlameHits(suit::SuitType suit, FrameOffsetMm root);

}  // namespace unbound
