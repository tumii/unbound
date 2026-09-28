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

// The robotic carrier arms that hold every carried weapon (PLAN-weapon-carrier-arms): the small
// and medium pairs of thin three-segment arms on the backpack's sides and the heavy's short
// two-segment large arm on its top left, each posed every frame to reach its weapon's attach
// points on the drawn box (rest, switch blend, firing) or folded when its carrier is empty.
// Presentation only; no simulation code reads it. Pure, a function of state (plus a
// caller-supplied aim and time) alone, so a joined client draws the same.
namespace unbound {

/// \brief One posed carrier arm: `joint[0]` the root .. `joint[segment_count]` the effector,
///   world space; which carrier (`k_small`, `k_medium`, `k_large`) and side (`k_left`/`k_right`
///   member of a pair, `k_left` for the large arm); drawn `segment_radius`. Joints past
///   `segment_count` are zero.
struct CarrierArmPose {
    weapon::WeaponCategoryType carrier = weapon::WeaponCategoryType::k_none;
    BodySide side = BodySide::k_center;
    std::array<Vec3<Length>, 4> joint{};
    std::uint8_t segment_count = 0;
    Length segment_radius{};
};

/// \brief Every present carrier arm of a suit (at most 5: small pair, medium pair, large arm);
///   the first `count` entries of `arms` are used.
struct CarrierArmPoses {
    std::array<CarrierArmPose, 5> arms{};
    std::size_t count = 0;
};

/// \brief How strongly a reaching pair member's first segment leans outward (along the member's
///   own side of `heading.right`, relative to the unit direction toward its target) while its
///   target lies behind the backpack's rear face.
inline constexpr double k_carrier_outward_weight_back = 1.0;

/// \brief The same lean while the target lies at or in front of the chest's front face; between
///   the two faces it is interpolated linearly in the target's body-frame `forward`.
inline constexpr double k_carrier_outward_weight_front = 3.0;

/// \brief How strongly a reaching pair member's first segment leans up (world up, relative to the
///   unit direction toward its target), and how much world up its elbow hint gets on top of the
///   unit outward direction.
inline constexpr double k_carrier_lift_weight = 0.5;

/// \brief The carrier arms of `state` for `aim` at `now`, in the order small left, small right,
///   medium left, medium right, large; absent carriers (`segment_count == 0` in
///   `suitGeometry(state.suit_type).carriers`) skipped.
/// \pre `aim.frame` unit; `state.suit_type` valid; `state.slots.current`, `state.slots.previous`
///   < `k_inventory_slot_count`.
/// \detail With `h = detail::headingBasis(aim.frame)`, `world_up = (0, 0, 1)`, `P` =
///   `detail::bodyPoint(state, h, .)` and `L` the carrier's `segment_length`: `joint[0] = R =
///   P(root)` with `root` the carrier's (`mirroredAcrossRight` of it for a left member).
///   `segment_radius` is the carrier's, `segment_count` 3 for a pair member and 2 for the large
///   arm; joints past `segment_count` are zero. Consecutive joints are exactly `L` apart
///   (relative 1e-6).
///
///   Target: if a numbered slot `s` (`k_weapon_1..4`, the first such) has
///   `carrierClass(state.suit_type, state.loadout.weapons, s) == carrier` and `B =
///   weaponBoxPoses(state, aim, now)[s]` is set, with `(x, y, z) = B.half_extents`: the pair's
///   left member holds the gun at its bottom, `T = B.center - B.forward*z` (the rear face's
///   centre), its right member steadies the muzzle end, `T = B.center + B.forward*z` (the gun is
///   fired from the right, so the right member takes the end that swings forward; at rest the
///   left member crosses low behind the backpack or stays on its own side, the right member reaches
///   up, and the two never cross); the large arm `T = B.center - B.forward*z - B.up*y`.
///
///   Hand-over (developer 2026-09-28): a pair has no target -- it folds -- while `s` is
///   `state.slots.current` and `slotSwitchProgress(state, now) == 1` (the weapon is drawn and the
///   switch done: held and fired by the human arms). So a pair follows the blended box through a
///   switch into its weapon, lets go and folds when the switch completes, and takes the box back
///   from the first tick of a switch away from it (the blend from the held pose) to carry it to the
///   rest. The large arm never hands over: it stays attached to the large weapon, drawn or not.
///
///   Reaching pair member (side sign `c` = +1 right, -1 left): the first segment leans outward
///   along the member's own flank. With `u = unit(T - R)`, `w` the lean weight
///   (`k_carrier_outward_weight_back` while `T` is behind the backpack's rear face,
///   `k_carrier_outward_weight_front` at or in front of the chest's front face, linear in `T`'s
///   body-frame `forward` between) and `d = unit(c*h.right*w + u +
///   world_up*k_carrier_lift_weight)`: `joint[1] = R + unit(d*(1 - t) + u*t)*L` with `t` the
///   smallest value in [0, 1] (bisection to 2^-40) for which `|T - joint[1]| <= 2L` (so `t = 0`
///   when `d` already leaves `T` within two segments). `joint[2]`, `joint[3]` are
///   `solveTwoBone(joint[1], T, L, L, n + world_up*k_carrier_lift_weight)` with `n` the horizontal
///   direction from the capsule axis out to the midpoint of `joint[1]` and `T` (`c*h.right` when
///   that midpoint is on the axis): the elbow bulges away from the torso and a little up. Hence the
///   effector is on `T` (1e-6 mm) whenever `|T - R| <= 3L` makes `t` reachable, in particular
///   whenever `T` is within 9/10 of the chain length (`3L`) of `R`; a target beyond `3L` (a smaller
///   weapon on a larger carrier, beyond criterion 2's reach set) takes `solveTwoBone`'s documented
///   fallback, the last two segments straight toward `T`.
///
///   Folded pair member (no target: an empty carrier or a handed-over weapon): a flat zigzag
///   against the backpack's side, in the vertical plane `c*h.right*segment_radius` outward of `R`,
///   along the heading: with `q = backpack_half.up*2/3` (integer mm; the distance from the small
///   root down to the backpack's bottom and from the medium root up to its top) and `v = -q` for
///   the small pair, `+q` for the medium pair: `joint[1] = R + c*h.right*r - h.horizontal*sqrt(L^2
///   - r^2)` (`r = segment_radius`), `joint[2] = joint[1] + h.horizontal*sqrt(L^2 - (v/2)^2) +
///   world_up*v/2`, `joint[3] = joint[1] + world_up*v`: behind the backpack, never below its bottom
///   (small) nor above its top (medium).
///
///   Large arm: target as above, else the fold target `R - h.horizontal*L`;
///   `solveTwoBone(R, target, L, L, world_up - h.right)` (elbow up and out); the effector is on a
///   target within `2L` (1e-6 mm), and a target beyond `2L` (a side arm or small weapon on the
///   large carrier) takes the straight stretched fallback.
///
///   Clearance: for every suit and every weapon of a carrier's reach set (small pair: side arm and
///   small; medium pair: small and medium; large arm: medium and large), at view pitches -45..+45
///   deg, in every pose outside a switch blend -- at rest (another slot drawn), folded (an empty
///   carrier) and with the weapon drawn and fired (the pair folded) -- no point of a pair member's
///   segment axes lies strictly inside the `k_chest`, `k_abdomen` or `k_backpack` part of
///   `bodyPartPoses(state, aim.frame)`, and at rest no pair joint lies below the backpack's
///   bottom. During a switch blend (`slotSwitchProgress < 1` with the carried slot current or
///   previous) the box passes through the body and this is not guaranteed (the switch path
///   around the torso is a follow-up).
///
///   Pure, deterministic, stateless: two calls with the same arguments give identical bits.
[[nodiscard]] CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim,
                                              TickPoint now);

}  // namespace unbound
