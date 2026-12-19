/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/state/agent.hpp"

// The promise model of the settled hand-held holds: the driven set of body
// motions, the settled cases built on it, and what each case's two human arms violate (reach, joint
// limits, clips with the other limbs and with the held gun), evaluated with the runtime hold rule
// (`settledHoldArms`) on the suit's own hold curves or on candidate curves. Test-time and tool-time
// only: nothing in the game links it, and the joint-limit table it reads is never loaded at run
// time. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief The body-motion families of the driven set.
enum class HeldMotionFamily : U8 { k_standing, k_walking, k_skiing, k_airborne, k_crouch };

/// \brief One driven state: the player state, its aim, the body motion, its family, the view pitch
///   (degrees) and a label naming the sample (`"<family> pitch <p><rest>"`, `<family>` one of
///   `standing`, `walking`, `skiing`, `airborne`, `crouch`).
struct DrivenMotion {
    PlayerState state;
    WeaponAim aim;
    BodyMotion motion;
    HeldMotionFamily family = HeldMotionFamily::k_standing;
    double pitch_deg = 0.0;
    std::string label;
};

/// \brief The driven set of `suit` holding `weapons` with `slot` current: every state is
///   `suit` at feet `(1200, -700, 300)` mm, view yaw 0, the view pitch of the sample, `weapons`,
///   `slots.current = slot`, grounded unless stated; its aim `weaponAim(state, eye + v * 10 m, v)`
///   (`eye = eyePoint(state)`, `v = aimDirFromYawPitch(0, pitch)`), its motion
///   `bodyMotionTarget(state, aim)` with the overrides listed. In this order:
///   - standing at pitches -89, -60, -45, -30, 0, 30, 45, 60, 89 (label `"standing pitch <p>"`);
///   - walking at the speeds `k_walk_min_speed + 2 mm/s`, 3000 mm/s and `k_run_top_speed`, in the
///     8 travel directions `d * 45` degrees (`d` = 0..7; velocity components rounded to whole
///     mm/s), pitches -45, 0, 45, the motion `bodyMotionTarget(state, aim, {}, k / 16)` (`k` =
///     0..15) (label `"walking pitch <p> speed <s> mm/s dir <deg> phase <k>/16"`);
///   - skiing (`body.skiing`) at pitches -45, 0, 45, unlocked then locked (`body.ski_locked`), the
///     ski normal world up, tilted 30 degrees toward +y or toward -y (normal index 0, 1, 2), the
///     foot lift 0 or `maxSkiFootLift(suit)` (label `"skiing pitch <p>[ locked] normal <n>[ foot
///     lift max]"`);
///   - airborne (`body.grounded` false) at 0, 10000, 20000 and 40000 mm/s in the 8 directions,
///     pitches -45, 0, 45 (label `"airborne pitch <p> speed <s> mm/s dir <deg>"`);
///   - the crouch: skiing at pitches -45, 0, 45 with `drop` the suit's cap
///     `describe(suit).height * k_crouch_drop_cap_percent / 100` (label `"crouch pitch <p> drop at
///     the cap"`).
///   1296 states in all (9 + 1152 + 36 + 96 + 3). Deterministic. Pure.
/// \pre `suit` valid; `slot < k_inventory_slot_count`.
[[nodiscard]] std::vector<DrivenMotion> drivenMotionSet(suit::SuitType suit,
                                                        SlotWeapons const& weapons,
                                                        InventorySlot slot);

/// \brief The weapon of category `category` with the largest box volume (the product of the three
///   `weaponBoxHalfExtents` components), the lowest `WeaponType` on ties; `k_none` when no weapon
///   has that category. Pure.
[[nodiscard]] weapon::WeaponType largestWeaponOf(weapon::WeaponCategoryType category);

/// \brief The number of carriers of class `carrier` `suit` has: the matching count of
///   `describe(suit).capacity` for `k_side_arm`, `k_small`, `k_medium` and `k_large`, 0 for every
///   other category. Pure.
/// \pre `suit` valid.
[[nodiscard]] int carrierCount(suit::SuitType suit, weapon::WeaponCategoryType carrier);

/// \brief A gun `weapon` on a carrier of class `carrier`.
struct CarriedGun {
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    weapon::WeaponCategoryType carrier = weapon::WeaponCategoryType::k_none;

    friend bool operator==(CarriedGun const&, CarriedGun const&) = default;
};

/// \brief The largest gun of every carrier class `suit` has, each on a carrier of its own class:
///   for `c` in `k_side_arm`, `k_small`, `k_medium`, `k_large` (in that order) with
///   `carrierCount(suit, c) > 0` and `largestWeaponOf(c)` not `k_none`, `{largestWeaponOf(c), c}`;
///   then, when `suit` has a side-arm carrier, `{k_pistol, k_side_arm}` (a second time when the
///   pistol is itself the largest side arm). Deterministic. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<CarriedGun> largestCarriedGuns(suit::SuitType suit);

/// \brief A loadout of `suit` that puts `weapon` on a carrier of class `carrier`, and the slot it
///   is in: `n` copies of `weapon` in `k_weapon_1` to `k_weapon_n`, the melee in `k_melee`, every
///   other slot empty, the slot `k_weapon_n`, where `n - 1` is the number of carrier classes from
///   the category of `weapon` up to but excluding `carrier` that `suit` has (the copies before it
///   take those carriers, `carrierClass`). So a weapon on its own class's carrier (any class, the
///   large one included) is alone in `k_weapon_1`. `carrierClass(suit, weapons, slot) == carrier`.
///   Pure.
/// \pre `suit` valid; `carrier` a class `suit` has (`describe(suit).capacity`); either `carrier`
///   is the category of `weapon`, or that category is `k_side_arm`, `k_small` or `k_medium` and
///   ranks below `carrier`.
[[nodiscard]] std::pair<SlotWeapons, InventorySlot> placedOn(suit::SuitType suit,
                                                             weapon::WeaponType weapon,
                                                             weapon::WeaponCategoryType carrier);

/// \brief Which cases `heldCases` builds.
enum class HeldCaseSet : U8 { k_search, k_full };

/// \brief One settled-hold case: a driven state holding the gun `weapon` on its carrier `carrier`
///   (`placedOn`), `laser` shown or not.
struct HeldArmCase {
    DrivenMotion driven;
    weapon::WeaponCategoryType carrier = weapon::WeaponCategoryType::k_none;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    bool laser = false;
};

/// \brief The cases of `set` for `suit`. The guns: for every carrier class `c` of `k_side_arm`,
///   `k_small`, `k_medium` (in that order) whose capacity `describe(suit).capacity` is non-zero,
///   every weapon (ascending `WeaponType`) of `k_side_arm`, `k_small` or `k_medium` category with
///   `carrierTakes(c, category(weapon))`, each on carrier `c` (`placedOn(suit, weapon, c)`). So a
///   side arm appears on the side-arm carrier and on no other. Per gun, in that order:
///   - `k_search`: standing (the grounded, not skiing state of `drivenMotionSet`'s standing family,
///     its motion `bodyMotionTarget`) at every pitch of `k_arm_layout_pitches`, ascending, first
///     with the laser not shown, then shown (label `"standing pitch <p>"`);
///   - `k_full`: the `k_search` cases; then, for every gun on a `k_small` or `k_medium` carrier
///     whose interval in `steady` (the entry of `suit` and the gun; `k_no_steady_pitch` when none)
///     is not empty, standing at the two view pitches 2.5 degrees inside its ends (`min_deg + 2.5`,
///     `max_deg - 2.5`, each only when within [-89, 89]), inside the band where the left hand's
///     steady eases in (`steadyPitchWeight` there is `e(1/2)`, 1/2, for every interval at least 10
///     degrees long), laser not shown then shown (label `"standing pitch <p>"`); then, for the
///     guns of `largestCarriedGuns(suit)` not on a `k_large` carrier (in its order), every state of
///     `drivenMotionSet(suit, weapons, slot)` of its `placedOn` loadout but the standing family
///     (whose pitches `k_search` already holds), first with the laser not shown, then shown.
///   Every case is settled (`slots.switched_at` empty, no reload, no melee swing). The laser is
///   shown by `look.laser_on` with `look.laser_warmup_ns = k_laser_warmup_ns` (`laserShown`), not
///   shown with both at their defaults. Deterministic. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<HeldArmCase> heldCases(
    suit::SuitType suit, HeldCaseSet set,
    std::span<SteadyPitchEntry const> steady = std::span<SteadyPitchEntry const>(
        k_steady_pitch_intervals.data(), k_steady_pitch_intervals.size()));

/// \brief What a settled hold violates: `k_reach` the right hand's grip wrist target beyond
///   `k_hold_reach_fraction` of the reach, or a steadying hand's wrist target beyond that
///   fraction; `k_limits` an arm outside
///   the joint-limit table and not greenlit; `k_limb` an arm overlapping the other arm, a leg or
///   its own shoulder ball; `k_arm_gun` the upper arm, elbow or forearm inside the held gun;
///   `k_bust` the left arm deeper than `k_held_bust_overlap_mm` inside the female breasts
///   (`heldArmBustDepthMm`).
enum class HeldArmViolationKind : U8 { k_reach, k_limits, k_limb, k_arm_gun, k_bust };

/// \brief How deep (mm) the female core left arm may lie inside the breasts in a held pose.
inline constexpr double k_held_bust_overlap_mm = 10.0;

/// \brief How deep (mm; negative when clear) the female core arm `arm` lies inside the female
///   breasts placed on `pose`'s chest bone: with `p = genderProportions(suit, Gender::k_female)`,
///   `K = pose.bones[k_chest]`, `J = suitSkeleton(suit).joint[k_chest]`, a world point `w` maps
///   to the body-frame point `b = (dot(w - K.origin, K.right), dot(w - K.origin, K.forward),
///   dot(w - K.origin, K.up)) + J` (mm). The result is the largest `r - eggFormOutsideMm(
///   bustForm(suit), b)` over:
///   - the upper arm: `ceil(|elbow - shoulder| / 5 mm) + 1` evenly spaced points from
///     `arm.shoulder` to `arm.elbow`, `r` linear from `p.upper_arm_radius.start` to `.end`;
///   - the elbow: `arm.elbow`, `r = p.elbow_joint_radius`;
///   - the forearm: the same spacing from `arm.elbow` to `arm.wrist`, `r` linear from
///     `p.forearm_radius.start` to `.end`.
///   `eggFormOutsideMm` takes `|right|`, so either arm is measured against both breasts. Pure.
/// \pre `suit` valid; `pose`'s chest axes orthonormal; `arm` posed on `pose`.
[[nodiscard]] double heldArmBustDepthMm(suit::SuitType suit, HumanArmPose const& arm,
                                        SkeletonPose const& pose);

/// \brief One violation: the case, the arm (`k_left` or `k_right`), the kind and its worst depth
///   (mm: for `k_reach` the wrist target's excess over `k_hold_reach_fraction` of the reach; 0
///   for `k_limits`; the overlap depth otherwise).
struct HeldArmViolation {
    HeldArmCase where;
    BodySide arm = BodySide::k_left;
    HeldArmViolationKind kind = HeldArmViolationKind::k_reach;
    double depth_mm = 0.0;
};

/// \brief The violations and the greenlit cases of a set.
struct HeldArmReport {
    std::vector<HeldArmViolation> violations;
    std::vector<HeldArmCase> greenlit;
};

/// \brief `heldArmReportFor(table, suit, set, holdCurves of the suit, k_steady_pitch_intervals)`:
///   the report on the suit's own hold curves (`k_hold_curves[suit]`) and steady intervals, so
///   every held box is `firingWeaponPose` of the case and every hold is `humanArmPoses`'. Pure,
///   deterministic.
/// \detail The promise the shipped rows keep (held_arm_model_test A4): for every suit and its
///   baked joint-limit table, `heldArmReport(table, suit, k_full)` has no violation at all, except
///   in the cases `heldArmRecordedDeviation` names: every settled hold of the full set has the
///   right hand on the grip within comfortable reach and, for both arms, inside their limits (or
///   greenlit), clear of the other limbs and out of the held gun. And on the same driven states
///   (`drivenMotionSet` of the largest gun of each hand-held class and of the pistol, every family)
///   with the arms of the settled hold, no arm part (`k_upper_arm` to `k_hand`) overlaps another
///   part of the core body, except in the driven states `heldArmRecordedDeviation` names for the
///   gun drawn
///   (`bodySelfOverlaps(state, posedSkeleton(...), k_core, 4.0)` lists no pair with an arm part;
///   body_no_clip_test A7). The report still lists the violations of the named cases: the
///   predicate does not filter it.
/// \pre `table.suit == suit`; `table` well formed.
[[nodiscard]] HeldArmReport heldArmReport(JointLimitTable const& table, suit::SuitType suit,
                                          HeldCaseSet set);

/// \brief Whether the settled hold of `weapon` on `carrier` in the driven state `driven` of `suit`
///   is a recorded deviation from the A4/A7 promise (`heldArmReport`): true exactly for
///   `suit == k_medium`, `carrier == k_side_arm`, `weapon` `k_pistol` or `k_impaler_xs`,
///   `driven.family == k_airborne`, `driven.pitch_deg == -45` and `driven.label` equal to
///   `"airborne pitch -45 speed 40000 mm/s dir 135"` or `"airborne pitch -45 speed 40000 mm/s dir
///   225"` (with the laser shown or not); false for every other input. There the medium's centred
///   side-arm hold puts the right arm outside its joint-limit table, and at 225 without the laser
///   the right upper arm enters the abdomen by about 2.3 mm; no row change found clears them
///   without breaking a hold rule or another case. Pure.
/// \todo ISSUE 26-11-28-21 Medium side arm: eight airborne cases outside the right-arm joint limits
[[nodiscard]] bool heldArmRecordedDeviation(suit::SuitType suit, weapon::WeaponType weapon,
                                            weapon::WeaponCategoryType carrier,
                                            DrivenMotion const& driven);

/// \brief The report of `set` (`heldCases(suit, set, steady)`) with every case's held box and
///   right elbow pole built from the candidate hold curves `curves` (indexed by `HoldClass`; only
///   the side-arm, small and medium curves are read) and the left hand steadying in the candidate
///   steady intervals `steady` (the entry of `suit` and the case's weapon; `k_no_steady_pitch` when
///   it has none, so an empty `steady` never steadies). Pure, deterministic.
/// \pre `table.suit == suit`; `table` well formed.
/// \detail Per case, with `c` the case's carrier, `F = detail::holdFrame(state, aim.frame)` and
///   `X = holdAt(curves[holdClass(c)], detail::aimElevationDeg(aim.frame))`:
///   - the held box `H = detail::heldGunBox(detail::heldGunAt(F, X, weapon, c), weapon)` and the
///     right elbow pole `E = detail::holdFramePoint(F, X.elbow_hint_mm)`; with the suit's own
///     curves `H` is `firingWeaponPose(state, aim, slot)` bit for bit, `slot` the case's
///     `placedOn` slot, and `E` is `holdElbowPole`;
///   - the arms `A = settledHoldArms(state, aim, H, I, E, motion)` (`I` the case's interval of
///     `steady`) and the pose `S = detail::skeletonWithArms(state, aim, A, motion)`;
///   - every arm that is not the ready pose (hold other than `k_ready`, or a wrist off the
///     `torsoSkeletonPose(state, aim.frame, motion)` hand origin of its side: an easing steady) is
///     checked; with `R = upper_arm_length + forearm_length` and the core overlaps `O =
///     bodySelfOverlaps(state, S, k_core, 2.0)`, the arm's parts are its `k_upper_arm`,
///     `k_elbow_joint`, `k_forearm` and `k_hand`:
///     - `k_reach`, right arm of a hand-held carrier (checked whether or not it is the ready
///       pose): with `G` the grip target `detail::gripTarget(grip box, weapon, suit, k_right)` and
///       `m = k_hold_reach_fraction * R - |G.palm - G.forward * wristToPalm - shoulder|` (its right
///       shoulder), an entry when `m < -1e-6 mm` (the grip beyond comfortable reach), depth `-m`;
///     - `k_reach`, any other arm holding `k_grip` or `k_steady`: with `P` the arm's palm target
///       (`detail::settledHoldTargets(state, aim, H, T, I, E)`, `T` that torso) and `f'` its
///       `hand_forward`, `|P - f' * wristToPalm - shoulder| > k_hold_reach_fraction * R + 1e-6
///       mm` (the tolerance absorbs the rounding of a steadying wrist that `leftSteadyPoint` puts
///       on that sphere); depth the excess over that bound;
///     - `k_limits`: `withinJointLimits(table, S).limb_ok` of the arm is false and the arm is not
///       greenlit: greenlit when `withinAnatomy(table, S).limb_ok` of the arm is true and no pair
///       of `O` joins one of the arm's parts with a trunk part (`k_head`, `k_jaw`, `k_neck`,
///       `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`); a greenlit arm lists its case once in
///       `greenlit` (once per case for both arms); depth 0;
///     - `k_limb`: a pair of `O` joins one of the arm's parts with a part of the other arm
///       (`k_shoulder_joint`, `k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand`), a leg part
///       (`k_hip_joint` to `k_foot`) or the arm's own `k_shoulder_joint`; depth the deepest such
///       pair's;
///     - `k_arm_gun`: a sample of the arm's core `k_upper_arm` or `k_forearm` capsule (on its axis
///       at `ceil(length / 5 mm) + 1` evenly spaced points from start to end, the radius
///       interpolated linearly between its two radii) or its `k_elbow_joint` sphere (its centre)
///       has a signed box distance below its radius to a part of `weaponPartPoses(H, weapon, 0, 0,
///       0, carrier)` (the trigger box included; each part as its oriented box of half extents
///       `pose.half_extents`, a cylinder's radial extents both taken as the larger of
///       its `x` and `y`); depth the largest radius minus distance. The hands are exempt.
///     - `k_bust`, left arm only (every checked left arm, the laser included): `D =
///       heldArmBustDepthMm(suit, arm, S)`; an entry when `D > k_held_bust_overlap_mm`, depth `D`.
///   One violation per (case, arm, kind) that occurs. Both lists sorted by (carrier, weapon,
///   family, pitch, label, laser), the violations then by (arm `k_left` before `k_right`, kind in
///   enum order).
[[nodiscard]] HeldArmReport heldArmReportFor(
    JointLimitTable const& table, suit::SuitType suit, HeldCaseSet set,
    SuitHoldCurves const& curves,
    std::span<SteadyPitchEntry const> steady = std::span<SteadyPitchEntry const>(
        k_steady_pitch_intervals.data(), k_steady_pitch_intervals.size()));

/// \brief One finding of `heldArmPoseViolations`: the arm, the kind and its depth (mm).
struct HeldArmPoseFinding {
    BodySide arm = BodySide::k_left;
    HeldArmViolationKind kind = HeldArmViolationKind::k_limits;
    double depth_mm = 0.0;
};

/// \brief The `k_limits`, `k_limb` and `k_arm_gun` predicates of `heldArmReportFor` (no `k_reach`,
/// no `k_bust`)
///   on the arms `arms` of `state` posed for `aim` and `motion`, holding `weapon` on `carrier` as
///   the box `held` (the gun the `k_arm_gun` check measures against): every arm that is not the
///   ready pose is checked; one finding per (arm, kind) that occurs, the left arm first, kinds in
///   enum order. A greenlit arm gives no finding. For reloads, melee swings and switches (any pose
///   `humanArmPoses` makes). Pure, deterministic.
/// \pre `table.suit == state.spawn.suit_type`, well formed; `arms` built on
///   `torsoSkeletonPose(state, aim.frame, motion)`; `held`'s axes unit and orthogonal.
[[nodiscard]] std::vector<HeldArmPoseFinding> heldArmPoseViolations(
    JointLimitTable const& table, PlayerState const& state, WeaponAim const& aim,
    BodyMotion const& motion, HumanArmPoses const& arms, WeaponBoxPose const& held,
    weapon::WeaponType weapon, weapon::WeaponCategoryType carrier);

}  // namespace unbound
