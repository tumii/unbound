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
///   tube leg): the anchor's path length per leg, from the same samples. `right_reach_mm`: the
///   right wrist target's distance at the hand-over key (`gripTarget` on the hand-over box) beyond
///   `k_hold_reach_fraction` of the right arm's reach from its shoulder (`readyArmPose`);
///   `left_reach_mm` likewise for the left hand's `frontAttachTarget` on the take-over and the
///   hand-back box, the larger; negative means within reach.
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
};

/// \brief The measure of `layout`'s gun on the paths of `keys` (see `TubePathMeasure`).
/// \pre `sample_mm > 0`; `keys`' directions unit within 1/1000.
[[nodiscard]] TubePathMeasure measureTubePaths(TubeLayoutState const& layout,
                                               TubeSwitchKeys const& keys, double sample_mm);

/// \brief The largest stretch of `suit`'s tubes over every switch of `layout`'s gun (incoming and
///   outgoing, `k_tube_sample_share` steps, pitch 0): the greatest ratio of a tube curve's length
///   (`tubeCurves`, 64 chords) to its rest length (the same tube free, its end on `rest_end`).
///   Reads the table's keys. Pure.
/// \pre `layout` from `tubeLayoutState`.
[[nodiscard]] double tubeMaxStretch(TubeLayoutState const& layout);

}  // namespace unbound
