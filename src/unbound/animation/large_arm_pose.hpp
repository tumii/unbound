/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <optional>

#include "src/unbound/animation/body_motion.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The heavy's large carrier arm: the utility arm's mirror twin on the pack's top rear edge
// (`derivedCarrierArms`) with the weapon arm's segment lengths, which clamps the rail of any gun
// on it in its claws while it hangs muzzle up and slides it through them as it is drawn, by the
// rail rule of rail_arm.hpp. Posed every frame from the same ready pose as the large slot's drawn
// gun. Presentation only; no simulation code reads it. Pure, a function of state (plus a
// caller-supplied aim and time) alone, so a joined client draws the same.
namespace unbound {

/// \brief The large carrier arm at one instant: `joint[0]` its root, `joint[1]` its elbow,
///   `joint[2]` its effector (the claw anchor); drawn with `segment_radius`; `holding` true
///   exactly when its slot holds a gun.
struct LargeArmPose {
    std::array<Vec3<Length>, 3> joint{};
    Length segment_radius{};
    bool holding = false;
};

/// \brief The large carrier arm of `state` for `aim` at `now`; nullopt on a suit without a large
///   carrier (`suitGeometry(state.spawn.suit_type).carriers.large_arm.segment_count == 0`: the
///   light and the medium).
/// \pre `aim.frame` unit; `state.spawn.suit_type` valid; `state.live.slots.current`,
///   `presentation.previous_slot` < `k_inventory_slot_count`; every field of `motion` finite.
/// \detail With `t = slotSwitchProgress(state, now)`, `t_out = slotStowProgress(state,
///   presentation, now)`, its slot `s` the first numbered slot (`k_weapon_1..4`) whose
///   `carrierClass` is `k_large` and `w` the weapon there: the joints of `armReadyPose(state, aim,
///   -1, w, τ, motion).joint` (arm_ready_pose.hpp) with `τ = t` while `s` is the current slot (1
///   once the switch is done), `1 - t_out` while it is the just-left previous slot
///   (`presentation.previous_slot` differs from the current slot and `t_out < 1`), 0 otherwise;
///   `τ = 0` while `speedLanceOut(state)`, whatever the switch (the large gun hangs while both
///   hands hold the lance), matching `weaponBoxPoses`. So the arm and the large slot's
///   `weaponBoxPoses` gun are one ready pose. At `τ == 0` the arm is exactly the hang's forward
///   kinematics (its effector the hanging gun's claw anchor, `hangingWeaponPose`), at `τ == 1` the
///   drawn pose (`railArmSolve` with the claws on the drawn gun's grip, the elbow toward the hold's
///   pole, `railArmHoldHint` with side -1), and in between the effector follows the eased Bezier
///   through the mirrored via with the claws on the gun's rail (`armReadySolve`). `holding` is true
///   exactly when the slot is occupied. The settled ends are the layout's poses
///   (animation/arm_layout.hpp); the path's clearance, including the lockstep switch with the arm
///   slot, is checked by `armReadyViolations`, measured, not promised on the shipped rows. With no
///   gun on the large carrier: the same forward kinematics, `armForward(weaponArmRoot(state,
///   aim.frame, -1, motion), Q, armKeyframeDirections( k_weapon_idle, suit, -1),
///   detail::weaponArmSegmentLengths(suit), 2)` with `Q` the chest bone of
///   `torsoSkeletonPose(state, aim.frame, motion)`. Consecutive joints are exactly their segment
///   length apart (relative 1e-9); `segment_radius` is the large arm's
///   (`k_utility_arm_segment_radius`).
///
///   Pure, deterministic, stateless: two calls with the same arguments give identical bits.
///
///   Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest), world-referenced ones do not. With the
///   zero motion the result is the unmoved pose. For every `motion`, with `C` the rigid map that
///   takes the rest chest frame onto the posed one: `joint[0]` is `C` of its zero-motion point;
///   `joint[1]` and `joint[2]` are `C` of theirs whenever its gun's box is (no gun, its slot
///   neither current nor the just-left previous slot, or the lance out: the hanging gun rides on
///   the chest), while a
///   drawn gun's box is world-referenced.
/// \todo ISSUE 26-09-15-09 Carrier, gripper and utility arm rig nits
/// \todo ISSUE 26-10-05-01 Thruster/pack/carrier measured residuals
/// \todo ISSUE 26-10-06-04 Utility arm and body proportion measured residuals
/// \todo ISSUE 26-10-18-10 Large-carrier guns: upper-left view block, hidden claws
/// \todo ISSUE 26-09-29-11 Large draw clearance and rail grip precision
[[nodiscard]] std::optional<LargeArmPose> largeArmPose(PlayerState const& state,
                                                       WeaponAim const& aim, TickPoint now,
                                                       BodyMotion const& motion = {},
                                                       AgentPresentation const& presentation = {});

}  // namespace unbound
