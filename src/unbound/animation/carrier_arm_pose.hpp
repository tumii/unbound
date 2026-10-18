#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The robotic carrier arms that hold every carried weapon: the small and medium pairs of thin
// flat-linked arms on the backpack's side edges, which hold their guns stowed flat across the back
// at both ends, fold flat as a stack when the gun is in the hands, and hand a gun to the right hand
// beside the right hip and take one back from the left hand beside the left hip; and the heavy's
// large arm, the utility arm's mirror twin on the pack's top rear edge (`derivedCarrierArms`)
// with the weapon arm's segment lengths, which clamps the rail of any gun on it in its claws while
// it hangs muzzle up and slides it through them as it is drawn, by the rail rule of rail_arm.hpp.
// Posed every frame on the drawn weapon boxes of :weapon, with no clearance test at run time: the
// pairs' clearance and reach are measured, not promised, by the promise model
// (animation/carrier_layout.hpp), which still finds violations on every suit.
// Presentation only; no simulation code reads it. Pure, a function of state (plus a
// caller-supplied aim and time) alone, so a joined client draws the same.
namespace unbound {

/// \brief One posed carrier arm, world space: which carrier (`k_small`, `k_medium`, `k_large`)
///   and side (`k_left`/`k_right` member of a pair, `k_left` for the large arm), its
///   `segment_count`, `segment_radius` (for a pair half its link width: the clearance capsule of
///   every link) and `holding`. Entries past `segment_count` are zero.
///   - The large arm: `joint[0]` the root .. `joint[segment_count]` the effector, consecutive
///     joints one segment length apart; `link_end`, `link_normal` and `link_thickness` zero.
///   - A pair member (flat links joined by eccentric pins): `joint[k]` is link `k`'s start for `k
///     < segment_count` and `joint[segment_count]` the effector; `link_end[k]` link `k`'s end, so
///     `|link_end[k] - joint[k]|` is the pair's `segment_length` and `link_end[segment_count - 1]
///     == joint[segment_count]`; pin `k` (`1 <= k < segment_count`) runs from `link_end[k - 1]` to
///     `joint[k]`, `link_thickness` long; `link_normal[k]` the unit hinge axis, normal to link
///     `k`'s flat faces (orthogonal to the link), `link_thickness` the flat bar's thickness.
///   `holding`: true for a pair member whose effector is on a target within reach
///   (`carrierPairMemberPose`), false otherwise (folded, or a side-arm draw's member reaching
///   toward a target beyond reach); true for the large arm exactly when its carrier's slot is
///   occupied (a weapon box exists for the slot `carrierArmPoses` documents).
struct CarrierArmPose {
    weapon::WeaponCategoryType carrier = weapon::WeaponCategoryType::k_none;
    BodySide side = BodySide::k_center;
    std::array<Vec3<Length>, k_carrier_pair_max_segments + 1> joint{};
    std::uint8_t segment_count = 0;
    Length segment_radius{};
    bool holding = false;
    std::array<Vec3<Length>, k_carrier_pair_max_segments> link_end{};
    std::array<Vec3<double>, k_carrier_pair_max_segments> link_normal{};
    Length link_thickness{};
};

/// \brief Every present carrier arm of a suit (at most 5: small pair, medium pair, large arm);
///   the first `count` entries of `arms` are used.
struct CarrierArmPoses {
    std::array<CarrierArmPose, 5> arms{};
    std::size_t count = 0;
};

/// \brief Whether a pair rooted at height `root_up` (body frame) on `suit` folds upward: `2 *
///   root_up < L.backpack_bottom + L.backpack_top` (`L = bodyLandmarks` of the suit's
///   proportions), i.e. the root lies below the pack's mid height. Pure.
/// \pre `suit` valid.
[[nodiscard]] bool carrierPairFoldsUp(suit::SuitType suit, MilliMeterI32 root_up);

/// \brief One pair member posed on the chest frame `chest` (`Q`): side sign `c` (+1 for `side ==
///   k_right`, else -1), root `R = root` (world), the pair's `n = pair.segment_count` links of `L
///   = pair.segment_length`, `r = pair.segment_radius`, `τ = pair.link_thickness`; `carrier`,
///   `side`, `segment_count`, `segment_radius = r` and `link_thickness = τ` copied into the
///   result. It is computed as a polyline `P_0 = R`, `P_1 = W`, `P_2 .. P_n` and a unit chain
///   normal `ĉ`; link `k` (`0 <= k < n`) runs from `joint[k] = P_k + k τ ĉ` to `link_end[k] =
///   P_{k+1} + k τ ĉ` (every link exactly `L` long, each one thickness further along `ĉ` than the
///   one before), pin `k` (`k >= 1`) is `τ ĉ` long, `joint[n] = link_end[n - 1] = P_n + (n - 1) τ
///   ĉ` is the effector, and `link_normal[k]` is `ĉ` made orthogonal to link `k` and normalised
///   (`Q.up` made orthogonal to it if that is shorter than 1e-9, then `Q.forward`).
///   - Waypoint: `W = R + Q.right (c r) - Q.forward sqrt(L^2 - r^2)` (straight back along the
///     pack's side, `r` outward).
///   - Folded (no `target`, or a target beyond reach without `solve_beyond_reach`): with `d =
///     Q.up` when `fold_up`, else `-Q.up`, `P_{k+1} = P_k + d σ_k L` for `k = 1 .. n - 1`, `σ =
///     +1, -1, +1, ...`, and `ĉ = c Q.right`: consecutive free links (`k >= 1`) are exactly
///     antiparallel (`unit(link_end[k + 1] - joint[k + 1]) == -unit(link_end[k] - joint[k])`
///     within 1e-9), each lying flat on the previous one and offset from it by exactly
///     `link_thickness` along `c Q.right` (`joint[k + 1] = link_end[k] + c Q.right τ`); every
///     `link_normal[k]` with `k >= 1` is `c Q.right`. `holding` false.
///   - Holding `target` (`T`), with `m = n - 1` free links: `u = unit(T - W)` (`-Q.forward` when
///     `|T - W|` is below 1e-9 mm); the stand-off `n_s` is candidate `s = standoff` (`0 <= s <
///     k_carrier_standoff_count`): `n_0` is `-Q.forward` made orthogonal to `u` and normalised
///     (`c Q.right` made orthogonal to `u` if that is shorter than 1e-9), `b =
///     cross(u, n_0)`, `n_s = n_0 cos φ + b sin φ` with `φ = σ_s 15 degrees`, `σ = 0, 1, -1, 2, -2,
///     ..., 12` (index `s`); the hinge `h = cross(u, n_s)`, negated when `dot(h, c Q.right) < 0`;
///     the chain normal `ĉ = u α + h sqrt(1 - α^2)` with `α = min(1, m τ / |T - W|)` (1 when `|T
///     - W|` is below 1e-9 mm). The pins shift the effector by `m τ ĉ`, so the polyline is solved
///     to `T' = T - m τ ĉ`: `ĉ` is orthogonal to `n_s` and to `T' - W` (for `α < 1`), so the
///     chain plane through `W` spanned by them is normal to `ĉ`. Reached when `|T' - W| <= m L`.
///     Then (or, beyond reach, when `solve_beyond_reach`) `P_1 .. P_n = solveChain(W, T', {L x
///     m}, hint)` with the hint `hint[k] = W + v (k |T' - W| / m) + n_s a [k odd and k < m]`, `v
///     = unit(T' - W)` (`n_s` when `|T' - W|` is below 1e-9 mm), `a = sqrt(max(0, L^2 - (|T' -
///     W| / m)^2))`: inner joints alternately on the stand-off line and on the chord, every hint
///     segment `L` long except, for odd `m`, the last, which runs along the chord. The hint and
///     the target lie in the chain plane, so the solved links do too: every `link_normal[k]`
///     with `k >= 1` is `ĉ` and every pin lies along it. `holding` is true exactly when reached,
///     and then the effector lies within `k_arm_chain_target_tolerance_mm` of `T` whenever
///     `solveChain` puts `P_n` that close to `T'` (`solveChain`'s documented class: `|T' - W|` in
///     `[r_in + m L / 4, 9/10 m L]`). Beyond reach with `solve_beyond_reach` the chain points
///     straight toward `T'` (`holding` false).
///   Pure, deterministic; no clearance test.
/// \pre `chest` orthonormal; `3 <= pair.segment_count <= k_carrier_pair_max_segments`, `r <
///   L`; `standoff < k_carrier_standoff_count`.
[[nodiscard]] CarrierArmPose carrierPairMemberPose(BoneFrame const& chest,
                                                   weapon::WeaponCategoryType carrier,
                                                   BodySide side, Vec3<Length> const& root,
                                                   CarrierArmGeometry const& pair, bool fold_up,
                                                   std::optional<Vec3<Length>> const& target,
                                                   std::uint8_t standoff, bool solve_beyond_reach);

/// \brief The carrier arms of `state` for `aim` at `now`, in the order small left, small right,
///   medium left, medium right, large; absent carriers (`segment_count == 0` in
///   `suitGeometry(state.spawn.suit_type).carriers`) skipped.
/// \pre `aim.frame` unit; `state.spawn.suit_type` valid; `state.live.slots.current`,
///   `presentation.previous_slot` < `k_inventory_slot_count`; every field of `motion` finite.
/// \detail With `Sk = torsoSkeletonPose(state, aim.frame, motion)` and `Q` its chest bone (with
///   the zero motion exactly the heading basis `detail::headingBasis(aim.frame)` and world up),
///   `P = restPointOn(suit, Sk, k_chest, .)`, `t = slotSwitchProgress(state, now)`, `t_out =
///   slotStowProgress(state, presentation, now)` and `boxes = weaponBoxPoses(state, aim, now,
///   motion, presentation)`; the just-left previous slot is `presentation.previous_slot` (default:
///   an agent that never switched). Every
///   rule below for `s` as the current slot (equip) reads `t`; every rule for `s` as the
///   just-left previous slot (unequip) reads `t_out` in place of `t`, its window being `t_out < 1`
///   (the two are equal unless the current slot is the side-arm carrier's or the arm slot). A
///   carrier's slot `s` is the first numbered slot (`k_weapon_1..4`) with
///   `carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, s) == carrier`; `B =
///   boxes[s]`, `z = B.half_extents.z`.
///
///   Pair member (side `k_left` or `k_right`): `carrierPairMemberPose(Q, carrier, side, P(root),
///   pair, carrierPairFoldsUp(suit, pair.root.up), T, standoff, beyond)` with `pair` the suit's
///   `small_pair` or `medium_pair`, `root` the pair's root for the right member and
///   `mirroredAcrossRight` of it for the left one, `T` its target below (none: folded),
///   `standoff` the pair's `rest_standoff` at rest and its `key_standoff` otherwise, and `beyond`
///   true only for the holder of a side-arm draw. Each member holds the end of the gun that lies on
///   its own side at the stow: the small stow points left and the medium stow right, so with
///   `front = B.center + B.forward z` and `aft = B.center - B.forward z` the small pair's left
///   member and the medium pair's right member hold `front`, the other members `aft`. Which
///   members hold:
///   - At rest (`s` neither the current slot nor the just-left previous slot with `t_out < 1`):
///     both members, on the stow's two ends.
///   - Equip (`s` current): the right member while `t <= 1/2` (it carries the gun to the
///     hand-over key `k_hand_over` beside the right hip, where the right hand takes it at `t =
///     1/2`); the left member folded throughout; both folded after `1/2` and once the switch is
///     done.
///   - Unequip (`s` the just-left previous slot, `t_out < 1`): both folded while `t_out < 1/2` (a
///     human hand holds the gun then, `humanArmPoses`); from `t_out >= 1/2` the member on the
///     side of the gun's return key `K` (`unequipSwingPose`): the left member for `k_hand_back`
///     beside the left hip, the right member for `k_hand_over` when `returnsBesideOwnFlank`; the
///     other member folded until the switch ends (at `t_out = 1` the rest rule takes over).
///   - Side-arm draw (the side-arm hand lets go of the outgoing gun at once): when `carrierClass`
///     of the current slot is `k_side_arm` and `s` is the just-left previous slot (`t_out < 1`),
///     the right member (the gun returns to `k_hand_over`, `unequipSwingPose`) for every `t_out <
///     1`, from `t_out = 0`, solved even beyond reach (`holding` false while it is); the left
///     member folded.
///   - An empty carrier: both folded.
///   No clearance is tested at run time: the per-frame work of a pair is one `solveChain` per
///   holding member. Clearance and reach of the rest, folded and key poses are measured, not
///   promised, by the promise model's `carrierPairViolations` (animation/carrier_layout.hpp; the
///   residual per suit is stated on `k_suit_geometries`). The holding pose depends only on the
///   member's root, the chest frame, the pair geometry, the stored stand-off and the target: no
///   other stow solid, gun box or body part is read, so two states that differ only in the other
///   slots' guns give the same holding member (bit for bit) as long as its own target is the same.
///
///   Large arm (the two-segment weapon arm on side -1, the utility arm's mirror twin,
///   `segment_count` 2), its slot `s` occupied by weapon `w`: the joints of `armReadyPose(state,
///   aim, -1, w, τ, motion).joint` (arm_ready_pose.hpp) with `τ = t` while
///   `s` is current (1 once the switch is done), `1 - t_out` while it is the just-left previous
///   slot (`t_out < 1`), 0 otherwise, so the arm and the large slot's `weaponBoxPoses` gun are one
///   ready pose. At `τ == 0` the arm is exactly the hang's forward kinematics (its effector the
///   hanging gun's claw anchor, `hangingWeaponPose`), at `τ == 1` the drawn pose (`railArmSolve`
///   with the claws on the drawn gun's grip, the elbow toward the hold's pole, `railArmHoldHint`
///   with side -1), and in between the effector follows the eased Bezier through the mirrored via
///   with the claws on the gun's rail
///   (`armReadySolve`). `holding` is true exactly when the slot is occupied (and its box exists).
///   The settled ends are the layout's poses (animation/arm_layout.hpp); the path's clearance,
///   including the lockstep switch with the arm slot, is checked by `armReadyViolations`, measured,
///   not promised on the shipped rows. It never hands over. With the large carrier's slot empty:
///   the same forward kinematics, `armForward(weaponArmRoot(state, aim.frame, -1, motion), Q,
///   armKeyframeDirections(k_weapon_idle, suit, -1), detail::weaponArmSegmentLengths(suit), 2)`.
///   Its consecutive joints are exactly their segment length apart (relative 1e-9).
///
///   Pure, deterministic, stateless: two calls with the same arguments give identical bits.
///
///   Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. For every `motion`, with `C` the rigid map that takes the rest chest frame onto the
///   posed one: `joint[0]` of every arm, a pair member's `joint[0]` and `link_end[0]` (the
///   waypoint), and every joint, link end and link normal of a folded member, are `C` of their
///   zero-motion points and directions; the large arm's `joint[1]` and `joint[2]` are `C` of
///   theirs whenever its gun's box is (no gun, or its slot neither current nor the just-left
///   previous slot: the hanging gun rides on the chest), while a drawn gun's box is
///   world-referenced; a holding pair member's effector is on its target within
///   `k_arm_chain_target_tolerance_mm` whenever it was at zero motion and the shifted target is
///   still within reach of the waypoint.
/// \todo ISSUE 26-09-15-09 Carrier, gripper and utility arm rig nits
/// \todo ISSUE 26-09-28-16 Impaler holds and first-person view
/// \todo ISSUE 26-10-05-01 Thruster/pack/carrier measured residuals
/// \todo ISSUE 26-10-06-04 Utility arm and body proportion measured residuals
/// \todo ISSUE 26-10-18-10 Large-carrier guns: upper-left view block, hidden claws
[[nodiscard]] CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim,
                                              TickPoint now, BodyMotion const& motion = {},
                                              AgentPresentation const& presentation = {});

}  // namespace unbound
