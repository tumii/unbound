#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// The weapon-arm layout model (PLAN-utility-arm-layout Design §4): one candidate layout of a
// suit's weapon arms (base, segment length, fire hint, hang, idle tilt, arm-gun firing offset,
// pack top width) evaluated in the body frame, and the violation predicates the search tool
// (`//tools/arm_layout`) minimises and the tests assert. The model frame is the body frame read
// as world coordinates: `x` right, `y` forward, `z` up, feet at the origin; it is the frame of a
// `PlayerState` at the origin with `look.view_yaw` 90 degrees and zero motion (`armLayoutState`),
// whose chest axes are the unit axes. For the table's own layout (`suitArmLayout`) the model's
// poses equal the runtime's (`armPose`, `carrierArmPoses`, `armWeaponBoxPose`, `idleWeaponPose`,
// `firingWeaponPose` on `armLayoutState` with `armLayoutAim`) within 1e-6 mm. Presentation and
// tooling only; no simulation code reads it. Pure, deterministic.
namespace unbound {

/// \brief One candidate arm layout of a suit (PLAN-utility-arm-layout Design §4): `body` the
///   suit's proportions (only `backpack_top_half_right` may differ from the row), `root` the
///   utility arm's base (side +1; side -1 is `mirroredAcrossRight(root)`), `segment_length` the
///   weapon arm's `l` (both segments), `fire_hint`, `hang`, `idle_tilt_back`, and `right_shoulder`
///   the `firing[k_right_shoulder]` offset (aim frame; side -1 uses its mirror), and `ready` the
///   ready path's via (PLAN-arm-weapon-ready; side -1 uses its mirror). Every other input is read
///   from the suit table.
struct ArmLayout {
    BodyProportions body;
    FrameOffsetMm root;
    MilliMeterI32 segment_length;
    ArmFireHint fire_hint;
    ArmHang hang;
    DegreeI32 idle_tilt_back;
    FrameOffsetMm right_shoulder;
    ArmReadyPath ready;
};

/// \brief The table's own layout of `suit`: `{body_proportions, arm.root, arm.segment_lengths[0],
///   arm.fire_hint, arm.hang, arm.idle_tilt_back, firingOffset(suit, k_right_shoulder),
///   arm.ready}` of `suitGeometry(suit)`. Pure.
/// \pre `suit` valid.
[[nodiscard]] ArmLayout suitArmLayout(suit::SuitType suit);

/// \brief The pitches (degrees) every layout promise quantifies over: -89, -85, -80, ..., 80, 85,
///   89 (37 values, ascending; 89 is the aim frame's elevation cap `k_aim_frame_max_elevation`).
inline constexpr std::array<I32, 37> k_arm_layout_pitches = [] {
    std::array<I32, 37> pitches{};
    pitches[0] = -89;
    for (std::size_t i = 1; i < 36; ++i) pitches[i] = -85 + (5 * static_cast<I32>(i - 1));
    pitches[36] = 89;
    return pitches;
}();

/// \brief The pitches (degrees) every ready promise quantifies over (PLAN-arm-weapon-ready Design
///   §3): -89, -75, -60, -45, -30, -15, 0, 15, 30, 45, 60, 75, 89 (13 values, ascending).
inline constexpr std::array<I32, 13> k_arm_ready_pitches{-89, -75, -60, -45, -30, -15, 0,
                                                         15,  30,  45,  60,  75,  89};

/// \brief The smallest angle (degrees) the drawn arm's elbow hint keeps from its root-to-target
///   chord (engineering, PLAN-utility-arm-layout: keeps the elbow from flipping).
inline constexpr double k_arm_hint_chord_min_deg = 20.0;

/// \brief How far out on the view ray the model's aim target lies (PLAN-utility-arm-layout L6,
///   the conditions of the weapon-arm promises).
inline constexpr MilliMeterF64 k_arm_layout_target_mm = 10'000.0 * mm;

/// \brief The model state of `suit` at view pitch `pitch_deg`: a default `PlayerState` with
///   `suit_type = suit`, the body at the origin, `look.view_yaw = yawToQuantum(pi / 2)` and
///   `look.view_pitch = pitchToQuantum(pitch_deg in radians)`, at rest (no switch, no motion).
///   Pure.
/// \pre `suit` valid.
[[nodiscard]] PlayerState armLayoutState(suit::SuitType suit, double pitch_deg);

/// \brief The model aim at view pitch `pitch_deg`: `{view, eye + view * k_arm_layout_target_mm}`
///   with `view = (0, cos p, sin p)` (`p` in radians) and `eye = (0, 0,
///   suitGeometry(suit).eye_height)`; its `frame` is `view` exactly. That is the eye of before
///   PLAN-look-pitch, on the capsule axis; segment 4 (PLAN-high-base-short-arm) re-bases the
///   search on `eyeRestPoint` and the look rig. Pure.
/// \pre `suit` valid.
[[nodiscard]] WeaponAim armLayoutAim(suit::SuitType suit, double pitch_deg);

/// \brief The arm guns the promises cover on `side`: +1 `k_railgun`, `k_grapple` and every
///   `k_small` weapon except `k_ball_launcher` (the arm-slot guns; side arms in the arm slot are
///   postponed, PLAN-utility-arm-layout L8); -1 (only when `describe(suit).capacity.large > 0`,
///   else empty) every `k_large` and every `k_medium` weapon (the large carrier's guns). In
///   `weapon::WeaponType` order, no duplicates. Never a side arm: a side arm in the arm slot hangs
///   and draws by the same rules, but no promise covers it (measured, not promised;
///   PLAN-utility-arm-layout L8, step 5: on the searched rows its drawn arm is unreached at up to
///   2 of the 37 pitches on the light, 1 on the medium and heavy). Pure.
/// \pre `suit` valid; `side` +1 or -1.
[[nodiscard]] std::span<weapon::WeaponType const> armGunSet(suit::SuitType suit, double side);

/// \brief What a layout violation is (PLAN-utility-arm-layout Design §4): the arm out of reach
///   (`k_unreached`), its hint too close to its chord (`k_hint_chord`), an arm segment too close to
///   the body, an orb, its own gun, a stow or the other side's hanging gun (`k_arm_*`), a gun
///   sample inside the body, an orb, a stow or the other hanging gun (`k_gun_*`), or a clause of
///   the idle tilt rule (`k_idle`); and for the ready path (PLAN-arm-weapon-ready Design §3) the
///   heavy's two guns touching during a lockstep switch (`k_gun_gun_moving`), a step faster than
///   twice its path's average (`k_uneven`) and a detour (`k_long`).
enum class ArmViolationKind : U8 {
    k_unreached,
    k_hint_chord,
    k_arm_body,
    k_arm_orb,
    k_arm_gun,
    k_arm_stow,
    k_arm_other,
    k_gun_body,
    k_gun_orb,
    k_gun_stow,
    k_gun_gun,
    k_idle,
    k_gun_gun_moving,
    k_uneven,
    k_long
};

/// \brief One violation: `side` (+1/-1), `weapon`, `pitch_deg` (0 for the rest checks), `kind`,
///   and `obstacle`, the index of the obstacle in its solid list: a body part's index in
///   `buildBody` order (`k_*_body`), an orb's index in `suitThrusters` order (`k_*_orb`), a stow's
///   index in `armLayoutStows` order (`k_*_stow`, `k_idle` clause (a)), the other gun's index in
///   its side's `armGunSet` (`k_gun_gun`, `k_arm_other`, `k_idle` clause (b')); 0 when none
///   applies (`k_unreached`, `k_hint_chord`, `k_arm_gun`, `k_idle` clause (c)). For the ready
///   kinds: `k_gun_gun_moving` the other side's gun's index in its `armGunSet`; `k_uneven` the
///   first uneven quantity, 0 segment 1, 1 segment 2, 2 the gun's `forward`, 3 its `up`, 4 its
///   centre, 5 the effector; `k_long` 0 for the gun centre's path, 1 for the effector's.
///   `idleTiltViolations` documents its own `side` and `weapon` per clause. Totally ordered by
///   `(side, weapon, pitch_deg, kind, obstacle)`.
struct ArmViolation {
    I32 side;
    weapon::WeaponType weapon;
    I32 pitch_deg;
    ArmViolationKind kind;
    std::size_t obstacle;
    auto operator<=>(ArmViolation const&) const = default;
};

/// \brief One stow obstacle of the model: the stowed box of `weapon` on the carrier `carrier` and
///   its trigger box (`solids[1]`, engaged as `weaponTriggerBox(weapon, carrier)` is), body frame.
struct ArmLayoutStow {
    weapon::WeaponType weapon;
    weapon::WeaponCategoryType carrier;
    std::array<WeaponBoxPose, 2> solids;
    std::size_t solid_count;
};

/// \brief The stow obstacles of `suit` (PLAN-utility-arm-layout Design §4 "Stows"): for the small
///   carrier (when `capacity.small > 0`) every `k_side_arm` and `k_small` weapon, then for the
///   medium carrier (when `capacity.medium > 0`) every `k_side_arm`, `k_small` and `k_medium`
///   weapon, each in `weapon::WeaponType` order, except `k_ball_launcher`; each the
///   `detail::swingKeyframeFor(armLayoutState(suit, 0), its torso, weapon, carrier, k_stow)` box
///   (folded envelope) plus, as a second solid, its trigger box posed in that box's frame. Each is
///   taken alone (as if the only stowed gun). Reads only the pack's rear and top, the stow floor
///   (`SuitGeometry::stow_floor_up`) and the small pair's radius of the table, which the arm-layout
///   search never moves. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ArmLayoutStow> armLayoutStows(suit::SuitType suit);

/// \brief `armLayoutStows(suit)` with every small-carrier stow's solids (`carrier == k_small`)
///   translated by `(0, 0, stow_floor_up - suitGeometry(suit).stow_floor_up)` (mm, body frame);
///   every other stow unchanged; same order and count. Exact, because the stow floor enters the
///   small stow only as that offset (`swingKeyframe` `k_stow`). So `armLayoutStowsAt(suit,
///   suitGeometry(suit).stow_floor_up)` equals `armLayoutStows(suit)` (PLAN-compact-pods: the
///   stows of a candidate thruster layout). Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ArmLayoutStow> armLayoutStowsAt(suit::SuitType suit,
                                                          MilliMeterI32 stow_floor_up);

/// \brief The drawn weapon arm and held gun of a layout at one aim: `held` the gun's box at its
///   firing point, `arm` the two-segment arm on its rail, `hint` the elbow hint used.
struct ArmLayoutDrawn {
    WeaponBoxPose held;
    RailArmPose arm;
    Vec3<double> hint;
};

/// \brief The drawn weapon arm and held gun of `layout` for gun `w` on `side` at view pitch
///   `pitch_deg`, model frame (PLAN-utility-arm-layout Design §4 "Drawn pose"): with the aim `A =
///   armLayoutAim(suit, pitch_deg)`, `F = detail::mountPoint(0, A.frame, o, eye_height,
///   shoulder_up, {0, 0})` (`o = layout.right_shoulder`, mirrored for side -1; `eye_height` and
///   `shoulder_up` of `layout.body`), `held = detail::weaponPoseAt(F, A, w)` (for `k_grapple`
///   `detail::grappleBoxAt(F, A)`), `rail = *weaponRail(w, side > 0 ? k_arm : k_large)`, the root
///   `R = layout.root` as a point (mirrored for side -1), `l = layout.segment_length`, `c = (1 -
///   k_rail_arm_soft_reach_band) * 2 l`, `slide = railReachSlide(R, c, held, rail)`, `hint =
///   railArmFireHint(identity chest, layout.fire_hint, side)` and `arm = railArmSolve(R, l, l,
///   hint, held, rail, slide)`. For the table's layout this is `armPose` (side +1) or the large arm
///   of `carrierArmPoses` (side -1) and `firingWeaponPose` / `armWeaponBoxPose` of a settled draw
///   on `armLayoutState(suit, pitch_deg)` with `armLayoutAim`, within 1e-6 mm (the heavy's
///   `firing[k_left_shoulder]` is the mirror of its right one, static_asserted). Pure.
/// \pre `suit` valid; `weaponRail(w, side > 0 ? k_arm : k_large)` engaged; `layout.segment_length >
///   0`; `side` +1 or -1.
[[nodiscard]] ArmLayoutDrawn armLayoutDrawn(ArmLayout const& layout, suit::SuitType suit,
                                            weapon::WeaponType w, double side, double pitch_deg);

/// \brief The hanging weapon arm and its gun at rest: `joint` root, elbow, effector.
struct ArmLayoutHang {
    std::array<Vec3<Length>, 3> joint;
    WeaponBoxPose gun;
};

/// \brief The hanging weapon arm and gun `w` on `side` of `layout`, model frame
///   (PLAN-utility-arm-layout Design §4 "Hang"): `joint` the forward kinematics from `R` (the root,
///   mirrored for side -1) along `(0, -sin a1, cos a1)` and `(0, -sin a2, cos a2)` (`a1, a2` the
///   hang's angles) with `layout.segment_length` each, and `gun = hangingWeaponBox(joint[2],
///   identity chest, h, rail, railHangSlide(rail, h, layout.hang.rear_drop))` with `h =
///   weaponFrameVec(k_grapple_launcher_half_extents)` for `k_grapple`, else
///   `weaponFrameVec(weaponFoldedHalfExtents(w))`, and `rail = *weaponRail(w, side > 0 ? k_arm :
///   k_large)`: the gun's claw anchor is on the effector. For the table's layout this is the
///   resting arm of `armPose` / `carrierArmPoses` and `armWeaponBoxPose` / `idleWeaponPose` on
///   `armLayoutState(suit, 0)` within 1e-6 mm. Pure.
/// \pre as `armLayoutDrawn`.
[[nodiscard]] ArmLayoutHang armLayoutHang(ArmLayout const& layout, suit::SuitType suit,
                                          weapon::WeaponType w, double side);

/// \brief The model-frame ready pose of gun `w` on `side` of `layout` at view pitch `pitch_deg`
///   and progress `tau` (PLAN-arm-weapon-ready Design §3): with `H = armLayoutHang(layout, suit, w,
///   side)`, `D = armLayoutDrawn(layout, suit, w, side, pitch_deg)`, `rail = *weaponRail(w, side >
///   0 ? k_arm : k_large)`, `R` the root (`layout.root`, mirrored for side -1), `l =
///   layout.segment_length`, the hang slide `g0 = railHangSlide(rail, h, layout.hang.rear_drop)`
///   (`h` the hang half extents as `armLayoutHang`), the drawn slide `g1 = railReachSlide(R, (1 -
///   k_rail_arm_soft_reach_band) * 2 l, D.held, rail)`, the via `V` the point of
///   `detail::armReadyViaOffset(layout.ready, e, side)` (`e` the elevation of
///   `armLayoutAim(suit, pitch_deg).frame` in degrees, `asin` of its `z`) and `h1 = D.hint`:
///   `armReadySolve(identity chest, R, l, H.joint, H.gun, g0, D.held, g1, rail, V, hv, h1, tau)`
///   with `hv = railArmFireHint(identity chest, layout.ready.via_hint, side)` on side +1 and
///   `railArmFireHint(identity chest, layout.ready.large_via_hint, side)` on side -1. For
///   the table's layout this is `armReadyPose(armLayoutState(suit, pitch_deg), armLayoutAim(suit,
///   pitch_deg), side, w, tau)` within 1e-6 mm (A5). Pure.
/// \pre as `armLayoutDrawn`.
[[nodiscard]] ArmReadyPose armLayoutReady(ArmLayout const& layout, suit::SuitType suit,
                                          weapon::WeaponType w, double side, double pitch_deg,
                                          double tau);

/// \brief Every firing violation of `layout` over both sides' gun sets and
///   `k_arm_layout_pitches`, one per `(side, gun, pitch, kind)` with the first obstacle in solid
///   order, sorted. Empty means every covered arm gun has a clip-free, reached firing pose at
///   every pitch of the set (PLAN-utility-arm-layout A3). Pure, deterministic.
/// \pre `suit` valid; `layout.segment_length > 0`.
/// \detail With `D = armLayoutDrawn(layout, suit, w, side, p)`, its chain's segment axes sampled at
///   41 points each (ends included), the gun's parts `weaponPartPoses(D.held, w, 0, 0, 0, c)` (`c =
///   k_arm` or `k_large`; fold 0, a settled draw's `1 - weaponOpenFraction`; the rail last) sampled
///   on their surfaces (a `k_box` part on a 5 x 5 grid on each face, edges included; a `k_cylinder`
///   or `k_frustum` part on 16 around x 9 along its mantle plus each cap's centre), the body `B =
///   buildBody(layout.body)` without the human arm kinds (`k_upper_arm`, `k_elbow_joint`,
///   `k_forearm`, `k_hand`), the orbs `suitThrusters(suit)` and the segment radius `r =
///   k_utility_arm_segment_radius`:
///   - `k_unreached`: `railReachInterval(R, c, D.held, rail)` is empty (`R`, `c`, `rail` as
///     `armLayoutDrawn`);
///   - `k_hint_chord`: the angle between `D.hint` and `T - R` (`T` the claw anchor at the drawn
///     slide) is below `k_arm_hint_chord_min_deg`;
///   - `k_arm_body`: a segment sample lies within `r` of a part of `B` other than `k_backpack`
///     (`bodyPartOutsideMm < r`); the arm's mount region on the pack excepted: a sample within `2
///     r` of the root `R` does not count against a part `R` itself lies within `r` of (the root on
///     the pack's top rear edge lies within `r` of the drawn chest on every suit, 24.0, 27.1
///     and 30.0 mm on the light, medium and heavy, and of the medium's yoke, 32.6 mm), and counts
///     against every other part (accepted deviation from the plan, orchestrator decision D16);
///   - `k_arm_orb`: a segment sample lies within `r + orb radius` of an orb's centre;
///   - `k_arm_gun`: a segment sample lies within `r` of a gun part (a box's exact distance, a
///     cylinder's exact distance, a frustum as the cylinder of its larger radius), samples within
///     `2 r` of the effector ignored (the claws' region);
///   - `k_gun_body`: a gun sample lies inside a part of `B` (`bodyPartOutsideMm < 0`), `k_backpack`
///     included;
///   - `k_gun_orb`: a gun sample lies strictly inside an orb.
///   On the table's layout (`suitArmLayout`) emptiness is measured, not promised on every suit
///   (PLAN-utility-arm-layout stop condition 1, orchestrator decisions D16, D18: the anchored
///   search's rows of 2026-10-06 keep 185, 195 and 326 violations on the light, medium and heavy),
///   grouped as `(side, kind, obstacle part): guns, pitches`:
///   - light: (+1, `k_arm_body`, head): every gun at about -70..+5; (+1, `k_arm_body`, neck):
///     -85..-50; (+1, `k_arm_body`, yoke): every gun at -89 and single pitches between -35 and
///     +10 (chaingun S and grenade launcher S also 89); (+1, `k_arm_gun`): chaingun S 5..50,
///     grenade launcher S 20..45 and -89; (+1, `k_unreached`): every gun at -89, most also -85.
///   - medium: (+1, `k_arm_body`, yoke): every gun from -89 up to -30..+20 (the railgun also
///     75..89, the grapple 89); (+1, `k_arm_body`, chest): railgun 65..70, grapple 80..85; (+1,
///     `k_arm_gun`): every gun at -89; (+1, `k_arm_orb`, right shoulder orb): chaingun S 89; (+1,
///     `k_hint_chord`): railgun 60..89; (+1, `k_unreached`): five guns at -89.
///   - heavy: (+1 and -1, `k_arm_body`, yoke): most guns from -89 up to -60..-10; (+1 and -1,
///     `k_arm_body`, chest): scattered pitches, -85..-15 and 65..89; (+1 and -1, `k_arm_gun`):
///     every gun at -89, the chaingun M also 85..89; (-1, `k_gun_orb`, left shoulder orb): chaingun
///     L 40..89, chaingun M 80..89, mortar 35..40, 60..65 and 80; (+1, `k_gun_orb`, right shoulder
///     orb): chaingun S 85..89; (+1 and -1, `k_unreached`): most guns at -89.
///   The drawn arm's continuity (each segment turning at most 10 degrees per whole pitch degree
///   from -89 to +89, A6) is likewise measured, not promised on every suit: worst 12.41 degrees on
///   the light and 12.38 on the medium (chaingun S, -88..-87), 12.84 on the heavy (mortar, side -1,
///   -87..-86).
[[nodiscard]] std::vector<ArmViolation> armFiringViolations(ArmLayout const& layout,
                                                            suit::SuitType suit);

/// \brief Every hang violation of `layout`, one per `(side, gun, kind, obstacle)`, pitch 0,
///   sorted. Empty means every covered gun hangs clear (PLAN-utility-arm-layout A4). Pure,
///   deterministic.
/// \pre as `armFiringViolations`.
/// \detail With `H = armLayoutHang(layout, suit, w, side)` for every gun `w` of `armGunSet(suit,
///   side)`, its two segments sampled and its gun's parts `weaponPartPoses(H.gun, w, 0, 1, 0, c)`
///   (fold 1, the rest's `1 - weaponOpenFraction`) sampled as in `armFiringViolations`, `B`, the
///   orbs, `r` as there and the stows `armLayoutStows(suit)` (every solid of each):
///   - `k_arm_body`: a segment sample within `r` of a part of `B` other than `k_backpack`, or
///     within `r + 20 mm` of `k_head` or `k_jaw`, with the mount region excepted as for firing;
///   - `k_arm_orb`: as for firing;
///   - `k_arm_stow`: a segment sample within `r` of a stow solid (exact box distance);
///   - `k_arm_gun`: as for firing, against the own hanging gun;
///   - `k_gun_body`: a gun sample inside a part of `B`, the pack included;
///   - `k_gun_orb`: a gun sample strictly inside an orb;
///   - `k_gun_stow`: a gun sample strictly inside a stow solid (zero margin; touching is allowed);
///   - `k_gun_gun` (both sides present): a sample of a side +1 gun strictly inside a part of a
///     side -1 hanging gun, over every pair; reported on the side +1 gun with the side -1 gun's
///     index;
///   - `k_arm_other` (both sides present): a segment sample of one side's arm within `r` of a part
///     of the other side's hanging gun, for every gun of the other side's set; reported on the
///     arm's side with `weapon` the other side's gun and `obstacle` its index in that set.
[[nodiscard]] std::vector<ArmViolation> armHangViolations(ArmLayout const& layout,
                                                          suit::SuitType suit);

/// \brief Every ready violation of `layout` (PLAN-arm-weapon-ready Design §3), one per `(side, gun,
///   pitch, kind)` with the first obstacle, except `k_gun_gun_moving`, which records one per
///   clashing pair (below), sorted. Empty means every covered arm gun readies and
///   stows (the same path backwards) clip-free, on its rail, evenly and without a detour at every
///   pitch of `k_arm_ready_pitches`, and on a suit with a large carrier the lockstep switch between
///   the two sides is clip-free (A3). Pure, deterministic.
/// \pre `suit` valid; `layout.segment_length > 0`.
/// \detail For every side with a gun set (`armGunSet(suit, side)`), every gun `w` of it and every
///   pitch `p` of `k_arm_ready_pitches`, with `Y(tau) = armLayoutReady(layout, suit, w, side, p,
///   tau)`, `R`, `rail` as there, `c = (1 - k_rail_arm_soft_reach_band) * 2 l`, `r =
///   k_utility_arm_segment_radius`, the effector target `P(tau) = railClawAnchor(Y.gun, rail,
///   Y.slide)`, the gun's parts `weaponPartPoses(Y.gun, w, 0, 1 - tau, 0, k_arm or k_large)` (open
///   by `tau`, as `weaponOpenFraction` of a non-pair carrier without a reload) sampled as in
///   `armFiringViolations`, the arm's two segment axes sampled at 41 points each, and the body,
///   orbs and stows of `armFiringViolations` and `armHangViolations`:
///   - at the clip samples `tau = k/40`, `k = 1..39` (the ends are the hang's and the drawn pose's
///     own promises), the first sample at which a kind occurs records it with that sample's first
///     obstacle (in solid order):
///     - `k_unreached`: `|P - R| > c` (the claws would leave the rail);
///     - `k_hint_chord`: the angle between `Y.hint` and `P - R` is below
///       `k_arm_hint_chord_min_deg`;
///     - `k_arm_body`, `k_arm_orb`, `k_arm_gun`, `k_gun_body`, `k_gun_orb`: as in
///       `armFiringViolations` (the mount region excepted for `k_arm_body`; samples within `2 r` of
///       the effector ignored for `k_arm_gun`);
///     - `k_arm_stow`, `k_gun_stow`: as in `armHangViolations`;
///     - on a suit with both sides: `k_gun_gun` when a gun sample lies strictly inside a part of
///       the other side's hanging gun `k` (`armLayoutHang`, fold 1) or within `r` of the other
///       side's resting arm (its two segment axes), and `k_arm_other` when a segment sample lies
///       within `r` of a part of the other side's hanging gun `k` or within `2 r` of the other
///       side's resting arm, for every gun `k` of the other side's set in order (`obstacle` its
///       index);
///   - `k_gun_gun_moving` (both sides present, pitches -89, 0 and 89 only): for every pair (side +1
///     gun `a`, side -1 gun `b`) and every clip sample `tau`, `a` at `tau` with `b` at `1 - tau`
///     (recorded on side +1, `weapon` `a`, `obstacle` `b`'s index) and `b` at `tau` with `a` at `1
///     - tau` (side -1, `weapon` `b`, `obstacle` `a`'s index): a sample of either gun strictly
///     inside a part of the other, or a segment sample of either arm within `r` of a part of the
///     other gun or of a segment sample of the other arm (PLAN-arm-weapon-ready R6). So a gun may
///     carry one entry per clashing partner, each with that partner as `obstacle`. One geometric
///     check per pair serves both entries: the stow is the ready reversed, so "`a` at `tau`, `b`
///     at `1 - tau`" over every clip sample is the same set of pose pairs as "`b` at `tau`, `a` at
///     `1 - tau`", and a clash is recorded on both sides or on neither;
///   - `k_uneven` (R5): over `tau_k = k/100`, `k = 0..100`, for the quantities, in order, segment
///     1's direction, segment 2's direction, the gun's `forward`, the gun's `up` (each step the
///     angle in degrees between consecutive samples), the gun's centre and the effector `joint[2]`
///     (each step the distance in mm): with `total` the sum of a quantity's 100 steps, a step above
///     `2 * total / 100 + f` (`f` 0.5 degrees for directions, 1 mm for points); `obstacle` the
///     first such quantity's index;
///   - `k_long`: the gun centre's path (the sum of its 100 steps) longer than `2 * |D.held.center -
///     H.gun.center| + 200 mm` (`obstacle` 0), else the effector's path longer than `2 * |T1 - E0|
///     + 200 mm` (`obstacle` 1; `E0 = H.joint[2]`, `T1 = P(1)`).
///   Ordering and duplicates as `armFiringViolations`.
///   On the table's layout (`suitArmLayout`) emptiness is measured, not met on any suit
///   (PLAN-arm-weapon-ready stop condition 1, orchestrator decisions D19 and D20; the rows' vias
///   and via hints are `search --ready`'s output of 2026-10-06): 122, 176 and 215 violations on the
///   light, medium and heavy, grouped as `(side, kind, obstacle): guns, pitches` (body solids by
///   `buildBody` index):
///   - light: (+1, `k_arm_body`, head 45, yoke 13): every gun but the grapple at 7 or 8 pitches
///     from -89 (chaingun S and grenade launcher S up to 89); (+1, `k_gun_stow`, stow 2, 27):
///     chaingun S at every pitch, disc, shuriken and grenade launcher S from -89 up to -45..-30
///     (the hang touches stow 2 with zero margin); (+1, `k_arm_gun`, 13): every gun at -89,
///     chaingun S and grenade launcher S up to 45; (+1, `k_gun_body`, head, 7): the impalers S at
///     -89..-60, grenade launcher S at -89; (+1, `k_unreached`, `k_uneven`): every gun at -89; (+1,
///     `k_long`, effector): railgun at 89.
///   - medium: (+1, `k_arm_body`, yoke, 104): every gun at every pitch; (+1, `k_gun_body`, head,
///     22): every gun from -89 up to -75..-45; (+1, `k_arm_stow`, stow 12 or 13, 18): every gun at
///     75..89 (railgun 30..60, grapple 60..89); (+1, `k_gun_stow`, stow 2, 13): chaingun S at every
///     pitch; (+1, `k_unreached`, `k_arm_gun`): most guns at -89; (+1, `k_hint_chord`): railgun
///     60..89; (+1, `k_arm_orb`, orb 5): two guns at 89; one `k_uneven` (chaingun S, -89).
///   - heavy: (both sides, `k_arm_body`, yoke or chest, 40 and 61): most guns from -89 up to
///     -60..-15 (the railgun, chaingun L, grenade launcher L and mortar also up to 89); (-1,
///     `k_arm_gun`, 62): the four impalers M/L at every pitch (their limbs open into the arm),
///     every other gun at -89; (+1, `k_arm_gun`): every gun at -89; (-1, `k_gun_body`, head or
///     solid 8, 5): the impalers and the mortar at -89; (+1, `k_gun_body`, solid 19): the impalers
///     S at -89; (both sides, `k_unreached`, `k_uneven`): guns at -89; (-1, `k_gun_orb`, orb 8, 7):
///     the chainguns and the mortar at 45..89; (+1, `k_gun_orb`, orb 9): chaingun S at 89; (-1,
///     `k_arm_orb`, orb 8): three guns at 89; (both sides, `k_long`, effector): four guns at 89;
///     no `k_gun_gun_moving`, no `k_gun_stow`.
[[nodiscard]] std::vector<ArmViolation> armReadyViolations(ArmLayout const& layout,
                                                           suit::SuitType suit);

/// \brief `min(armReadyViolations(layout, suit).size(), limit + 1)`, stopping the evaluation once
///   the count exceeds `limit` (the search's early stop, PLAN-arm-weapon-ready Design §4). Pure,
///   deterministic.
/// \pre as `armReadyViolations`.
[[nodiscard]] std::size_t armReadyViolationCount(ArmLayout const& layout, suit::SuitType suit,
                                                 std::size_t limit);

/// \brief The idle three-segment utility arm's violations of `ArmGeometry`'s clauses (a), (b'),
///   (c) at `layout.idle_tilt_back`, kind `k_idle`, pitch 0, sorted. Pure,
///   deterministic.
/// \pre as `armFiringViolations`.
/// \detail The arm from `layout.root` along `(0, -sin φ, cos φ)`, `(0, -1, 0)`, `(0, 0, -1)` (`φ =
///   layout.idle_tilt_back`) with lengths `{l, l, k_utility_arm_hand_segment_length}`, each segment
///   sampled at 41 points: (a) a sample within `r + 20 mm` of a stow solid of `armLayoutStows`
///   (the solid grown by 10 mm, the arm by `r + 10`), one violation per stow (side +1, `weapon` the
///   stow's weapon, `obstacle` the stow's index); (b') with a large carrier, a sample within `r +
///   20 mm` of a part of a gun of `armGunSet(suit, -1)` hanging as `armLayoutHang` places it (fold
///   1), one per gun (side -1, `weapon` that gun, `obstacle` its index); (c) a sample of segments 1
///   or 2 nearer than `L.head_reach + r + 20 mm` to `L.head_center` (`L =
///   bodyLandmarks(layout.body)`), one violation (side +1, `weapon` k_none, `obstacle` 0).
[[nodiscard]] std::vector<ArmViolation> idleTiltViolations(ArmLayout const& layout,
                                                           suit::SuitType suit);

/// \brief One hand-held clearance failure: carrier class, weapon, pitch (degrees).
struct HandMountViolation {
    weapon::WeaponCategoryType carrier;
    weapon::WeaponType weapon;
    I32 pitch_deg;
    auto operator<=>(HandMountViolation const&) const = default;
};

/// \brief Every `(carrier, weapon, pitch)` at which a hand-held gun clips the core body, sorted.
///   Pure, deterministic.
/// \pre `suit` valid.
/// \detail For every carrier class `c` of `k_side_arm`, `k_small`, `k_medium` that `suit` has
///   (`describe(suit).capacity`) and every weapon `w` whose category is `k_side_arm`, `k_small` or
///   `k_medium` and ranks `<= c` (the set of `firingWeaponPose`'s clearance contract), at every
///   pitch `p` of `k_arm_layout_pitches`: the mount `F = detail::mountPoint(0, A.frame, o,
///   body.eye_up, body.shoulder_up, s)` with `A = armLayoutAim(suit, p)`, `o = sidearm` for
///   `k_side_arm` and `hand` otherwise, and `s` the mount's entry of `derivedSteepStandoffs(body,
///   body.eye_up, firing, describe(suit).capacity)` (`firing` the row's with `hand` and `sidearm`
///   in place); the box `detail::weaponPoseAt(F, A, w)`; its parts `weaponPartPoses(box, w, spin,
///   0, 0, c)` at spin 0 and at half a barrel step (`pi / n`, `n` the number of spinning parts;
///   only 0 when there are none), the trigger box excepted when engaged, sampled as in
///   `armFiringViolations`. One violation per `(c, w, p)` when a sample lies strictly inside a part
///   of `buildCoreBody(body)` other than the human arm kinds (`bodyPartOutsideMm < 0`).
[[nodiscard]] std::vector<HandMountViolation> handMountViolations(suit::SuitType suit,
                                                                  BodyProportions const& body,
                                                                  FrameOffsetMm hand,
                                                                  FrameOffsetMm sidearm);

}  // namespace unbound
