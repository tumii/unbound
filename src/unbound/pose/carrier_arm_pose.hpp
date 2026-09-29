#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/modelling/suit/body.hpp"

// The robotic carrier arms that hold every carried weapon (PLAN-weapon-carrier-arms,
// PLAN-utility-arm-rig): the small and medium pairs of thin five-segment arms on the backpack's
// sides, which hold their guns at rest centrally behind the pack and hand each gun to the right
// hand beside the flank, and the heavy's large arm, rooted on the pack's top front edge near the
// left corner
// (`derivedCarrierArms`) with the utility arm's first two segment lengths, which holds the large
// weapon hanging, through a switch and fired. Posed every frame on the drawn weapon boxes of
// :weapon. Presentation only; no simulation code reads it. Pure, a function of state (plus a
// caller-supplied aim and time) alone, so a joined client draws the same.
namespace unbound {

/// \brief One posed carrier arm: `joint[0]` the root .. `joint[segment_count]` the effector,
///   world space; which carrier (`k_small`, `k_medium`, `k_large`) and side (`k_left`/`k_right`
///   member of a pair, `k_left` for the large arm); drawn `segment_radius`. Joints past
///   `segment_count` are zero.
struct CarrierArmPose {
    weapon::WeaponCategoryType carrier = weapon::WeaponCategoryType::k_none;
    BodySide side = BodySide::k_center;
    std::array<Vec3<Length>, 6> joint{};
    std::uint8_t segment_count = 0;
    Length segment_radius{};
};

/// \brief Every present carrier arm of a suit (at most 5: small pair, medium pair, large arm);
///   the first `count` entries of `arms` are used.
struct CarrierArmPoses {
    std::array<CarrierArmPose, 5> arms{};
    std::size_t count = 0;
};

/// \brief The carrier arms of `state` for `aim` at `now`, in the order small left, small right,
///   medium left, medium right, large; absent carriers (`segment_count == 0` in
///   `suitGeometry(state.suit_type).carriers`) skipped.
/// \pre `aim.frame` unit; `state.suit_type` valid; `state.slots.current`, `state.slots.previous`
///   < `k_inventory_slot_count`.
/// \detail With `h = detail::headingBasis(aim.frame)`, `world_up = (0, 0, 1)`, `P =
///   detail::bodyPoint(state, h, .)`, `t = slotSwitchProgress(state, now)` and `boxes =
///   weaponBoxPoses(state, aim, now)`. A carrier's slot `s` is the first numbered slot
///   (`k_weapon_1..4`) with `carrierClass(state.suit_type, state.loadout.weapons, s) ==
///   carrier`; `B = boxes[s]`, `(x, y, z) = B.half_extents`.
///
///   Pair member (side sign `c` = +1 right, -1 left; `L`, `r` the pair's `segment_length` and
///   `segment_radius`; root `R = P(root)` with `root` the pair's, `mirroredAcrossRight` of it for
///   the left member), `segment_count` 5:
///   - `joint[0] = R`, `joint[1] = R + h.right * (c * r) - h.horizontal * sqrt(L^2 - r^2)` (the
///     waypoint: straight back along the pack's side, ending behind the pack).
///   - Folded: with `q = backpack_half.up * 2 / 3` (integer mm) and `v = -q` for the small pair,
///     `+q` for the medium pair, `joint[k+1] = joint[k] + h.horizontal * σ_k * sqrt(L^2 - (v/4)^2)
///     + world_up * v/4` with `σ = (+1, -1, +1, -1)` for `k = 1..4`: a flat zigzag in the vertical
///     plane `c * r` outward of the root, down (small) or up (medium) by `q` in total.
///   - Target `T`: the left member takes the rear-face centre `B.center - B.forward * z`, the right
///     member the muzzle-end centre `B.center + B.forward * z`, while the pair holds the gun: at
///     rest (`s` is neither the current slot nor the just-left previous slot with `t < 1`), in the
///     pair's half of a switch into `s` (`s` current, `t <= 1/2`) and in the pair's half of a
///     switch away from `s` (`s` the just-left previous slot, `1/2 <= t < 1`). Otherwise (the gun
///     drawn, the human half of a switch, an empty carrier) there is no target and the member is
///     folded.
///   - With a target and `d = |T - joint[1]| <= 4L`: `joint[1..5] = solveChain(joint[1], T, {L,
///     L, L, L}, hint_n)` for the first of 24 stand-off directions `n` that clears, else the best
///     one. The directions are unit vectors orthogonal to `u = unit(T - joint[1])`: `n_0` is
///     `-h.horizontal` made orthogonal to `u` and normalised (`c * h.right` made orthogonal to
///     `u` if that is shorter than 1e-9), `b = cross(u, n_0)`, and candidate `k = 0..23` is `n_0
///     cos(phi) + b sin(phi)` with `phi = s_k * 15 degrees`, `s = 0, 1, -1, 2, -2, ..., 12`. The
///     hint is `hint_n[k] = joint[1] + u * (d k / 4) + n * a * (k == 0 || k == 4 ? 0 : 1)`, `a =
///     sqrt(L^2 - (d/4)^2)`: the three inner joints stand off the chord along `n` (the hint's own
///     lengths are not exact; `solveChain` re-lengthens). A candidate clears when no sample of its
///     segments `joint[1..5]` (41 per segment) lies inside the `k_chest`, `k_abdomen` or
///     `k_backpack` box of `suitBody` (placed like `bodyPartPoses`), when at rest (the pair's slot
///     neither current nor the just-left previous slot) every `joint[1..5]` lies within
///     `backpack_half.right + 2 * segment_radius` of the mirror plane, and no sample lies within
///     5 mm of the inside of another pair-carried slot's `weaponBoxPoses` box. Otherwise the
///     candidate with the smallest (torso depth or width excess, then rest-box depth + 5 mm, both
///     floored at 0) is taken, earliest on ties. When `joint[1]` itself lies within 5 mm of the
///     inside of such a box no candidate can clear, and candidate 0 is taken without solving the
///     others. The effector is on `T` within
///     `k_arm_chain_target_tolerance_mm` (for every reach-set weapon at rest and at the hand-over
///     pose). A target beyond `4L` leaves the member folded (the left member at the hand-over pose
///     on the right flank, typically).
///   Clearance (checked 2026-09-29 at pitches -45..+45 in 15-degree steps for every reach-set
///   weapon): at rest, folded, at the hand-over pose and fired, no point of a pair member's segment
///   axes lies strictly inside the `k_chest` or `k_abdomen` part of `bodyPartPoses` or inside the
///   drawn `k_backpack` (its box narrowed at every height to the `backpackHalfRightAt` half width:
///   the pair roots sit on that slanted side, inside the box),
///   and at rest and folded every pair joint lies within `backpack_half.right + 2 *
///   segment_radius` of the mirror plane. Other rest boxes (criterion 16(c)): on the light and
///   heavy default loadouts, with each slot drawn in turn and settled (so every other pair-carried
///   slot at rest) and at the hand-over pose, at pitches -45..+45 in 15-degree steps, no point of a
///   pair member's segment axes lies inside the `idleWeaponPose` box of a slot the other pair
///   carries (the large weapon's box does not count). Not guaranteed on the medium default loadout
///   (re-checked 2026-09-29 with the class weapon envelopes, PLAN-weapon-models): the disc launcher
///   M rest box, 190 mm thick across the mirror plane, reaches the small pair's left waypoint
///   `joint[1]` (2 mm outside it, inside the 5 mm margin), so that member takes candidate 0 and its
///   segments pass through the box (about 87 mm deep) whenever the small pair holds its chaingun S
///   at rest; the medium pair no longer enters the chaingun S rest box.
///
///   Large arm (the two-segment weapon arm on side -1, `segment_count` 2): the joints of
///   `weaponArmPose(state, aim.frame, -1, B, g)` with `g* = firingGripParameter(state, aim.frame,
///   -1, firingWeaponPose(state, aim, s))`: `g = -z + (g* + z) * t` while `s` is current (`g*` once
///   the switch is done), `g = -z + (g* + z) * (1 - t)` while it is the just-left previous slot
///   (`t < 1`), `g = -z` otherwise (the hanging weapon's rear end). It never hands over. Without a
///   large weapon: `armForward(weaponArmRoot(state, aim.frame, -1), aim.frame,
///   armKeyframeDirections(k_weapon_idle, suit, -1), detail::weaponArmSegmentLengths(suit), 2)`.
///
///   Consecutive joints are exactly their segment length apart (relative 1e-9). Pure,
///   deterministic, stateless: two calls with the same arguments give identical bits.
[[nodiscard]] CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim,
                                              TickPoint now);

}  // namespace unbound
