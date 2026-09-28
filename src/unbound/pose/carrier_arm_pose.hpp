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

/// \brief The carrier arms of `state` for `aim` at `now`, in the order small left, small right,
///   medium left, medium right, large; absent carriers (`segment_count == 0` in
///   `suitGeometry(state.suit_type).carriers`) skipped.
/// \pre `aim.frame` unit; `state.suit_type` valid; `state.slots.current`, `state.slots.previous`
///   < `k_inventory_slot_count`.
/// \detail With `h = detail::headingBasis(aim.frame)`: `joint[0]` is `detail::bodyPoint(state, h,
///   root)` with `root` the carrier's (`mirroredAcrossRight` of it for a left member).
///   `segment_radius` is the carrier's, `segment_count` 3 for a pair member and 2 for the large
///   arm. Consecutive joints are exactly `segment_length` apart (relative 1e-6). Target: if a
///   numbered slot `s` (`k_weapon_1..4`, the first such) has `carrierClass(state.suit_type,
///   state.loadout.weapons, s) == carrier` and `B = weaponBoxPoses(state, aim, now)[s]` is set,
///   with `(x, y, z) = B.half_extents`: right member `B.center + B.right*x`, left member
///   `B.center - B.right*x`, large arm `B.center - B.forward*z - B.up*y`; so the arms follow the
///   box at rest, through the switch blend both ways and while firing. Otherwise the fold target
///   (pair member: `joint[0] - h.horizontal*L - world_up*L`; large arm: `joint[0] -
///   h.horizontal*L`, `L = segment_length`). Pair members: `solvePosture(spec, joint[0], target,
///   hint)` with `spec` = three segments of `L`, bends <= 160 deg at both hinges, a 170 deg root
///   cone about world down (`rest_direction (0, 0, -1)`), a 40 rad/s rate cap, and `hint` the
///   straight-down chain from `joint[0]` (joints `L`, `2L`, `3L` below it); the effector is within
///   `k_arm_chain_target_tolerance_mm` of a target inside reach and limits. Large arm:
///   `solveTwoBone(joint[0], target, L, L, world_up - h.right)` (elbow up and out); the effector is
///   on a target within `2L` (1e-6 mm). Pure, deterministic, stateless: two calls with the same
///   arguments give identical bits.
[[nodiscard]] CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim,
                                              TickPoint now);

}  // namespace unbound
