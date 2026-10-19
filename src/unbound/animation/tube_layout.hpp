#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"

// The promise model of the tube switch: the guns a stow slot holds, a state that stows one of them
// there, and the clearance of its switch paths against the core body and the thruster orbs, the
// hands' reach at the keys and the tubes' stretch. Read by the tube search (tools/arm_layout
// --tubes) and the tube tests; never by the game.
namespace unbound {

/// \brief The gun box inflation every clearance below keeps: `k_stow_gap`, 5 mm.
inline constexpr double k_tube_gun_inflation_mm = 5.0;

/// \brief The clearance sampling step along a switch: 2 ms of the 150 ms switch (a fifth of the
///   10 ms tick), as a share of the switch.
inline constexpr double k_tube_sample_share = 2.0 / 150.0;

/// \brief The guns `suit`'s `slot` can stow: for `k_small` every side-arm and small weapon, for
///   `k_medium` every side-arm, small and medium weapon (a carrier holds its class and every class
///   below it), each the weapon table's order; empty when the suit has no such slot
///   (`tubeArm` nullopt). The ball launcher is left out (its 280 mm cone has no stow rule).
/// \pre `suit` valid.
[[nodiscard]] std::vector<weapon::WeaponType> tubeSlotGuns(suit::SuitType suit, StowSlot slot);

/// \brief A layout state: `state` stows the measured gun in its numbered slot `slot`.
struct TubeLayoutState {
    PlayerState state;
    InventorySlot slot;
};

/// \brief A state of `suit` at the origin facing +y (world `x` its right) whose numbered slot
///   carried by `slot`'s carrier holds `gun`, and that slot: the loadout fills the side-arm
///   carriers with pistols and, for `k_medium`, the small carriers with chainguns S at the lower
///   positions, then `gun`; nullopt when no such loadout puts `gun` on that carrier (so
///   `tubeSlotOf` of the returned slot is always `slot`). Nothing else of the state is set (no
///   switch, current slot melee). Pure.
/// \pre `suit` valid.
[[nodiscard]] std::optional<TubeLayoutState> tubeLayoutState(suit::SuitType suit, StowSlot slot,
                                                             weapon::WeaponType gun);

/// \brief The measured switch paths of one gun on one slot.
/// \detail Every clearance is the least, over the samples, of the signed distance (mm) from the
///   surface of the gun box (its folded envelope `weaponFoldedHalfExtents` about the posed box's
///   rear-face centre: an impaler's unfolding limbs are the hold table's to clear, not this
///   model's) (sampled on a grid of at most `sample_mm` spacing per face) to the obstacle, minus
///   `k_tube_gun_inflation_mm`: negative means the inflated box meets it. `body_mm`: the core body
///   (`suitCoreBody`, `bodyPartOutsideMm`) without the human arm parts
///   (`k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand`, which move with the hands); its part
///   index in `body_part`. `main_mm`: the main thruster orbs (roles `k_main_lower`, `k_main_upper`,
///   `k_main_lower_outer`, `k_main_rear`; exact box-to-sphere distance). `waist_mm`: the waist
///   orbs (`k_waist`), `+inf` without any. `body_ms`, `main_ms`, `waist_ms`: the switch time (ms
///   of 150) of each minimum, and `body_incoming`, `main_incoming`, `waist_incoming` whether it was
///   on the incoming path. The samples: the incoming and the outgoing path of the gun at every
///   `k_tube_sample_share` of the switch, ends included, at pitch 0, zero motion.
///   `incoming_length_mm` (tube leg, hand leg) and `outgoing_length_mm` (right hand, left hand,
///   tube leg): the driven point's path length per leg (see `held_step_mm`), from the same samples.
///   `right_reach_mm`: the right wrist target's distance at the hand-over key (`gripTarget` on the
///   hand-over box) beyond `k_hold_reach_fraction` of the right arm's reach from its shoulder
///   (`readyArmPose`); `left_reach_mm` likewise for the left hand's `frontAttachTarget` on the
///   take-over and the hand-back box, the larger; negative means within reach. `held_step_mm`: the
///   largest move of the gun's driven point (its rear-face centre, on the outgoing tube leg its
///   muzzle face centre; see `tubeSwitchPosesAt`) between consecutive 1 ms samples of either path
///   (the suit's switch duration; both samples measured on the later sample's leg's point), at view
///   pitches -60, 0 and 60 degrees. `body_mm`, `main_mm`, `waist_mm` (and their parts and times)
///   are measurements: negative values are reported residuals, not contract violations.
struct TubePathMeasure {
    double body_mm;
    std::size_t body_part;
    double body_ms;
    bool body_incoming;
    double main_mm;
    double main_ms;
    bool main_incoming;
    double waist_mm;
    double waist_ms;
    bool waist_incoming;
    std::array<double, 2> incoming_length_mm;
    std::array<double, 3> outgoing_length_mm;
    double right_reach_mm;
    double left_reach_mm;
    double held_step_mm;
};

/// \brief The measure of `layout`'s gun on the paths of `keys` (see `TubePathMeasure`).
/// \pre `sample_mm > 0`; `keys`' directions unit within 1/1000.
[[nodiscard]] TubePathMeasure measureTubePaths(TubeLayoutState const& layout,
                                               TubeSwitchKeys const& keys, double sample_mm);

/// \brief How many tube radii from its root a tube sample must lie to count in
///   `measureTubeClearance`: the root itself is seated in the pack's side.
inline constexpr double k_tube_root_skip = 2.5;

/// \brief The measured clearance of the tubes over the switches of one gun, each entry `[0]` for
///   the incoming switch (from the melee slot to the gun) and `[1]` for the outgoing one (back to
///   the melee slot); every clearance is the least, over the samples (every 1 ms of the suit's
///   switch duration, ends included, pitch 0, zero motion) and over every tube of the suit
///   (`tubeCurves`, each curve sampled at 33 evenly spaced parameters, those within
///   `k_tube_root_skip` radii of the root skipped), of the signed distance (mm) from the sample to
///   the obstacle minus the tube's radius: negative means the tube enters it. `body_mm`: the core
///   body (`suitCoreBody`) without the human arm parts; `main_mm`: the main thruster orbs;
///   `gun_mm`: every other stowed gun's box (`idleWeaponPose`; the guns of the other tube slot and
///   of the large carrier that `measureTubeClearance` adds), the tube's own gun excluded. `+inf`
///   when there is no such obstacle. `end_step_mm`: the largest move of any tube's end between
///   consecutive 1 ms samples.
struct TubeClearance {
    std::array<double, 2> body_mm;
    std::array<double, 2> main_mm;
    std::array<double, 2> gun_mm;
    std::array<double, 2> end_step_mm;
};

/// \brief The least clearance of the utility arm against a switching gun: `mm` the distance, `ms`
///   the switch time (ms) and `lift` the lift weight of the sample where it occurs.
struct LiftArmClearance {
    double mm;
    double ms;
    double lift;
};

/// \brief The least distance (mm) between the utility arm's three segment axes, grown by the
///   segment radius, and the folded gun box of `layout`'s gun on both switch paths of `keys`, at
///   every 1 ms of the suit's switch duration (ends included), pitch 0, zero motion; negative means
///   the arm enters the box (at most minus the segment radius: the depth inside is not measured).
/// \detail At switch share `q` the arm is `blendArmJoints` of its `k_idle` and `k_switch_lift`
///   forward kinematics from the utility root (`detail::weaponArmRootOn(state, torso, 1)`) by
///   `min(1, q / k_switch_lift_blend, (1 - q) / k_switch_lift_blend)`, the weight `tubeLiftWeight`
///   gives while a tube gun is switching, so the whole lift and lowering blend is covered. Pure.
/// \pre `layout` from `tubeLayoutState`; `keys`' directions unit within 1/1000.
[[nodiscard]] LiftArmClearance measureLiftArmClearance(TubeLayoutState const& layout,
                                                       TubeSwitchKeys const& keys);

/// \brief The stand-in large gun the tube checks place on the large carrier: the large-category
///   weapon with the largest `weaponBoxHalfExtents(...).right` (the lowest `weapon::WeaponType` on
///   a tie), so the broadest large gun is the one the tubes must clear. Pure.
[[nodiscard]] weapon::WeaponType tubeStandInLargeGun();

/// \brief The tube clearance (`TubeClearance`) over the switches of `layout`'s gun, with the suit's
///   other stowed guns present: the layout's loadout plus, in free numbered positions, a chaingun M
///   on the other tube slot (a chaingun S when that is the small slot) and `tubeStandInLargeGun()`
///   on the large carrier where the suit has them and adding them keeps `layout.slot` on its
///   carrier. Measured, not promised. Reads the table's keys. Pure.
/// \pre `layout` from `tubeLayoutState`.
[[nodiscard]] TubeClearance measureTubeClearance(TubeLayoutState const& layout);

/// \brief The largest stretch of `suit`'s tubes over every switch of `layout`'s gun (incoming and
///   outgoing, `k_tube_sample_share` steps, pitch 0): the greatest ratio of a tube curve's length
///   (`tubeCurves`, 64 chords) to its rest length (the same tube free, its end on `rest_end`).
///   Reads the table's keys. Pure.
/// \pre `layout` from `tubeLayoutState`.
[[nodiscard]] double tubeMaxStretch(TubeLayoutState const& layout);

}  // namespace unbound
