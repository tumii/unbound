#pragma once

#include <algorithm>
#include <array>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

// The ready and stow of every robot-carried gun (PLAN-arm-weapon-ready): the arm drives the gun.
// Between the hang (muzzle up from the claws, arm_rig.hpp) and the drawn pose (the claws at the
// middle of the comfortable reach on the held gun's rail, rail_arm.hpp) the claws follow a
// quadratic Bezier through a body-attached via, the gun pitches over about the chest's right axis
// and turns the small remainder onto the held axes, the claws slide along the rail, and the gun is
// placed so its rail passes through the claws. Every quantity follows one ease. The stow is the
// ready played backwards. Used by the utility arm's gun and grapple launcher (side +1) and the
// heavy's large arm (side -1). Presentation only; no simulation code reads it. Must not include
// arm_pose.hpp, weapon_motion.hpp or carrier_arm_pose.hpp (they build on it).
namespace unbound {

/// \brief The ease every ready quantity follows (PLAN-arm-weapon-ready R2): `3 t^2 - 2 t^3` for
///   `t = clamp(tau, 0, 1)`. 0 at 0, 1/2 at 1/2, 1 at 1, zero slope at both ends, monotone, peak
///   slope 1.5 at 1/2. Pure.
[[nodiscard]] constexpr double armReadyEase(double tau) {
    double const t = std::clamp(tau, 0.0, 1.0);
    return t * t * (3.0 - (2.0 * t));
}

/// \brief A weapon arm and its gun along the ready path: `gun` the gun's box, `joint` root, elbow,
///   effector, `slide` the claws' slide on the gun's rail, and `hint` the elbow hint the arm bends
///   toward (unit).
struct ArmReadyPose {
    WeaponBoxPose gun;
    std::array<Vec3<Length>, 3> joint;
    Length slide{};
    Vec3<double> hint{};
};

/// \brief The ready pose at progress `tau` (PLAN-arm-weapon-ready Design §2 "Pure core").
/// \pre `chest` orthonormal (right-handed: `cross(right, forward) == up`); `l > 0`; `hang_joints`
///   an exact two-segment chain from `root` (`hang_joints[0] == root`, both segments `l`, relative
///   1e-9) whose elbow is off its chord; `hang_box`'s claw anchor at `hang_slide` on `rail` is
///   `hang_joints[2]` (as `hangingWeaponBox` places it); `via_hint` and `fire_hint` unit;
///   `hang_box`'s and `held`'s axes unit, orthogonal and right-handed (`up == cross(right,
///   forward)`); `rail` a `weaponRail` result.
/// \detail With `E0 = hang_joints[2]`, `T1 = railClawAnchor(held, rail, drawn_slide)` and `c = (1 -
///   k_rail_arm_soft_reach_band) * 2 l`:
///   - `tau <= 0`: exactly the hang: `joint = hang_joints`, `gun = hang_box`, `slide = hang_slide`,
///     `hint = h0` (below).
///   - `tau >= 1`: exactly the drawn pose: `joint` the chain of `railArmSolve(root, l, l,
///     fire_hint, held, rail, drawn_slide)` (which is `solveTwoBone(root, T1, l, l, fire_hint)`
///     whenever `T1` lies within `c` of `root`), `gun = held`, `slide = drawn_slide`, `hint =
///     fire_hint`.
///   - Otherwise, with `s = armReadyEase(tau)`:
///     - effector target `P = (1 - s)^2 E0 + 2 s (1 - s) via + s^2 T1` (quadratic Bezier);
///     - `slide = hang_slide + (drawn_slide - hang_slide) * s`;
///     - gun axes: `theta` the angle of `held.forward` from `chest.up` toward `chest.forward`,
///       `atan2(dot(held.forward, chest.forward), dot(held.forward, chest.up))` taken in (-90,
///       270] degrees (orchestrator amendment D20: 360 degrees added to a value at or below -90,
///       so the gun always turns forward over the top; the plain `atan2` range gave about -178
///       instead of +182 for a held gun leaning a degree or two backward at a steep downward aim,
///       which pitched the gun backward behind the head and pack and jumped by about 356 degrees
///       where the aim crossed about -87 degrees; the cut at -90, a held gun pointing straight
///       back, is never reached by a drawn gun, so `theta` is continuous in the aim), `Rp(phi)` the
///       right-hand rotation about `-chest.right` by `phi` (it turns `chest.up` toward
///       `chest.forward`), `M = Rp(theta)` applied to `hang_box`'s axes, `D` the rotation taking
///       `M`'s axes onto `held`'s as a unit quaternion with `w >= 0` (angle at most 180 degrees),
///       `L = Rp(-theta) D Rp(theta)` the same remainder in the hang's own frame (its axis
///       `Rp(-theta)` of `D`'s, so it travels with the pitch: a roll about the held barrel stays a
///       roll about the barrel all the way; orchestrator amendment D20, applying `D^s` after the
///       pitch instead yawed a half-pitched barrel sideways about the final barrel direction),
///       `L^s` the rotation about `L`'s axis by `s` times its angle (identity when the angle is
///       below 1e-12); the axes are `Rp(theta s)` applied after `L^s` to `hang_box`'s axes (at `s
///       = 1` exactly `D Rp(theta)`, `held`'s axes up to rounding), re-orthonormalised as `forward
///       = unit(f)`, `right = unit(r - forward dot(r, forward))`, `up = cross(right, forward)`. So
///       when `held`'s axes are `hang_box`'s turned about
///       `-chest.right` by some angle in (-90, 270] degrees, `D` is the identity and the gun
///       pitches by exactly that angle eased (no roll);
///     - `gun.half_extents = held.half_extents`, and the centre such that `railClawAnchor(gun,
///       rail, slide) == P` within 1e-9 mm;
///     - elbow hint (orchestrator amendment D19, replacing the plan's `slerpUnit(h0, fire_hint, s,
///       chest.right)`: that hint, near up on the light, turned the elbow forward into the back of
///       the head while the effector rose behind the root) over two legs through `via_hint`: `h =
///       slerpUnit(h0, via_hint, 2 s, chest.right)` for `s < 1/2`, `h = slerpUnit(via_hint,
///       fire_hint, 2 s - 1, chest.right)` from `s = 1/2` on (exactly `via_hint` at `s = 1/2`),
///       with `h0` the unit part of `hang_joints[1] - root` orthogonal to `E0 - root`;
///     - `hint = h`, `joint = solveTwoBone(root, P, l, l, h)`, so the effector is on `P` whenever
///       `|P - root| <= 2 l` (otherwise the arm points straight at `P` and the claws are off the
///       rail).
///   Continuous in `tau` on [0, 1]: at `tau -> 0` the two-bone solve toward `E0` bending toward
///   `h0` is `hang_joints` and the gun tends to `hang_box`'s centre and axes (only `half_extents`
///   switch to `held`'s, which differ for the impalers alone); at `tau -> 1` the interior tends to
///   the drawn pose whenever `T1` lies within `c` of `root`. Segment lengths exactly `l` (relative
///   1e-9) for every `tau`; gun axes unit, orthogonal, `up == cross(right, forward)`. Pure,
///   deterministic: two calls with the same arguments give identical bits.
[[nodiscard]] ArmReadyPose armReadySolve(BoneFrame const& chest, Vec3<Length> const& root, Length l,
                                         std::array<Vec3<Length>, 3> const& hang_joints,
                                         WeaponBoxPose const& hang_box, Length hang_slide,
                                         WeaponBoxPose const& held, Length drawn_slide,
                                         WeaponPart const& rail, Vec3<Length> const& via,
                                         Vec3<double> const& via_hint,
                                         Vec3<double> const& fire_hint, double tau);

namespace detail {

/// \brief The body-frame offset of the ready path's via for `ready` at aim elevation
///   `elevation_deg` on `side` (Design §2): with `e = clamp(elevation_deg, -89, 89)`, each
///   component of `ready.via_level + ready.via_pitch * (e / 89)` rounded to whole mm (half away
///   from zero, `std::round`), mirrored (`mirroredAcrossRight`) for side -1. Pure.
/// \pre `elevation_deg` finite; `side` +1 or -1.
[[nodiscard]] FrameOffsetMm armReadyViaOffset(ArmReadyPath const& ready, double elevation_deg,
                                              double side);

}  // namespace detail

/// \brief The world via of the ready path of `state`'s suit on `side` for `aim` (Design §2): with
///   `e` the aim frame's elevation in degrees (`asin(aim.frame.z)`) and `o =
///   detail::armReadyViaOffset(suitGeometry(suit).arm.ready, e, side)` (the components of
///   `via_level + via_pitch * (e / 89)` with `e` clamped to [-89, 89], rounded to whole mm half
///   away from zero, mirrored for side -1): the point `restPointOn(suit, torsoSkeletonPose(state,
///   aim.frame, motion), k_chest, o)`. Body- attached: it rides on the chest under `motion`. Pure.
/// \pre `aim.frame` unit; `side` +1, or -1 on a suit with a large carrier; every field of `motion`
///   finite.
[[nodiscard]] Vec3<Length> armReadyVia(PlayerState const& state, WeaponAim const& aim, double side,
                                       BodyMotion const& motion = {});

/// \brief The ready pose of gun `type` on `side` of `state` at `tau` (Design §2 "Runtime"):
///   `armReadySolve(Q, R, l, J, B0, g0, B1, g1, rail, V, hv, h1, tau)` with, for `T =
///   torsoSkeletonPose(state, aim.frame, motion)`: `Q` its chest bone; `R = weaponArmRoot(state,
///   aim.frame, side, motion)`; `l` the weapon-arm segment length
///   (`detail::weaponArmSegmentLengths`); `J` the hang's forward kinematics `armForward(R, Q,
///   armKeyframeDirections(k_weapon_idle, suit, side), {l, l}, 2)`; `B0 = hangingWeaponPose(state,
///   aim.frame, side, type, motion)`; `rail = *weaponRail(type, side > 0 ? k_arm : k_large)`; `g0 =
///   railHangSlide(rail, hh, arm.hang.rear_drop)` (`hh` the hang half extents,
///   `weaponFrameVec(k_grapple_launcher_half_extents)` for `k_grapple`, else
///   `weaponFrameVec(weaponFoldedHalfExtents(type))`); `B1` the held pose:
///   `detail::grappleBoxAt(grappleMuzzlePoint(state, aim.frame), aim)` for `k_grapple`, else
///   `firingWeaponPose(state, aim, k_arm)` on side +1 and `firingWeaponPose(state, aim, s)` on side
///   -1, `s` the first numbered slot whose `carrierClass` is `k_large`; `g1 = railReachSlide(R, (1
///   - k_rail_arm_soft_reach_band) * 2 l, B1, rail)`; `V = armReadyVia(state, aim, side, motion)`;
///   `hv = railArmFireHint(Q, r.via_hint, side)` on side +1 and `railArmFireHint(Q,
///   r.large_via_hint, side)` on side -1 (`r = suitGeometry(suit).arm.ready`);
///   `h1 = railArmFireHint(Q, suitGeometry(suit).arm.fire_hint, side)`. At `tau <= 0` the held pose
///   is not evaluated (the result is the hang whatever the slots hold).
/// \pre as `hangingWeaponPose` and `firingWeaponPose`; `type` the weapon of that side's slot (the
///   arm slot on side +1, the large carrier's slot on side -1), or `k_grapple` on side +1 with
///   `state.arm.item == k_grapple`; every field of `motion` finite.
/// \detail Body motion: `J`, `B0`, `V`, `hv`, `R` and `Q` follow the chest of `T`; `B1` and `T1`
///   are world-referenced. So the hang end rides on the chest and the drawn end is the same for
///   every `motion`. Clearance, rail contact, evenness and detour over the path are measured, not
///   met; see `armReadyViolations` of animation/arm_layout.hpp. Pure.
[[nodiscard]] ArmReadyPose armReadyPose(PlayerState const& state, WeaponAim const& aim, double side,
                                        weapon::WeaponType type, double tau,
                                        BodyMotion const& motion = {});

}  // namespace unbound
