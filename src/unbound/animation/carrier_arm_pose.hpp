#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/body.hpp"

// The robotic carrier arms that hold every carried weapon (PLAN-weapon-carrier-arms,
// PLAN-utility-arm-rig, PLAN-weapon-stow-and-equip): the small and medium pairs of thin
// five-segment arms on the backpack's sides, which hold their guns stowed flat across the back
// front and aft and swing each gun around the hips into the hands and back, and the heavy's large
// arm, rooted on the pack's top front edge near the left corner (`derivedCarrierArms`) with the
// utility arm's first two segment lengths, which clamps a large weapon's rail in its claws at the
// rail's front while it hangs and slides the gun back through them to the rail's rear third as
// it is drawn (PLAN-large-weapon-rail). Posed every frame on the drawn weapon boxes of :weapon.
// Presentation only; no simulation code reads it. Pure, a function of state (plus a
// caller-supplied aim and time) alone, so a joined client draws the same.
namespace unbound {

/// \brief One posed carrier arm: `joint[0]` the root .. `joint[segment_count]` the effector,
///   world space; which carrier (`k_small`, `k_medium`, `k_large`) and side (`k_left`/`k_right`
///   member of a pair, `k_left` for the large arm); drawn `segment_radius`. Joints past
///   `segment_count` are zero. `holding` (PLAN-robot-grippers): true for a pair member that is on a
///   target (the gun's front or aft end, by `carrierArmPoses`' rules, within its `4L` reach) and
///   false otherwise (folded, or a side-arm draw's member reaching toward an end beyond `4L`); true
///   for the large arm exactly when its carrier's slot is occupied (a weapon box exists for the
///   slot `carrierArmPoses` documents).
struct CarrierArmPose {
    weapon::WeaponCategoryType carrier = weapon::WeaponCategoryType::k_none;
    BodySide side = BodySide::k_center;
    std::array<Vec3<Length>, 6> joint{};
    std::uint8_t segment_count = 0;
    Length segment_radius{};
    bool holding = false;
};

/// \brief Every present carrier arm of a suit (at most 5: small pair, medium pair, large arm);
///   the first `count` entries of `arms` are used.
struct CarrierArmPoses {
    std::array<CarrierArmPose, 5> arms{};
    std::size_t count = 0;
};

/// \brief The claw hub centre on a `k_large` weapon of `type` posed as `box`, at grip parameter
///   `g` along the rail: `box.center + box.forward * clamp(g, -g_max, g_max) + box.up * (-(G.up +
///   2 * q.up) + c.hub_offset.up)` with `G = weaponGripHalfExtents(type)`, `q =
///   k_weapon_rail_half_section` (so `-(G.up + 2 * q.up)` is the rail's bottom face, `weaponRail`),
///   `c = railClaw(k_utility_arm_segment_radius, q)` and `g_max = G.forward -
///   c.saddle_half.forward` (the claws' saddle never leaves the rail); mm as `weaponFrameVec`
///   converts them. So the anchor lies on the rail's bottom-face centre line pushed
///   `-c.hub_offset.up` away from the gun along `-box.up`, and it moves rigidly with `box`. Reads
///   only `box`'s centre and axes, never `box.half_extents`. Pure. Declared here rather than in
///   gripper_pose.hpp (which includes this header and `railClawPose`) because `carrierArmPoses`
///   targets it.
/// \pre `type` of category `k_large` (so `weaponRail(type, k_large)` is engaged); `box`'s axes unit
///   and orthogonal.
[[nodiscard]] Vec3<Length> railClawAnchor(WeaponBoxPose const& box, weapon::WeaponType type,
                                          Length g);

/// \brief The carrier arms of `state` for `aim` at `now`, in the order small left, small right,
///   medium left, medium right, large; absent carriers (`segment_count == 0` in
///   `suitGeometry(state.suit_type).carriers`) skipped.
/// \pre `aim.frame` unit; `state.suit_type` valid; `state.slots.current`, `state.slots.previous`
///   < `k_inventory_slot_count`; every field of `motion` finite.
/// \detail With `Sk = torsoSkeletonPose(state, aim.frame, motion)` and `Q` its chest bone:
///   `h.right = Q.right`, `h.horizontal = Q.forward`, `world_up = Q.up` (with the zero motion
///   exactly the heading basis `detail::headingBasis(aim.frame)` and world up), `P =
///   restPointOn(suit, Sk, k_chest, .)` (with the zero motion the point `detail::bodyPoint`
///   places at `headingBasis(aim.frame)`, within 1e-6 mm), `t = slotSwitchProgress(state, now)`,
///   `t_out = slotStowProgress(state, now)` and `boxes = weaponBoxPoses(state, aim, now, motion)`.
///   Every rule below for `s` as the current slot (equip) reads `t`; every rule for `s` as the
///   just-left previous slot (unequip) reads `t_out` in place of `t`, its window being `t_out < 1`
///   (the two are equal unless the current slot is the side-arm carrier's or the arm slot). A
///   carrier's slot `s` is the first numbered slot (`k_weapon_1..4`) with
///   `carrierClass(state.suit_type, state.loadout.weapons, s) == carrier`; `B = boxes[s]`, `(x, y,
///   z) = B.half_extents`.
///
///   Pair member (side sign `c` = +1 right, -1 left; `L`, `r` the pair's `segment_length` and
///   `segment_radius`; root `R = P(root)` with `root` the pair's, `mirroredAcrossRight` of it for
///   the left member), `segment_count` 5:
///   - `joint[0] = R`, `joint[1] = R + h.right * (c * r) - h.horizontal * sqrt(L^2 - r^2)` (the
///     waypoint: straight back along the pack's side, ending behind the pack).
///   - Folded: with `v = +2r` for the small pair and `-2r` for the medium pair, `joint[k+1] =
///     joint[k] + h.horizontal * σ_k * sqrt(L^2 - (v/4)^2) + world_up * v/4` with `σ = (+1, -1,
///     +1, -1)` for `k = 1..4`: a flat zigzag in the vertical plane `c * r` outward of the root,
///     lying along the pack's side edge the pair is mounted on and stepping two segment radii in
///     total toward the pack's interior height (the small pair up from the bottom edge, the medium
///     pair down from the top edge; fix round 3: no member above the pack's top or below its
///     bottom).
///   - Target `T` (which member holds what, PLAN-weapon-stow-and-equip): the gun's ends are
///     `front = B.center + B.forward * z` and `aft = B.center - B.forward * z`. The front member
///     is the small pair's left member and the medium pair's right member (the stowed gun points
///     left resp. right, so its front is on that side), the aft member the other one.
///     At rest (`s` neither the current slot nor the just-left previous slot with `t < 1`): the
///     front member on `front`, the aft member on `aft`. Equip (`s` current): the aft member on
///     `aft` while `t <= 1/2` (it swings the gun down past the hip into the hand); the front
///     member on `front` only at `t == 0` (it lets go as the switch starts); both folded after
///     `1/2` and once the switch is done. Unequip (`s` the just-left previous slot, `t < 1`): both
///     folded while `t < 1/2` (a human hand holds the gun then, `humanArmPoses`); the front member
///     on `front` from `t >= 1/2` (it takes the gun beside the other flank and brings it back
///     around the other hip); the aft member folded until the switch ends (at `t = 1` the rest
///     rule takes over). When the gun comes back along its own equip path
///     (`returnsBesideOwnFlank`: the current slot needs the hand of the other flank, e.g. every
///     direct small<->medium switch) the roles swap: the aft member on `aft` from `t >= 1/2` (it
///     takes the gun at the hand-over key beside its own flank), the front member folded until
///     the switch ends. So at every `t` of an unequip but a side-arm draw's (below) one holder has
///     the gun: a human hand for `t < 1/2`, a pair member from `1/2`.
///     Side-arm draw (developer playtest 2026-10-01: the side-arm hand lets go of the outgoing gun
///     at once): when `carrierClass` of the current slot is `k_side_arm` and `s` is the just-left
///     previous slot (`t_out < 1`), the gun runs its equip path backwards, compressed
///     (`unequipSwingPose`: at the hand-over key once `t_out` reaches the side-arm draw's share of
///     the stow), and the aft member, the one that holds it along that path in an equip, targets
///     its end of `B` for every `t_out < 1`, from `t_out = 0` (reaching straight toward it while it
///     is beyond `4L`, below); the front member is folded until the switch ends. No human hand
///     holds the gun then (`humanArmPoses`). Every other incoming carrier, the arm slot included,
///     keeps the hand-over above.
///     An empty carrier, or a member outside its window: no target, folded.
///   - With a target and `d = |T - joint[1]| <= 4L`: `joint[1..5] = solveChain(joint[1], T, {L,
///     L, L, L}, hint_n)` for the first of 24 stand-off directions `n` that clears, else the best
///     one. The directions are unit vectors orthogonal to `u = unit(T - joint[1])`: `n_0` is
///     `-h.horizontal` made orthogonal to `u` and normalised (`c * h.right` made orthogonal to
///     `u` if that is shorter than 1e-9), `b = cross(u, n_0)`, and candidate `k = 0..23` is `n_0
///     cos(phi) + b sin(phi)` with `phi = s_k * 15 degrees`, `s = 0, 1, -1, 2, -2, ..., 12`. The
///     hint is `hint_n[k] = joint[1] + u * (d k / 4) + n * a * (k odd ? 1 : 0)`, `a = sqrt(L^2 -
///     (d/4)^2)`: a zigzag whose joints 2 and 4 stand off the chord along `n` and joint 3 lies on
///     it, every hint segment exactly `L` long (PLAN-weapon-stow-and-equip: with the stows close
///     to the waypoints the former hint, all three inner joints stood off, folded a joint forward
///     into the pack). A candidate clears when no sample of its
///     segments `joint[1..5]` (41 per segment) lies inside the `k_chest`, `k_abdomen` or
///     `k_backpack` box of `suitBody` (placed like `bodyPartPosesOn(state, Sk)`), when at rest
///     (the pair's slot neither current nor the just-left previous slot) every `joint[1..5]` lies
///     within `max(backpack_half.right, z) + 2 * segment_radius` of the mirror plane (the plane
///     through `Q.origin` normal to `Q.right`; a stowed gun longer
///     than the pack is wide reaches past its side), and no sample lies within
///     5 mm of the inside of another pair-carried slot's `weaponBoxPoses` box (the other pair's
///     stow, or its gun mid-switch). Otherwise the
///     candidate with the smallest (torso depth or width excess, then rest-box depth + 5 mm, both
///     floored at 0) is taken, earliest on ties. When `joint[1]` itself lies within 5 mm of the
///     inside of such a box no candidate can clear, and candidate 0 is taken without solving the
///     others. At rest and at the swing keys each holding member meets (equip: `k_hip_down` at
///     `t = 1/4`, `k_hand_over` at `t = 1/2`; unequip: `k_hand_back` at `t = 1/2`, `k_hip_up` at
///     `t = 3/4`) its effector is on `T` within `k_arm_chain_target_tolerance_mm` for every weapon
///     of its reach set but the ball launcher (small pair: side arm and small; medium pair: side
///     arm, small and medium) on every suit at level aim (the pair lengths are chosen for it,
///     `k_suit_geometries`). A target beyond `4L` leaves the member folded, except for the
///     holding member of a side-arm draw: it is solved the same way, so its chain points straight
///     toward the target (`solveChain` with `d >= 4L`), and `holding` is false while the target is
///     beyond `4L`.
///   Clearance (checked 2026-09-29 at pitches -45..+45 in 15-degree steps for every reach-set
///   weapon): at rest, folded and fired, no point of a pair member's segment axes lies strictly
///   inside the `k_chest` or `k_abdomen` part of `bodyPartPoses` or inside the drawn `k_backpack`
///   (its box narrowed at every height to the `backpackHalfRightAt` half width: the pair roots sit
///   on that slanted side, inside the box); folded every pair joint lies within
///   `backpack_half.right + 2 * segment_radius` of the mirror plane, at rest within `max(
///   backpack_half.right, z) + 2 * segment_radius` (`z` the stowed gun's half length). Other stows:
///   on the light, medium and heavy default loadouts, with each slot drawn in turn and settled (so
///   every other pair-carried slot stowed), at pitches -45..+45 in 15-degree steps, no point of a
///   pair member's segment axes (every segment, folded members included) lies inside the
///   `idleWeaponPose` box of a slot the other pair carries (the large weapon's box does not
///   count): the small pair's root on the pack's bottom side edge and the medium pair's on its top
///   side edge (fix round 2) keep their first segments and folds below and above the stows.
///
///   Large arm (the two-segment weapon arm on side -1, `segment_count` 2; draft "heavy slot
///   assumes a rail attached to the weapons bottom"): the joints of `weaponArmPoseAt(state,
///   aim.frame, -1, G, motion)` with `G = A + (J - A) * τ` and `τ = t` while `s` is current (1
///   once the switch is done), `1 - t` while it is the just-left previous slot (`t < 1`), 0
///   otherwise. For a `weapon` of category `k_large` (`weapon::describe(weapon).category`; it
///   rides a rail, `weaponRail`): `A = railClawAnchor(B, weapon, g - s)` (the claws' saddle on the
///   rail's front end; `g = weaponGripHalfExtents(weapon).forward`, `s = railClaw(
///   k_utility_arm_segment_radius, k_weapon_rail_half_section).saddle_half.forward`) and `J =
///   railClawAnchor(B, weapon, -(g * 2 / 3))` (the rail's rear third, where a trigger box sits on
///   the other guns), `g * 2 / 3` in integer mm truncated as `weaponTriggerBox`'s offset; so at
///   rest the claws hold the hanging gun (`hangingWeaponPose`) at the front of its rail, and as
///   the gun blends to the firing pose it slides back through them until they sit at the rail's
///   rear third. For any other weapon on the large carrier (a smaller gun `carrierClass` puts
///   there): `A = armGripPoint(B, +z)` the front of the box's bottom face and `J =
///   triggerGripPoint(B, weapon)`, sliding to the trigger. For a `k_large` weapon with `g >= 3 *
///   s` (every one of today's catalogue: `g` 300 mm, `s` 70 mm) neither grip parameter is clamped,
///   so `G = railClawAnchor(B, weapon, (g - s) + (-(g * 2 / 3) - (g - s)) * τ)` (up to
///   floating-point rounding): at every `τ` the target lies on the claw-anchor line (parallel to
///   the rail's bottom-face centre line, `-c.hub_offset.up` below it, `railClawAnchor`) between
///   `A` and `J`, and the claws' saddle stays on the rail. Reach (promises), on every suit with a
///   large carrier, for every weapon of category `k_large`: at rest (its slot neither current nor
///   the just-left previous slot) the effector is on `A` within 1e-6 mm at yaw 0, pitch 0
///   (measured 2026-10-01 at every pitch -45..+45 in 15-degree steps: the hanging gun rides on
///   the chest, so `A` stays within reach); and the drawn anchor `J` of the drawn, settled gun is
///   reached (effector on it within 1e-6 mm) at yaw 0, pitch 0. Measured, not a
///   promise (throwaway probe of 2026-10-01, PLAN-large-weapon-rail, heavy, yaw 0, pitches
///   -45..+45 in 15-degree steps): the chaingun L and the mortar at >= -30 degrees (short by 39
///   and 7 mm at -45), the grenade launcher L at >= -15 (33, 85 mm short at -30, -45), the
///   impalers L at >= 0 (9, 62, 114 mm short at -15, -30, -45), the disc launcher L at >= 0 (29,
///   83, 135) and the shuriken launcher L at >= 0 (32, 86, 138); below, the arm stretches straight
///   toward `J`. A smaller gun on the large carrier (shorter, so its trigger lies further forward
///   of the mount) reaches its trigger only at upward pitches (measured 2026-09-29). It never
///   hands over. With the large carrier's slot empty: `armForward(weaponArmRoot(state,
///   aim.frame, -1, motion), Q, armKeyframeDirections(k_weapon_idle, suit, -1),
///   detail::weaponArmSegmentLengths(suit), 2)`.
///
///   Consecutive joints are exactly their segment length apart (relative 1e-9). Pure,
///   deterministic, stateless: two calls with the same arguments give identical bits.
///
///   Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. For every `motion`, with `C` the rigid map that takes the rest chest frame onto the
///   posed one: `joint[0]` of every arm, `joint[1]` of every pair member, and every joint of a
///   folded member, are `C` of their zero-motion points; the large arm's `joint[1]` and `joint[2]`
///   are `C` of theirs whenever its target is (no large weapon, or its slot neither current nor the
///   just-left previous slot: the hanging gun rides on the chest), while a drawn gun's drawn
///   target (claw anchor or trigger) is world-referenced; a holding pair member's effector is on
///   its target within `k_arm_chain_target_tolerance_mm` whenever it was at zero motion and the
///   target is still within `4L` of `joint[1]`.
[[nodiscard]] CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim,
                                              TickPoint now, BodyMotion const& motion = {});

}  // namespace unbound
