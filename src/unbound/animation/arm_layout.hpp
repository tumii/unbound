#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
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

// The weapon-arm layout model: one candidate layout of a suit's weapon arms (base, segment
// length, fire hint, hang, idle tilt, arm-gun firing offset, ready via) evaluated on the body the
// player sees at each view pitch, and the violation predicates the search tool
// (`//tools/arm_layout`) minimises and the tests assert. The model frame is the body frame read
// as world coordinates: `x` right, `y` forward, `z` up, feet at the origin; it is the frame of a
// `PlayerState` at the origin with `look.view_yaw` 90 degrees (`armLayoutState`). At view pitch
// `p` the body is posed by the look (`armLayoutMotion(p)`, `armLayoutTorso`): the chest carries
// the root, the hang, the idle arm, the stows, the chest-borne orbs and the ready via; the head
// carries the helmet and the jaw; the held gun is world-referenced, as the simulation places it.
// At pitch 0 the posed body is the rest body, whose chest axes are the unit axes. For the table's
// own layout (`suitArmLayout`) the model's poses equal the runtime's (`armPose`,
// `carrierArmPoses`, `armWeaponBoxPose`, `idleWeaponPose`, `firingWeaponPose`, `armReadyPose` on
// `armLayoutState` with `armLayoutAim` and motion `armLayoutMotion`) within 1e-6 mm.
// Presentation and tooling only; no simulation code reads it. Pure, deterministic.
namespace unbound {

/// \brief One candidate arm layout of a suit: `root` the utility arm's base (side +1; side -1 is
///   `mirroredAcrossRight(root)`), `segment_length` the weapon arm's `l` (both segments),
///   `fire_hint`, `hang`, `idle_tilt_back`, and `right_shoulder` the `firing[k_right_shoulder]`
///   offset (aim frame; side -1 uses its mirror), and `ready` the ready path's via (side -1 uses
///   its mirror). Every other input, the body (`suitBody(suit)`, its proportions
///   `suitGeometry(suit).body_proportions`) included, is read from the suit table; no body field
///   is a candidate.
struct ArmLayout {
    FrameOffsetMm root;
    MilliMeterI32 segment_length;
    ArmFireHint fire_hint;
    ArmHang hang;
    DegreeI32 idle_tilt_back;
    FrameOffsetMm right_shoulder;
    ArmReadyPath ready;
};

/// \brief The table's own layout of `suit`: `{arm.root, arm.segment_lengths[0], arm.fire_hint,
///   arm.hang, arm.idle_tilt_back, firingOffset(suit, k_right_shoulder), arm.ready}` of
///   `suitGeometry(suit)`. Pure.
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

/// \brief The pitches (degrees) every ready promise quantifies over:
///   -89, -75, -60, -45, -30, -15, 0, 15, 30, 45, 60, 75, 89 (13 values, ascending).
inline constexpr std::array<I32, 13> k_arm_ready_pitches{-89, -75, -60, -45, -30, -15, 0,
                                                         15,  30,  45,  60,  75,  89};

/// \brief The half width (degrees) of the pitch band in which every firing and ready violation is
///   asserted (developer decision): `|pitch| <= 60`. Outside it only `k_view`, `k_gun_head` and
///   `k_arm_head` are asserted (`armViolationAsserted`).
inline constexpr I32 k_arm_fire_band_deg = 60;

/// \brief The smallest angle (degrees) the drawn arm's elbow hint keeps from its root-to-target
///   chord (engineering: keeps the elbow from flipping).
inline constexpr double k_arm_hint_chord_min_deg = 20.0;

/// \brief How far out on the view ray the model's aim target lies (the conditions of the
///   weapon-arm promises).
inline constexpr MilliMeterF64 k_arm_layout_target_mm = 10'000.0 * mm;

/// \brief The step (mm) between the view ray's samples of `k_view` (the look-pitch view rule's).
inline constexpr double k_arm_view_step_mm = 5.0;

/// \brief How far (mm) the view ray of `k_view` reaches from the eye (the look-pitch view rule's).
inline constexpr double k_arm_view_length_mm = 3000.0;

/// \brief The head margin (mm) of the resting arms: the hanging weapon arm keeps `r + 20 mm` from
///   the drawn helmet and jaw (`k_arm_head` of `armHangViolations`), the idle arm `L.head_reach +
///   r + 20 mm` from the head centre (`idleTiltViolations` clause (c)), and the root `r + 20 mm`
///   from the helmet and jaw (`armRootViolations`), `r = k_utility_arm_segment_radius`.
inline constexpr double k_arm_head_margin_mm = 20.0;

/// \brief The model state of `suit` at view pitch `pitch_deg`: a default `PlayerState` with
///   `suit_type = suit`, the body at the origin, `look.view_yaw = yawToQuantum(pi / 2)` and
///   `look.view_pitch = pitchToQuantum(pitch_deg in radians)`, at rest (no switch, no motion).
///   Pure.
/// \pre `suit` valid.
[[nodiscard]] PlayerState armLayoutState(suit::SuitType suit, double pitch_deg);

/// \brief The body motion the model poses at view pitch `pitch_deg`: `applyLookPose(BodyMotion{},
///   pitch_deg * pi / 180)` (animation/body_motion_drive.hpp). At 0 it is `BodyMotion{}` exactly.
///   Pure.
/// \pre `pitch_deg` finite.
[[nodiscard]] BodyMotion armLayoutMotion(double pitch_deg);

/// \brief The model's posed skeleton at view pitch `pitch_deg`: `torsoSkeletonPose(
///   armLayoutState(suit, pitch_deg), (0, cos p, sin p), armLayoutMotion(pitch_deg))` (`p` in
///   radians). Its chest carries the root, the hang, the idle arm, the stows, the chest-borne orbs
///   and the ready via; its head carries `k_head` and `k_jaw`. At pitch 0 it is the rest skeleton:
///   every bone's axes are the unit axes `(1, 0, 0)`, `(0, 1, 0)`, `(0, 0, 1)`. At a negative
///   pitch the chest bends forward (`lookPose`'s torso pitch), at a positive one it leans back.
///   Pure.
/// \pre `suit` valid; `pitch_deg` finite.
[[nodiscard]] SkeletonPose armLayoutTorso(suit::SuitType suit, double pitch_deg);

/// \brief The model aim at view pitch `pitch_deg`: `{view, E + view * k_arm_layout_target_mm}` with
///   `view = (0, cos p, sin p)` (`p` in radians) and `E = eyePointForLook(armLayoutState(suit,
///   pitch_deg), pi / 2, p)` (the eye moved by the look, physics/weapon_pose.hpp); its `frame` is
///   `view` exactly. Pure.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-05-04 Look rig limits, eye margins, tests
[[nodiscard]] WeaponAim armLayoutAim(suit::SuitType suit, double pitch_deg);

/// \brief The arm guns the promises cover on `side`: +1 `k_railgun`, `k_grapple` and every
///   `k_small` weapon except `k_ball_launcher` (the arm-slot guns; side arms in the arm slot are
///   postponed); -1 (only when `describe(suit).capacity.large > 0`,
///   else empty) every `k_large` and every `k_medium` weapon (the large carrier's guns). In
///   `weapon::WeaponType` order, no duplicates. Never a side arm: a side arm in the arm slot hangs
///   and draws by the same rules, but no promise covers it (measured, not promised). Pure.
/// \pre `suit` valid; `side` +1 or -1.
[[nodiscard]] std::span<weapon::WeaponType const> armGunSet(suit::SuitType suit, double side);

/// \brief What a layout violation is: the arm out of reach (`k_unreached`), its hint too close to
///   its chord (`k_hint_chord`), an arm segment too close to the body (`k_arm_body`; the helmet
///   and the jaw excepted), an orb, its own gun, a stow or the other side's hanging gun
///   (`k_arm_*`), a gun sample inside the body (`k_gun_body`; the helmet and the jaw excepted), an
///   orb, a stow or the other hanging gun (`k_gun_*`), or a clause of the idle tilt rule
///   (`k_idle`); for the ready path the heavy's two guns touching during a lockstep switch
///   (`k_gun_gun_moving`), a step faster than twice its path's average (`k_uneven`) and a detour
///   (`k_long`); a gun sample inside the drawn helmet or jaw (`k_gun_head`), an arm segment too
///   close to them (`k_arm_head`), the arm or its gun on the view ray (`k_view`), a resting arm
///   rising above the helmet (`k_silhouette`), and a root off the yoke or too close to the head
///   or neck (`k_root`).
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
    k_long,
    k_gun_head,
    k_arm_head,
    k_view,
    k_silhouette,
    k_root
};

/// \brief One violation: `side` (+1/-1), `weapon`, `pitch_deg`, `kind`, and `obstacle`, the index
///   of the obstacle in its solid list: a body part's index in `suitBody` order (`k_arm_body`,
///   `k_gun_body`, `k_arm_head`, `k_gun_head`), an orb's index in `suitThrusters` order
///   (`k_*_orb`), a stow's index in `armLayoutStows` order (`k_*_stow`, `k_idle` clause (a)), the
///   other gun's index in its side's `armGunSet` (`k_gun_gun`, `k_arm_other`, `k_idle` clause
///   (b')); `k_view` 0 for the arm, 1 for the gun; `k_root` 0 for the attachment, 1 for the head
///   or jaw, 2 for the neck; 0 when none applies (`k_unreached`, `k_hint_chord`, `k_arm_gun`,
///   `k_idle` clause (c), `k_silhouette`). For the ready kinds: `k_gun_gun_moving` the other side's
///   gun's index in its `armGunSet`; `k_uneven` the first uneven quantity, 0 segment 1, 1 segment
///   2, 2 the gun's `forward`, 3 its `up`, 4 its centre, 5 the effector; `k_long` 0 for the gun
///   centre's path, 1 for the effector's. `idleTiltViolations` and `armRootViolations` document
///   their own `side` and `weapon`. Totally ordered by `(side, weapon, pitch_deg, kind,
///   obstacle)`.
struct ArmViolation {
    I32 side;
    weapon::WeaponType weapon;
    I32 pitch_deg;
    ArmViolationKind kind;
    std::size_t obstacle;
    auto operator<=>(ArmViolation const&) const = default;
};

/// \brief Whether violation `v` of `armFiringViolations` or `armReadyViolations` is asserted:
///   `|v.pitch_deg| <= k_arm_fire_band_deg`, or `v.kind` is `k_view`, `k_gun_head` or
///   `k_arm_head` (asserted at every pitch). Every other entry is measured, not promised. Pure.
[[nodiscard]] constexpr bool armViolationAsserted(ArmViolation const& v) {
    I32 const magnitude = v.pitch_deg < 0 ? -v.pitch_deg : v.pitch_deg;
    return magnitude <= k_arm_fire_band_deg || v.kind == ArmViolationKind::k_view ||
           v.kind == ArmViolationKind::k_gun_head || v.kind == ArmViolationKind::k_arm_head;
}

/// \brief One stow obstacle of the model: the stowed box of `weapon` on the carrier `carrier` and
///   its trigger box (`solids[1]`, engaged as `weaponTriggerBox(weapon, carrier)` is), body frame
///   at rest.
struct ArmLayoutStow {
    weapon::WeaponType weapon;
    weapon::WeaponCategoryType carrier;
    std::array<WeaponBoxPose, 2> solids;
    std::size_t solid_count;
};

/// \brief The stow obstacles of `suit` at rest: for the small carrier (when `capacity.small > 0`)
///   every `k_side_arm` and `k_small` weapon, then for the medium carrier (when `capacity.medium >
///   0`) every `k_side_arm`, `k_small` and `k_medium` weapon, each in `weapon::WeaponType` order,
///   except `k_ball_launcher`; each the `detail::swingKeyframeFor(armLayoutState(suit, 0), its
///   torso, weapon, carrier, k_stow)` box (folded envelope) plus, as a second solid, its trigger
///   box posed in that box's frame. Each is taken alone (as if the only stowed gun). Reads only the
///   pack's rear and top, the stow floor (`SuitGeometry::stow_floor_up`) and the small pair's
///   radius of the table, which the arm-layout search never moves. At view pitch `p` the
///   predicates use the same stows carried by the chest of `armLayoutTorso(suit, p)` (the
///   `k_stow` key on that torso). Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ArmLayoutStow> armLayoutStows(suit::SuitType suit);

/// \brief `armLayoutStows(suit)` with every small-carrier stow's solids (`carrier == k_small`)
///   translated by `(0, 0, stow_floor_up - suitGeometry(suit).stow_floor_up)` (mm, body frame);
///   every other stow unchanged; same order and count. Exact, because the stow floor enters the
///   small stow only as that offset (`swingKeyframe` `k_stow`). So `armLayoutStowsAt(suit,
///   suitGeometry(suit).stow_floor_up)` equals `armLayoutStows(suit)`; any other floor gives the
///   stows at that floor. Pure.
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
///   `pitch_deg`, model frame, on the look-posed body: with the aim `A = armLayoutAim(suit,
///   pitch_deg)`, `T = armLayoutTorso(suit, pitch_deg)` and `Q` its chest bone, `F =
///   detail::mountPoint(0, A.frame, o, eye_height, shoulder_up, {0, 0})` (`o =
///   layout.right_shoulder`, mirrored for side -1; `eye_height` and `shoulder_up` of the row's
///   `body_proportions`), `held = detail::weaponPoseAt(F, A, w)` (for `k_grapple`
///   `detail::grappleBoxAt(F, A)`), `rail = *weaponRail(w, side > 0 ? k_arm : k_large)`, the root
///   `R = restPointOn(suit, T, k_chest, layout.root)` (the root mirrored for side -1), `l =
///   layout.segment_length`, `c = (1 - k_rail_arm_soft_reach_band) * 2 l`, `slide =
///   railReachSlide(R, c, held, rail)`, `hint = railArmFireHint(Q, layout.fire_hint, side)` and
///   `arm = railArmSolve(R, l, l, hint, held, rail, slide)`. The held gun is world-referenced: it
///   does not move with the body. For the table's layout this is `armPose` (side +1) or the large
///   arm of `carrierArmPoses` (side -1) and `firingWeaponPose` / `armWeaponBoxPose` of a settled
///   draw on `armLayoutState(suit, pitch_deg)` with `armLayoutAim` and motion
///   `armLayoutMotion(pitch_deg)`, within 1e-6 mm (the heavy's `firing[k_left_shoulder]` is the
///   mirror of its right one, static_asserted). Pure.
/// \pre `suit` valid; `weaponRail(w, side > 0 ? k_arm : k_large)` engaged; `layout.segment_length >
///   0`; `side` +1 or -1.
[[nodiscard]] ArmLayoutDrawn armLayoutDrawn(ArmLayout const& layout, suit::SuitType suit,
                                            weapon::WeaponType w, double side, double pitch_deg);

/// \brief The hanging weapon arm and its gun: `joint` root, elbow, effector.
struct ArmLayoutHang {
    std::array<Vec3<Length>, 3> joint;
    WeaponBoxPose gun;
};

/// \brief The hanging weapon arm and gun `w` on `side` of `layout` at view pitch `pitch_deg`
///   (default 0, the rest), model frame, on the look-posed body: with `T = armLayoutTorso(suit,
///   pitch_deg)` and `Q` its chest bone, `joint` the forward kinematics from `R = restPointOn(suit,
///   T, k_chest, layout.root)` (the root mirrored for side -1) along `boneDirection(Q, (0, -sin
///   a1, cos a1))` and `boneDirection(Q, (0, -sin a2, cos a2))` (`a1, a2` the hang's angles) with
///   `layout.segment_length` each, and `gun = hangingWeaponBox(joint[2], Q, h, rail,
///   railHangSlide(rail, h, layout.hang.rear_drop))` with `h =
///   weaponFrameVec(k_grapple_launcher_half_extents)` for `k_grapple`, else
///   `weaponFrameVec(weaponFoldedHalfExtents(w))`, and `rail = *weaponRail(w, side > 0 ? k_arm :
///   k_large)`: the gun's claw anchor is on the effector. The hang rides on the chest: every pitch
///   gives the rest hang moved rigidly by the chest. For the table's layout this is the resting arm
///   of `armPose` / `carrierArmPoses` and `armWeaponBoxPose` / `idleWeaponPose` on
///   `armLayoutState(suit, pitch_deg)` with motion `armLayoutMotion(pitch_deg)` within 1e-6 mm.
///   Pure.
/// \pre as `armLayoutDrawn`.
[[nodiscard]] ArmLayoutHang armLayoutHang(ArmLayout const& layout, suit::SuitType suit,
                                          weapon::WeaponType w, double side,
                                          double pitch_deg = 0.0);

/// \brief The model-frame ready pose of gun `w` on `side` of `layout` at view pitch `pitch_deg`
///   and progress `tau`, on the look-posed body: with `T = armLayoutTorso(suit, pitch_deg)`, `Q`
///   its chest bone, `H = armLayoutHang(layout, suit, w, side, pitch_deg)`, `D =
///   armLayoutDrawn(layout, suit, w, side, pitch_deg)`, `rail = *weaponRail(w, side > 0 ? k_arm :
///   k_large)`, `R` the posed root (as `armLayoutDrawn`), `l = layout.segment_length`, the hang
///   slide `g0 = railHangSlide(rail, h, layout.hang.rear_drop)` (`h` the hang half extents as
///   `armLayoutHang`), the drawn slide `g1 = railReachSlide(R, (1 - k_rail_arm_soft_reach_band) *
///   2 l, D.held, rail)`, the via `V = restPointOn(suit, T, k_chest,
///   detail::armReadyViaOffset(layout.ready, e, side))` (`e` the elevation of
///   `armLayoutAim(suit, pitch_deg).frame` in degrees, `asin` of its `z`) and `h1 = D.hint`:
///   `armReadySolve(Q, R, l, H.joint, H.gun, g0, D.held, g1, rail, V, hv, h1, tau)` with `hv =
///   railArmFireHint(Q, layout.ready.via_hint, side)` on side +1 and `railArmFireHint(Q,
///   layout.ready.large_via_hint, side)` on side -1. For the table's layout this is
///   `armReadyPose(armLayoutState(suit, pitch_deg), armLayoutAim(suit, pitch_deg), side, w, tau,
///   armLayoutMotion(pitch_deg))` within 1e-6 mm. Pure.
/// \pre as `armLayoutDrawn`.
[[nodiscard]] ArmReadyPose armLayoutReady(ArmLayout const& layout, suit::SuitType suit,
                                          weapon::WeaponType w, double side, double pitch_deg,
                                          double tau);

/// \brief Every firing violation of `layout` over both sides' gun sets and `k_arm_layout_pitches`
///   on the look-posed body, one per `(side, gun, pitch, kind)` with the first obstacle in solid
///   order, sorted. Empty means every covered arm gun has a clip-free, reached firing pose that
///   leaves the view clear at every pitch of the set. Pure, deterministic.
/// \pre `suit` valid; `layout.segment_length > 0`.
/// \detail At each pitch `p`, with `D = armLayoutDrawn(layout, suit, w, side, p)`, `R` its root,
///   its chain's segment axes sampled at 41 points each (ends included), the gun's parts
///   `weaponPartPoses(D.held, w, 0, 0, 0, c)` (`c = k_arm` or `k_large`; fold 0, a settled draw's
///   `1 - weaponOpenFraction`; the rail last) sampled on their surfaces (a `k_box` part on a 5 x 5
///   grid on each face, edges included; a `k_cylinder` or `k_frustum` part on 16 around x 9 along
///   its mantle plus each cap's centre), the body `B` the parts of `suitBody(suit)` without the
///   human arm kinds (`k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand`), each placed on
///   `armLayoutTorso(suit, p)` (`bodyPartPosesOn`) and measured as `posedBodyPartOutsideMm` of
///   the drawn layer does, the orbs `suitThrusters(suit)` with their centres `restPointOn(suit,
///   T, thrusterBone(orb), centre)`, the segment radius `r = k_utility_arm_segment_radius` and the
///   view ray's samples `E + view * (5 k)` mm, `k = 1 .. 600` (`E` the eye and `view` the frame of
///   `armLayoutAim(suit, p)`; `k_arm_view_step_mm` over `k_arm_view_length_mm`):
///   - `k_unreached`: `railReachInterval(R, c, D.held, rail)` is empty (`c`, `rail` as
///     `armLayoutDrawn`);
///   - `k_hint_chord`: the angle between `D.hint` and `T1 - R` (`T1` the claw anchor at the drawn
///     slide) is below `k_arm_hint_chord_min_deg`;
///   - `k_arm_body`: a segment sample lies within `r` of a part of `B` other than `k_backpack`,
///     `k_head` and `k_jaw` (`outside < r`), except the mount region: a sample within `2 r` of `R`
///     does not count against `k_yoke` or `k_chest` when `R` itself lies within `r` of that part;
///     it counts against every other part, `k_neck` included;
///   - `k_arm_head`: a segment sample lies within `r` of `k_head` or `k_jaw` (never exempt);
///   - `k_arm_orb`: a segment sample lies within `r + orb radius` of an orb's centre;
///   - `k_arm_gun`: a segment sample lies within `r` of a gun part (a box's exact distance, a
///     cylinder's exact distance, a frustum as the cylinder of its larger radius), samples within
///     `2 r` of the effector ignored (the claws' region);
///   - `k_gun_body`: a gun sample lies inside a part of `B` other than `k_head` and `k_jaw`
///     (`outside < 0`), `k_backpack` included;
///   - `k_gun_head`: a gun sample lies inside `k_head` or `k_jaw`;
///   - `k_gun_orb`: a gun sample lies strictly inside an orb;
///   - `k_view`: a view ray sample lies within `r` of a segment axis of the drawn arm (obstacle 0),
///     else strictly inside a part of the held gun (obstacle 1).
///   On the table's layout no entry is `armViolationAsserted`. The entries outside the band are
///   measured, not promised (22 on the light, 22 on the medium, 74 on the heavy), grouped as
///   `(side, kind, obstacle): guns, pitches` (body parts by `suitBody` index, orbs by
///   `suitThrusters` index):
///   - light: (+1, `k_arm_body`, yoke 3) and (+1, `k_arm_orb`, orb 3): every gun at -89 (the
///     grapple only the first); (+1, `k_arm_gun`): chaingun S at 65..85, grenade launcher S at
///     70..85.
///   - medium: (+1, `k_arm_body`, yoke 3): every gun at -89; (+1, `k_arm_gun`): every gun at -89,
///     grenade launcher S and railgun also up to 85.
///   - heavy: (both sides, `k_unreached`): every gun at -89; (-1, `k_arm_body`, part 8): the
///     medium guns and the mortar at -89..-80; (+1, `k_arm_body`, part 19): the small guns at
///     -89..-85; (both sides, `k_arm_gun`): every gun at -89, some also at -85.
///   Continuity: on the table's layout, for every covered gun and side, each of the drawn arm's
///   two segments (`armLayoutDrawn`'s chain) turns by at most 10 degrees between consecutive
///   whole-degree pitches `p` and `p + 1` with `-k_arm_fire_band_deg <= p < k_arm_fire_band_deg`
///   (the in-band elbow never flips). Outside the band the turn is measured: worst 7.73 degrees
///   below and 4.21 above on the light, 10.76 and 2.40 on the medium, 15.30 and 4.73 on the heavy.
/// \todo ISSUE 26-10-06-05 Arm firing/ready pose clip violations and clearance promise
[[nodiscard]] std::vector<ArmViolation> armFiringViolations(ArmLayout const& layout,
                                                            suit::SuitType suit);

/// \brief Every hang violation of `layout` at every pitch of `k_arm_layout_pitches` on the
///   look-posed body (the hang on the posed chest, the head pitched), one per `(side, gun, kind,
///   obstacle)` carrying the first pitch in set order at which it occurs, sorted. Empty means
///   every covered gun hangs clear at every look. Pure, deterministic.
/// \pre as `armFiringViolations`.
/// \detail At each pitch `p`, with `H = armLayoutHang(layout, suit, w, side, p)` for every gun `w`
///   of `armGunSet(suit, side)`, its two segments sampled and its gun's parts
///   `weaponPartPoses(H.gun, w, 0, 1, 0, c)` (fold 1, the rest's `1 - weaponOpenFraction`) sampled
///   as in `armFiringViolations`, the posed body `B`, the posed orbs, `r` and the view ray as
///   there and the stows `armLayoutStows(suit)` carried by the posed chest (every solid of each):
///   - `k_arm_body`: a segment sample within `r` of a part of `B` other than `k_backpack`, `k_head`
///     and `k_jaw`, with the mount region excepted as for firing;
///   - `k_arm_head`: a segment sample within `r + k_arm_head_margin_mm` of `k_head` or `k_jaw`;
///   - `k_arm_orb`: as for firing;
///   - `k_arm_stow`: a segment sample within `r` of a stow solid (exact box distance);
///   - `k_arm_gun`: as for firing, against the own hanging gun;
///   - `k_gun_body`, `k_gun_head`: a gun sample inside a part of `B` (the pack included), split
///     as for firing;
///   - `k_gun_orb`: a gun sample strictly inside an orb;
///   - `k_gun_stow`: a gun sample strictly inside a stow solid (zero margin; touching is allowed);
///   - `k_gun_gun` (both sides present): a sample of a side +1 gun strictly inside a part of a
///     side -1 hanging gun, over every pair; reported on the side +1 gun with the side -1 gun's
///     index;
///   - `k_arm_other` (both sides present): a segment sample of one side's arm within `r` of a part
///     of the other side's hanging gun, for every gun of the other side's set; reported on the
///     arm's side with `weapon` the other side's gun and `obstacle` its index in that set;
///   - `k_view`: a view ray sample within `r` of a segment axis of the hanging arm (obstacle 0) or
///     strictly inside a part of the hanging gun (obstacle 1);
///   - `k_silhouette` (pitch 0 only): a segment sample whose `up + r` exceeds `L.head_center.up +
///     L.head_reach` (the drawn helmet's top, `L = bodyLandmarks(row's body_proportions)`).
///   The arm-only kinds (`k_arm_body`, `k_arm_head`, `k_arm_orb`, `k_arm_stow`, `k_arm_other`,
///   arm `k_view`, `k_silhouette`) are recorded on every gun of the side's set.
[[nodiscard]] std::vector<ArmViolation> armHangViolations(ArmLayout const& layout,
                                                          suit::SuitType suit);

/// \brief Every ready violation of `layout` on the look-posed body, one per `(side, gun, pitch,
///   kind)` with the first obstacle, except `k_gun_gun_moving`, which records one per clashing
///   pair (below), sorted. Empty means every covered arm gun readies and stows (the same path
///   backwards) clip-free, on its rail, evenly, without a detour and off the view ray at every
///   pitch of `k_arm_ready_pitches`, and on a suit with a large carrier the lockstep switch between
///   the two sides is clip-free. Pure, deterministic.
/// \pre `suit` valid; `layout.segment_length > 0`.
/// \detail For every side with a gun set (`armGunSet(suit, side)`), every gun `w` of it and every
///   pitch `p` of `k_arm_ready_pitches`, with `Y(tau) = armLayoutReady(layout, suit, w, side, p,
///   tau)`, `R`, `rail` as there, `c = (1 - k_rail_arm_soft_reach_band) * 2 l`, `r =
///   k_utility_arm_segment_radius`, the effector target `P(tau) = railClawAnchor(Y.gun, rail,
///   Y.slide)`, the gun's parts `weaponPartPoses(Y.gun, w, 0, 1 - tau, 0, k_arm or k_large)` (open
///   by `tau`, as `weaponOpenFraction` of a non-pair carrier without a reload) sampled as in
///   `armFiringViolations`, the arm's two segment axes sampled at 41 points each, and the posed
///   body, orbs, view ray and stows of `armFiringViolations` and `armHangViolations` at `p`:
///   - at the clip samples `tau = k/40`, `k = 1..39` (the ends are the hang's and the drawn pose's
///     own promises), the first sample at which a kind occurs records it with that sample's first
///     obstacle (in solid order):
///     - `k_unreached`: `|P - R| > c` (the claws would leave the rail);
///     - `k_hint_chord`: the angle between `Y.hint` and `P - R` is below
///       `k_arm_hint_chord_min_deg`;
///     - `k_arm_body`, `k_arm_head`, `k_arm_orb`, `k_arm_gun`, `k_gun_body`, `k_gun_head`,
///       `k_gun_orb`, `k_view`: as in `armFiringViolations` (the mount region excepted for
///       `k_arm_body`; samples within `2 r` of the effector ignored for `k_arm_gun`);
///     - `k_arm_stow`, `k_gun_stow`: as in `armHangViolations`;
///     - on a suit with both sides: `k_gun_gun` when a gun sample lies strictly inside a part of
///       the other side's hanging gun `k` (`armLayoutHang` at `p`, fold 1) or within `r` of the
///       other side's resting arm (its two segment axes), and `k_arm_other` when a segment sample
///       lies within `r` of a part of the other side's hanging gun `k` or within `2 r` of the other
///       side's resting arm, for every gun `k` of the other side's set in order (`obstacle` its
///       index);
///   - `k_gun_gun_moving` (both sides present, pitches -89, 0 and 89 only): for every pair (side +1
///     gun `a`, side -1 gun `b`) and every clip sample `tau`, `a` at `tau` with `b` at `1 - tau`
///     (recorded on side +1, `weapon` `a`, `obstacle` `b`'s index) and `b` at `tau` with `a` at `1
///     - tau` (side -1, `weapon` `b`, `obstacle` `a`'s index): a sample of either gun strictly
///     inside a part of the other, or a segment sample of either arm within `r` of a part of the
///     other gun or of a segment sample of the other arm. So a gun may carry one entry per
///     clashing partner, each with that partner as `obstacle`. One geometric check per pair serves
///     both entries: the stow is the ready reversed, so "`a` at `tau`, `b` at `1 - tau`" over
///     every clip sample is the same set of pose pairs as "`b` at `tau`, `a` at `1 - tau`", and a
///     clash is recorded on both sides or on neither;
///   - `k_uneven` (R5): over `tau_k = k/100`, `k = 0..100`, for the quantities, in order, segment
///     1's direction, segment 2's direction, the gun's `forward`, the gun's `up` (each step the
///     angle in degrees between consecutive samples), the gun's centre and the effector `joint[2]`
///     (each step the distance in mm): with `total` the sum of a quantity's 100 steps, a step above
///     `2 * total / 100 + f` (`f` 0.5 degrees for directions, 1 mm for points); `obstacle` the
///     first such quantity's index;
///   - `k_long`: the gun centre's path (the sum of its 100 steps) longer than `2 * |D.held.center -
///     H.gun.center| + 200 mm` (`obstacle` 0), else the effector's path longer than `2 * |T1 - E0|
///     + 200 mm` (`obstacle` 1; `E0 = H.joint[2]`, `T1 = P(1)`).
///   Ordering and duplicates as `armFiringViolations`. On the table's layout no entry is
///   `armReadyViolationAsserted`. The rest is measured, not promised (29 on the light, 21 on the
///   medium, 123 on the heavy), grouped as `(side, kind, obstacle): guns, pitches`:
///   - light: (+1, `k_arm_body`, yoke 3) and (+1, `k_arm_orb`, orb 3): every gun at -89; (+1,
///     `k_arm_stow`, stows 2, 3, 4, 8): most guns at 75..89; (+1, `k_arm_gun`): chaingun S and
///     grenade launcher S at 75; (+1, `k_gun_head`): impaler S and EX S at -89 (the light's ready
///     residual); one `k_uneven` (railgun, 89).
///   - medium: (+1, `k_arm_body`, yoke 3): every gun at -89; (+1, `k_arm_gun`): every gun at -89,
///     the impalers S and EX S and grenade launcher S up to -75; (+1, `k_uneven`): railgun and
///     grapple at -89.
///   - heavy: (both sides, `k_unreached`): every gun at -89; (-1, `k_arm_gun`): impaler M, L, EX M
///     and EX L at every pitch (the heavy's ready residual), the other large-arm guns at -89..-75;
///     (-1, `k_arm_body`, part 8) and (+1, `k_arm_body`, part 19): most guns at -89; (+1,
///     `k_arm_gun`) and (both sides, `k_uneven`): most guns at -89.
[[nodiscard]] std::vector<ArmViolation> armReadyViolations(ArmLayout const& layout,
                                                           suit::SuitType suit);

/// \brief Whether ready violation `v` of `armReadyViolations(·, suit)` is asserted:
///   `armViolationAsserted(v)`, except two measured residuals, which are never asserted:
///   - on the light, side +1 `k_gun_head` of `k_impaler_s` and `k_impaler_ex_s` at `|pitch| >
///     k_arm_fire_band_deg` (the gun passes the helmet while readying at the steepest looks);
///   - on the heavy, side -1 `k_arm_gun` of `k_impaler_m`, `k_impaler_l`, `k_impaler_ex_m` and
///     `k_impaler_ex_l` at every pitch (the opening limbs reach the large arm while readying).
///   Every other entry, of these guns or any other, follows `armViolationAsserted`. Pure.
/// \pre `suit` valid.
[[nodiscard]] bool armReadyViolationAsserted(suit::SuitType suit, ArmViolation const& v);

/// \brief `min(n, limit + 1)` with `n` the number of entries of `armReadyViolations(layout, suit)`
///   with `armReadyViolationAsserted`, stopping the evaluation once that count exceeds `limit` (the
///   search's early stop). Pure, deterministic.
/// \pre as `armReadyViolations`.
[[nodiscard]] std::size_t armReadyViolationCount(ArmLayout const& layout, suit::SuitType suit,
                                                 std::size_t limit);

/// \brief The idle three-segment utility arm's violations of `ArmGeometry`'s idle tilt rule at
///   `layout.idle_tilt_back` on the look-posed body, sorted. Pure, deterministic.
/// \pre as `armFiringViolations`.
/// \detail At each pitch `p` of `k_arm_layout_pitches`, with `T = armLayoutTorso(suit, p)` and `Q`
///   its chest bone, the arm from the posed root `R = restPointOn(suit, T, k_chest, layout.root)`
///   along `boneDirection(Q, (0, -sin φ, cos φ))`, `boneDirection(Q, (0, -1, 0))`,
///   `boneDirection(Q, (0, 0, -1))` (`φ = layout.idle_tilt_back`) with lengths `{l, l,
///   k_utility_arm_hand_segment_length}`, each segment sampled at 41 points, `r =
///   k_utility_arm_segment_radius` and `L = bodyLandmarks(row's body_proportions)`:
///   - (a) a sample within `r + 20 mm` of a stow solid of `armLayoutStows` carried by `Q` (the
///     solid grown by 10 mm, the arm by `r + 10`), one violation per stow (side +1, `weapon` the
///     stow's weapon, kind `k_idle`, `obstacle` the stow's index);
///   - (b') with a large carrier, a sample within `r + 20 mm` of a part of a gun of
///     `armGunSet(suit, -1)` hanging as `armLayoutHang(layout, suit, gun, -1, p)` places it (fold
///     1), one per gun (side -1, `weapon` that gun, kind `k_idle`, `obstacle` its index);
///   - (c) a sample of segments 1 or 2 nearer than `L.head_reach + r + k_arm_head_margin_mm` to
///     the posed head centre `restPointOn(suit, T, k_head, L.head_center)`, one violation (side
///     +1, `weapon` `k_none`, kind `k_idle`, `obstacle` 0);
///   - (d) at pitch 0 only, a sample of segments 1 or 2 whose `up + r` exceeds `L.head_center.up +
///     L.head_reach` (the drawn helmet's top), one violation (side +1, `weapon` `k_none`, kind
///     `k_silhouette`, `obstacle` 0);
///   - (e) a view ray sample (as `armFiringViolations`) within `r` of a segment axis of the
///     three-segment arm, one violation (side +1, `weapon` `k_none`, kind `k_view`, `obstacle` 0).
///   Each entry carries the first pitch in set order at which it occurs.
[[nodiscard]] std::vector<ArmViolation> idleTiltViolations(ArmLayout const& layout,
                                                           suit::SuitType suit);

/// \brief The `k_root` violations of `layout.root` at rest (side +1; on a suit with a large carrier
///   also its mirror, recorded on side -1), each with `weapon` `k_none` and pitch 0, against the
///   drawn body `suitBody(suit)` (`r = k_utility_arm_segment_radius`): obstacle 0 when
///   `bodyPartOutsideMm(k_yoke, root)` is outside `[0, r]` (the base ball does not rest on the
///   yoke); 1 when `k_head` or `k_jaw` is nearer than `r + k_arm_head_margin_mm` (`outside <`
///   it); 2 when `k_neck` is nearer than `r`. Sorted. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ArmViolation> armRootViolations(ArmLayout const& layout,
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
///   body.eye_up, body.shoulder_up, s)` with the rest aim `A = {view, (0, 0, eye_height) + view *
///   k_arm_layout_target_mm}` (`view = (0, cos p, sin p)`, `eye_height` the row's; the eye on the
///   capsule axis, not moved by the look), `o = sidearm` for `k_side_arm` and `hand` otherwise,
///   and `s` the mount's entry of `derivedSteepStandoffs(body, body.eye_up, firing,
///   describe(suit).capacity)` (`firing` the row's with `hand` and `sidearm` in place); the box
///   `detail::weaponPoseAt(F, A, w)`; its parts `weaponPartPoses(box, w, spin, 0, 0, c)` at spin 0
///   and at half a barrel step (`pi / n`, `n` the number of spinning parts; only 0 when there are
///   none), the trigger box excepted when engaged, sampled as in `armFiringViolations`. One
///   violation per `(c, w, p)` when a sample lies strictly inside a part of `buildCoreBody(body)`
///   at rest other than the human arm kinds (`bodyPartOutsideMm < 0`).
[[nodiscard]] std::vector<HandMountViolation> handMountViolations(suit::SuitType suit,
                                                                  BodyProportions const& body,
                                                                  FrameOffsetMm hand,
                                                                  FrameOffsetMm sidearm);

}  // namespace unbound
