#pragma once

#include <vector>

#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/sidearm_harness.hpp"

// The measuring model of the side arm's link (its clearance is measured, not met:
// issue 26-10-19-07): the rested, drawn and put-away side arm on
// its link, the strap, and the right arm that reaches for it, measured against the core body,
// the arms, the right hand, the other guns and the tubes. Read by the side-arm search
// (tools/arm_layout --sidearm) and the side-arm tests; never by the game.
namespace unbound {

/// \brief What a side-arm case violates (see `sidearmViolations`).
enum class SidearmViolationKind : U8 {
    k_gun_body,
    k_gun_head,
    k_gun_arm,
    k_gun_hand,
    k_gun_gun,
    k_gun_view,
    k_strap,
    k_limits,
    k_limb,
    k_reach,
    k_uneven,
    k_long,
    k_gun_transit,
    k_handover,
    k_gun_tube
};

/// \brief Which case a violation belongs to.
enum class SidearmCaseKind : U8 { k_rest, k_draw, k_put_away };

/// \brief One violation: the case, its partner (the other slot's weapon: the held or tube gun at
///   rest, the slot drawn from or put away to; `k_none` for the ready rest), the side arm, pitch
///   (degrees), progress (of the worst sample; 0 for a settled rest), kind, worst depth (mm;
///   degrees for an angle). Ordered by the fields in this order, depth excluded.
struct SidearmViolation {
    SidearmCaseKind case_kind;
    weapon::WeaponType partner;
    weapon::WeaponType sidearm;
    I32 pitch_deg;
    double progress;
    SidearmViolationKind kind;
    double depth;
};

/// \brief Every violation of the side arm on links built by `sidearmLink(suit, w, arm, rule)` on
///   `suit` over the rest, draw and put-away cases. Sorted;
///   one entry per (case, partner, sidearm, pitch, kind), the worst. Pure, deterministic.
/// \pre `table.suit == suit`; `suit` valid.
/// \detail The states. Every state is `suit` at feet `(1200, -700, 300)` mm, grounded, view yaw 0,
///   the view pitch `p` of `k_arm_ready_pitches`, aim along the view with the target 10 m out,
///   zero body motion; its loadout the melee weapon in `k_melee`, the side arm `w` (every weapon
///   of category `k_side_arm`, `WeaponType` order) in `k_weapon_1` (the side-arm carrier), the
///   largest small gun `S = largestWeaponOf(k_small)` in `k_weapon_2`, on a suit with a medium
///   carrier the largest medium gun `M = largestWeaponOf(k_medium)` in `k_weapon_3`, and the
///   railgun in `k_arm` (`arm.item` the weapon). A switch at progress `t` is a state with
///   `slots.switched_at = now - t * D` (`D` the current slot's `slotSwitchDuration`, or for a
///   put-away the suit's `slot_switch_duration`, the side arm's stow) and the presentation's
///   `previous_slot` the slot left. The cases, each at every pitch:
///   - rest (link `{1, 0}`, `partner` as named): the right hand ready (melee current,
///     settled; `k_none`); holding `S` settled (`S`) and, with a medium carrier, `M` settled (`M`);
///     on the tube switches at `t = k/40`, `k = 0..40`: `S` drawn from melee and put away to melee
///     (`S`), and with a medium carrier `S` -> `M` (`M`) and `M` -> `S` (`S`);
///   - draw (`sidearmDrawHarness(t)`, the side arm current) from melee (partner the melee
///     weapon), from `S` (`S`, the tube gun outgoing) and from the arm slot (the railgun) at `t =
///     k/40`;
///   - put-away (`sidearmPutAwayHarness(t)`, the side arm the previous slot) to melee, to `S`
///     (the tube gun incoming) and to the arm slot at `t = k/40`.
///   The gun and strap are `sidearmHarnessPose(suit, w, R, link state, sidearmLink(suit, w, R,
///   rule))` with `R = humanArmPoses(state, aim, now, {}, presentation).right`.
///
///   The checks at every sample, with the body the core layer (`bodyPartPosesOn(state,
///   detail::skeletonWithArms(state, aim, arms), k_core)`), the gun's parts `weaponPartPoses(gun,
///   w, 0, 0, 0, k_side_arm)` (each as its oriented box, a cylinder's or frustum's radial extents
///   both the larger of `x` and `y`; the trigger box included) sampled on their surfaces at most
///   5 mm apart, and the strap's
///   centre line sampled at most 2 mm apart:
///   - `k_gun_body`: a gun sample inside (`posedBodyPartOutsideMm < 0`) a trunk part (`k_neck`,
///   `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) or a leg part
///     (`k_hip_joint` to `k_foot`); depth the deepest;
///   - `k_gun_head`: a gun or strap sample inside the drawn (`BodyLayer::k_drawn`) `k_head` or
///     `k_jaw`, in every case; depth the deepest;
///   - `k_gun_arm`: a gun sample farther than 10 mm from the hinge inside the right `k_upper_arm`,
///     `k_elbow_joint` or `k_forearm` or any left-arm part (`k_shoulder_joint` to `k_hand`);
///   - `k_gun_hand`: while the angle is above 0, a gun sample strictly inside a box of the right
///     hand (`handPose(suit, k_right, hand bone, grip, open_share)` of the right arm), depth the
///     deepest inside distance; while the angle is 0 and the seat below 1, that depth more than
///     1e-6 mm above the same depth of the gun at `{0, 1}` on the same arm and hand, depth the
///     excess; at `{0, 1}` the grip contract governs (no entry);
///   - `k_gun_gun`: a gun sample strictly inside the posed box (`weaponBoxPoses`) of another
///     numbered slot (`k_weapon_1`..`k_weapon_4`; never the melee or arm slot);
///   - `k_gun_view` (rest cases at pitches -45..45): with `a(p)` the angle (degrees) of `p - eye`
///     off `aimDirFromViewAngles(state)`, `eye = eyePoint(state)`, a gun sample whose `a` is below
///     `min(30, a(right palm centre), a of every surface sample of every other numbered slot's
///     posed box)`; depth the shortfall in degrees;
///   - `k_strap`: a strap sample less than half the strap's thickness (2 mm) outside a core
///     part other than the right `k_hand` and `k_forearm`, or strictly inside another numbered
///     slot's posed box; depth half the thickness minus the outside distance (or the inside depth);
///   - `k_limits`, `k_limb` (draw and put-away cases only; the rest cases hold the right arm by
///     the settled and tube rules, whose models promise it): `heldArmPoseViolations`' right-arm
///     findings of those kinds for the arms of the sample; `k_reach` (the same cases): the right
///     wrist farther than `k_hold_reach_fraction` of the arm's reach (plus 1e-6 mm) from its
///     shoulder, depth the excess;
///   - `k_gun_tube` (reported): a gun or strap sample nearer to a tube sample than that tube's
///     radius (`tubeCurves`, each curve at 33 evenly spaced parameters), depth the radius minus
///     the distance.
///   Evenness (draw and put-away cases): in each phase (draw `[0, 1/2]`, `[1/2, 4/5]`, `[4/5,
///   9/10]`, `[9/10, 1]`; put-away `[0, 1/15]`, `[1/15, 2/15]`, `[2/15, 1/3]`, `[1/3, 1]`) at 101
///   evenly spaced progresses, the gun the link pose at its schedule's state throughout (at the
///   draw's end too):
///   - `k_uneven` (arm_layout's R5): for the gun's centre, its `forward`, its `up`, the right palm
///     centre, the right upper arm's and forearm's directions, a step above `2 * total / 100 + f`
///     (`total` the sum of that quantity's 100 steps, `f` 1 mm for points and 0.5 degrees for
///     directions); depth the excess, progress the step's end;
///   - `k_long`: the gun centre's or the right palm's path longer than `2 * |end - start| + 200
///     mm`; depth the excess.
///   `k_gun_transit` (reported): in a sample where a numbered slot's box is `tubeSwitchPoses`'
///   `incoming` (with `slotSwitchProgress` strictly inside (0, 1)) or `outgoing` (with
///   `tubeOutgoingProgress` strictly inside (0, 1)), a gun or strap sample strictly inside that
///   box; such a sample gives no `k_gun_gun` or `k_strap` entry for that box (every other
///   numbered-slot box keeps them); depth the deepest inside distance. `k_handover` (reported, case
///   `k_draw`, partner `k_none`, progress 1): with the side arm current and settled, the distance
///   between `sidearmHarnessPose(.., right arm, {0, 1}, link).gun`'s centre and `heldWeaponPose`'s
///   when above 5 mm (depth that distance), else the angle between their forwards when above 5
///   degrees (depth that angle).
/// \todo ISSUE 26-10-19-07 Side-arm harness clearance not met
[[nodiscard]] std::vector<SidearmViolation> sidearmViolations(
    JointLimitTable const& table, suit::SuitType suit,
    SidearmRestRule const& rule = k_sidearm_rest);

/// \brief The view pitch (degrees) from which a draw's or put-away's `k_limits` and `k_uneven`
///   entries are reported, not asserted: |pitch| >= 60 (developer decision: the steep-pitch reach
///   is accepted).
inline constexpr I32 k_sidearm_steep_pitch_deg = 60;

/// \brief Whether `v` counts toward the promise: false for `k_gun_transit`, `k_handover` and
///   `k_gun_tube` (measured, reported), and for a `k_limits` or `k_uneven` entry of a `k_draw` or
///   `k_put_away` case at `|v.pitch_deg| >= k_sidearm_steep_pitch_deg` (reported); true otherwise.
///   Pure.
[[nodiscard]] constexpr bool sidearmViolationAsserted(SidearmViolation const& v) {
    if (v.kind == SidearmViolationKind::k_gun_transit ||
        v.kind == SidearmViolationKind::k_handover || v.kind == SidearmViolationKind::k_gun_tube) {
        return false;
    }
    bool const steep =
        v.pitch_deg >= k_sidearm_steep_pitch_deg || v.pitch_deg <= -k_sidearm_steep_pitch_deg;
    bool const switching =
        v.case_kind == SidearmCaseKind::k_draw || v.case_kind == SidearmCaseKind::k_put_away;
    bool const limits_or_uneven =
        v.kind == SidearmViolationKind::k_limits || v.kind == SidearmViolationKind::k_uneven;
    return !(steep && switching && limits_or_uneven);
}

}  // namespace unbound
