#pragma once

#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"

// The promise model of the settled hand-held holds: the driven set of body
// motions, the settled cases built on it, and what each case's two human arms violate (reach, joint
// limits, clips with the other limbs and with the held gun), evaluated with the runtime hold rule
// (`settledHoldArms`) on the suit's own hand mounts or on candidate mounts. Test-time and tool-time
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
///     mm/s), pitches -45, 0, 45, `stride_phase` `k / 16` (`k` = 0..15) (label `"walking pitch <p>
///     speed <s> mm/s dir <deg> phase <k>/16"`);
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
///   every weapon (ascending `WeaponType`) whose category is `k_side_arm`, `k_small` or `k_medium`
///   and ranks at or below `c`, each on carrier `c` (`placedOn(suit, weapon, c)`; the hand-held
///   set of `handMountViolations`). Per gun, in that order:
///   - `k_search`: standing (the grounded, not skiing state of `drivenMotionSet`'s standing family,
///     its motion `bodyMotionTarget`) at every pitch of `k_arm_layout_pitches`, ascending, first
///     with the laser not shown, then shown (label `"standing pitch <p>"`);
///   - `k_full`: the `k_search` cases; then, for every gun on a `k_small` or `k_medium` carrier
///     whose interval in `steady` (the entry of `suit` and the gun; `k_no_steady_pitch` when none)
///     is not empty, standing at the two view pitches 2.5 degrees inside its ends (`min_deg + 2.5`,
///     `max_deg - 2.5`, each only when within [-89, 89]), inside the band where the left hand's
///     steady eases in (`steadyPitchWeight` there is `e(1/2)`, 1/2, for every interval at least 10
///     degrees long), laser not shown then shown (label `"standing pitch <p>"`); then, for the
///     largest gun of each carrier class the suit has among `k_side_arm`, `k_small` and `k_medium`
///     (`largestWeaponOf(c)` on carrier `c`, in that order) and then the pistol on the side-arm
///     carrier (a second time when the pistol is itself the largest side arm), every state of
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

/// \brief What a settled hold violates: `k_reach` the right hand not fully on the grip (its grip
///   weight below 1: the grip's wrist target less than `k_steady_release_band` inside
///   `k_hold_reach_fraction` of the reach), or a steadying hand's wrist target farther than that
///   fraction; `k_limits` an arm outside
///   the joint-limit table and not greenlit; `k_limb` an arm overlapping the other arm, a leg or
///   its own shoulder ball; `k_arm_gun` the upper arm, elbow or forearm inside the held gun.
enum class HeldArmViolationKind : U8 { k_reach, k_limits, k_limb, k_arm_gun };

/// \brief One violation: the case, the arm (`k_left` or `k_right`), the kind and its worst depth
///   (mm: for `k_reach` the right grip's shortfall against the release band or the steadying
///   wrist's excess, 0 for `k_limits`, the overlap depth otherwise).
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

/// \brief `heldArmReportFor(table, suit, set, firingOffset(suit, k_hand), firingOffset(suit,
///   k_sidearm), k_steady_pitch_intervals)`: the report on the suit's own mounts and steady
///   intervals, so every held box is `firingWeaponPose` of the case and every hold is
///   `humanArmPoses`'. Pure, deterministic.
/// \detail The promise on the suits' own data (asserted by held_arm_model_test A4, and on a
///   coarser lattice by body_no_clip_test A7): for every suit and set `k_full` the report has no
///   left-arm entry and no right-arm `k_limits`, `k_limb` or `k_arm_gun` entry, and no right-arm
///   `k_reach` entry below `heldRightHandExemptFromDeg(suit)`. So with a hand-held gun no arm part
///   overlaps another core part or the held gun, and below that pitch the right hand holds the grip
///   fully.
/// \pre `table.suit == suit`; `table` well formed.
[[nodiscard]] HeldArmReport heldArmReport(JointLimitTable const& table, suit::SuitType suit,
                                          HeldCaseSet set);

/// \brief The report of `set` (`heldCases(suit, set, steady)`) with every case's held box built
/// from the
///   candidate mounts and the left hand steadying in the candidate steady intervals `steady` (the
///   entry of `suit` and the case's weapon; `k_no_steady_pitch` when it has none, so an empty
///   `steady` never steadies). Pure, deterministic.
/// \pre `table.suit == suit`; `table` well formed.
/// \detail Per case, with `m = firingMount(carrier)` (`k_sidearm` for a side-arm carrier, `k_hand`
///   otherwise) and `o` = `sidearm` or `hand` accordingly:
///   - the held box `H = detail::weaponPoseAt(detail::mountPoint(feet, aim.frame, o,
///     eyeHeightMm(suit), shoulder_up, detail::lookSteepStandoffAt(suit, m, o)), aim, weapon)`
///     (`feet` the state's position, `shoulder_up` the suit's); with the row's own mounts `H` is
///     `firingWeaponPose(state, aim, slot)` bit for bit, `slot` the case's `placedOn` slot;
///   - the arms `A = settledHoldArms(state, aim, H, I, motion)` (`I` the case's interval of
///     `steady`) and the pose `S =
///     detail::skeletonWithArms(state, aim, A, motion)`;
///   - every arm that is not the ready pose (hold other than `k_ready`, or a wrist off the
///     `torsoSkeletonPose(state, aim.frame, motion)` hand origin of its side: an easing steady) is
///     checked; with `R = upper_arm_length + forearm_length` and the core overlaps `O =
///     bodySelfOverlaps(state, S, k_core, 2.0)`, the arm's parts are its `k_upper_arm`,
///     `k_elbow_joint`, `k_forearm` and `k_hand`:
///     - `k_reach`, right arm of a hand-held carrier (checked whether or not it is the ready
///       pose): with `G` the un-eased grip target `detail::gripTarget(grip box, weapon, suit,
///       k_right)` and `m = k_hold_reach_fraction * R - |G.palm - G.forward * wristToPalm -
///       shoulder|` (its right shoulder), an entry when `m < k_steady_release_band` (the grip
///       weight `detail::gripWeight(m)` below 1, the hand easing off or off the grip), depth
///       `k_steady_release_band - m`;
///     - `k_reach`, any other arm holding `k_grip` or `k_steady`: with `P` the arm's palm target
///       (`detail::settledHoldTargets(state, aim, H, T, I)`, `T` that torso) and `f'` its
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
///       `pose.half_extents`, a cylinder's or frustum's radial extents both taken as the larger of
///       its `x` and `y`); depth the largest radius minus distance. The hands are exempt.
///   One violation per (case, arm, kind) that occurs. Both lists sorted by (carrier, weapon,
///   family, pitch, label, laser), the violations then by (arm `k_left` before `k_right`, kind in
///   enum order).
[[nodiscard]] HeldArmReport heldArmReportFor(
    JointLimitTable const& table, suit::SuitType suit, HeldCaseSet set, FrameOffsetMm hand,
    FrameOffsetMm sidearm,
    std::span<SteadyPitchEntry const> steady = std::span<SteadyPitchEntry const>(
        k_steady_pitch_intervals.data(), k_steady_pitch_intervals.size()));

/// \brief One finding of `heldArmPoseViolations`: the arm, the kind and its depth (mm).
struct HeldArmPoseFinding {
    BodySide arm = BodySide::k_left;
    HeldArmViolationKind kind = HeldArmViolationKind::k_limits;
    double depth_mm = 0.0;
};

/// \brief The `k_limits`, `k_limb` and `k_arm_gun` predicates of `heldArmReportFor` (no `k_reach`)
///   on the arms `arms` of `state` posed for `aim` and `motion`, holding `weapon` on `carrier` as
///   the box `held` (the gun the `k_arm_gun` check measures against): every arm that is not the
///   ready pose is checked; one finding per (arm, kind) that occurs, the left arm first, kinds in
///   enum order. A greenlit arm gives no finding. For reloads, melee swings and switches (any pose
///   `humanArmPoses` makes). Pure, deterministic.
/// \pre `table.suit == state.suit_type`, well formed; `arms` built on `torsoSkeletonPose(state,
///   aim.frame, motion)`; `held`'s axes unit and orthogonal.
[[nodiscard]] std::vector<HeldArmPoseFinding> heldArmPoseViolations(
    JointLimitTable const& table, PlayerState const& state, WeaponAim const& aim,
    BodyMotion const& motion, HumanArmPoses const& arms, WeaponBoxPose const& held,
    weapon::WeaponType weapon, weapon::WeaponCategoryType carrier);

/// \brief The view pitch (degrees) from which `suit`'s right hand may leave the grip (a developer
///   decision: looking steeply up, the right hand eases off a grip beyond comfortable reach,
///   `settledHoldArms`). At and above it the right arm's `k_reach` entries of
///   `heldArmReport(table, suit, k_full)` (each a grip weight below 1) are measured, not asserted;
///   below it the right hand holds the grip fully, and the right arm's `k_limits`, `k_limb` and
///   `k_arm_gun` entries are asserted at every pitch. Light 40, medium 60, heavy 55 degrees; for
///   any other value of `suit` 90 (nothing is exempt). Pure.
/// \todo ISSUE 26-10-06-02 Held arm in view ray and reach
[[nodiscard]] constexpr double heldRightHandExemptFromDeg(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return 40.0;
        case suit::SuitType::k_medium:
            return 60.0;
        case suit::SuitType::k_heavy:
            return 55.0;
        default:
            break;
    }
    return 90.0;
}

}  // namespace unbound
