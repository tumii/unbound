#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/view_cover.hpp"
#include "tools/arm_layout/hold_yields.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/state/agent.hpp"

// The hold search: measures a suit's hold curve for one hold class against the hold rules (the
// holder on the grip within comfortable reach and its joint limits, no clip of gun or holder with
// the look-posed core body, the first-person view cover and the gun's visibility, the barrel
// along the view, on a side arm the right wrist's bend and the left hand's support reach) and
// refines it locally from its seed, one key at a time, within a hard time
// budget. A tool library: nothing in the game links it; its rows are pasted into
// `k_hold_curves` (unbound/modelling/suit/hold_table.hpp).
namespace unbound::tools {

/// \brief How far out on the view ray the aim-error target lies (30 m, a typical engagement
///   distance).
inline constexpr MilliMeterF64 k_hold_aim_target_mm = 30'000.0 * mm;

/// \brief The view-cover ceiling (developer decision): at most 30 % of the first-person rays.
/// \todo ISSUE 26-11-11-05 Steep-down hand-held holds: forearm on the crosshair, off hand lets go
inline constexpr double k_hold_cover_max = 0.30;

/// \brief The largest cover of a `k_large` gun at a level look: the centre of the screen stays
///   free when aiming straight ahead.
inline constexpr double k_hold_large_level_cover_max = 0.15;

/// \brief The visibility floor (developer decision): the gun is the first hit of at least 0.8 % of
///   the rays.
inline constexpr double k_hold_gun_min = 0.008;

/// \brief The visibility floor of a side arm (developer decision): the gun is the first hit of at
///   least 0.3 % of the rays. A side arm held centred at arm's length is small in first person.
inline constexpr double k_hold_side_arm_gun_min = 0.003;

/// \brief The aim-error ceiling (degrees), every class, every pitch. Developer decision.
inline constexpr double k_hold_aim_error_max_deg = 2.0;

/// \brief The largest spread (mm) of the small and medium grips of one suit at one key.
inline constexpr double k_hold_small_medium_spread_mm = 60.0;

/// \brief The search's time budget per suit and class (seconds of one core).
inline constexpr double k_hold_budget_s = 30.0;

/// \brief The side-arm wrist bound at view pitch 0 and above (degrees): ulnar deviation and
///   |flexion| at most this (`holdWristMaxDeg`). Developer decision.
inline constexpr double k_hold_wrist_level_max_deg = 30.0;

/// \brief The side-arm wrist bound at view pitch -30 and below (degrees). Developer decision.
inline constexpr double k_hold_wrist_down_max_deg = 45.0;

/// \brief The largest radial deviation of a side-arm wrist (degrees), at every pitch the wrist
///   rule applies at. Engineering.
inline constexpr double k_hold_wrist_radial_max_deg = 10.0;

/// \brief The wrist rule applies at view pitches with |pitch| at most this (degrees).
inline constexpr double k_hold_wrist_band_deg = 60.0;

/// \brief The support rule applies at view pitches with |pitch| at most this (degrees).
inline constexpr double k_hold_support_band_deg = 30.0;

/// \brief The least left support margin there (mm): `k_steady_release_band`, from which the
///   support's reach weight is 1 (`hold_search.cpp` static_asserts the two equal).
inline constexpr double k_hold_support_margin_min_mm = 50.0;

/// \brief The side-arm elbow rule's minimum: on a side-arm sample with |pitch| <= 60 degrees the
///   right elbow lies at least this far (mm) outward of the shoulder-wrist line. Engineering.
inline constexpr double k_hold_elbow_out_min_mm = 20.0;

/// \brief The least `grip.right` of a side-arm key the search accepts: the gun never left of the
///   body axis. Developer decision.
inline constexpr MilliMeterI32 k_hold_side_arm_grip_right_min = 0 * mm;

/// \brief The side-arm wrist bound at view pitch `pitch_deg` (degrees), for ulnar deviation and
///   |flexion|: `k_hold_wrist_level_max_deg` at `pitch_deg >= 0`, `k_hold_wrist_down_max_deg` at
///   `pitch_deg <= -30`, and `level + (down - level) * (-pitch_deg / 30)` in between (continuous,
///   non-increasing in `pitch_deg` on [-30, 0]). Pure.
[[nodiscard]] constexpr double holdWristMaxDeg(double pitch_deg) {
    if (pitch_deg >= 0.0) return k_hold_wrist_level_max_deg;
    if (pitch_deg <= -30.0) return k_hold_wrist_down_max_deg;
    return k_hold_wrist_level_max_deg +
           ((k_hold_wrist_down_max_deg - k_hold_wrist_level_max_deg) * (-pitch_deg / 30.0));
}

/// \brief Whether the side-arm rows of `suit` are held to the wrist rule: true for `k_light` and
///   `k_medium`, false for `k_heavy` (its rows are not re-searched). Pure.
[[nodiscard]] constexpr bool holdWristRuled(suit::SuitType suit) {
    return suit == suit::SuitType::k_light || suit == suit::SuitType::k_medium;
}

/// \brief Whether `cls` is held by the human right hand (`k_side_arm`, `k_small`, `k_medium`).
[[nodiscard]] constexpr bool handHold(HoldClass cls) {
    return cls == HoldClass::k_side_arm || cls == HoldClass::k_small || cls == HoldClass::k_medium;
}

/// \brief The visibility floor of `cls`: `k_hold_side_arm_gun_min` for `k_side_arm`, else
///   `k_hold_gun_min`. Every gun-share rule of this header compares with it. Pure.
[[nodiscard]] constexpr double holdGunMin(HoldClass cls) {
    return cls == HoldClass::k_side_arm ? k_hold_side_arm_gun_min : k_hold_gun_min;
}

/// \brief The strict cover band of `cls`: the pitches (degrees) at which the cover must stay at or
///   below `k_hold_cover_max` without a residual: [-30, 30] for a hand-held class, [-10, 10] for
///   `k_large` and `k_arm`.
[[nodiscard]] constexpr bool holdCoverStrict(HoldClass cls, double pitch_deg) {
    double const half = handHold(cls) ? 30.0 : 10.0;
    return pitch_deg >= -half && pitch_deg <= half;
}

/// \brief The cover limit of `cls` at `pitch_deg`: `k_hold_large_level_cover_max` for `k_large` at
///   pitch 0, else `k_hold_cover_max`. Applies inside `holdCoverStrict`. Pure.
[[nodiscard]] constexpr double holdCoverLimit(HoldClass cls, double pitch_deg) {
    return cls == HoldClass::k_large && pitch_deg == 0.0 ? k_hold_large_level_cover_max
                                                         : k_hold_cover_max;
}

/// \brief The visible band of `cls`: the pitches (degrees) at which the gun share must reach
///   `holdGunMin(cls)`, strictly inside `holdCoverStrict`'s band, else as a listed residual:
///   [-89, 30] for a hand-held class, [-10, 10] for `k_large` and `k_arm`.
[[nodiscard]] constexpr bool holdGunBand(HoldClass cls, double pitch_deg) {
    if (handHold(cls)) return pitch_deg <= 30.0;
    return pitch_deg >= -10.0 && pitch_deg <= 10.0;
}

/// \brief The guns the hold rules cover for `cls` on `suit`, ascending `WeaponType`: for a
///   hand-held class every weapon whose category is `k_side_arm`, `k_small` or `k_medium` with
///   `carrierTakes(holdClassCarrier(cls), category)`; `k_large` (only on a suit with a large
///   carrier, else empty) every `k_large` and `k_medium` weapon (the large carrier's guns); `k_arm`
///   the railgun and the grapple. Empty for a class the suit has no carrier of. Pure.
[[nodiscard]] std::vector<weapon::WeaponType> holdGunSet(suit::SuitType suit, HoldClass cls);

/// \brief One hold sample's state: `suit` holding `weapon` on `cls`'s carrier, at the origin with
///   view yaw 90 degrees and view pitch `pitch_deg` (animation's `armLayoutState`), settled; `aim`
///   the model aim (`armLayoutAim`), `motion` the look-posed body (`armLayoutMotion`).
struct HoldCase {
    PlayerState state;
    WeaponAim aim;
    BodyMotion motion;
    HoldClass cls = HoldClass::k_small;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    double pitch_deg = 0.0;
};

/// \brief The case of `weapon` on `cls` at `pitch_deg`: the loadout `placedOn(suit, weapon,
///   carrier)` for a hand-held class and `k_large` (current that slot), the gun alone in the arm
///   slot for `k_arm` (current `k_arm`, `arm.item` `k_weapon`, or `k_grapple` for the grapple).
///   Pure.
/// \pre `suit` has a carrier of `cls`; `weapon` in `holdGunSet(suit, cls)`; `pitch_deg` in [-89,
///   89].
[[nodiscard]] HoldCase holdCase(suit::SuitType suit, HoldClass cls, weapon::WeaponType weapon,
                                double pitch_deg);

/// \brief A right wrist's bend, in degrees: the forearm direction `d = unit(wrist - elbow)` in
///   the hand frame `f = hand_forward` (the held gun's barrel), `u = hand_up` (the gun's right),
///   `n = cross(u, f)` (the gun's up, the thumb side). `deviation_deg = atan2(d·n, d·f)`: positive
///   is ulnar (the forearm rising toward the wrist), negative radial. `flexion_deg = atan2(d·u,
///   d·f)`: positive is flexion (toward the palm), negative extension (the elbow out to the gun's
///   right). Both 0 when the forearm runs along the barrel.
struct WristAngles {
    double deviation_deg = 0.0;
    double flexion_deg = 0.0;
};

/// \brief The wrist angles of the right arm `arm` (`WristAngles`). Pure.
/// \pre `arm.wrist != arm.elbow`; `arm.hand_forward` and `arm.hand_up` unit and orthogonal.
[[nodiscard]] WristAngles wristAngles(HumanArmPose const& arm);

/// \brief What one hold sample measures, the candidate `curve` in place of the table's row.
///   `aim_error_deg`: the angle between the barrel and the direction from the muzzle anchor to the
///   point `k_hold_aim_target_mm` out on the view ray from the eye. `cover`: `viewCoverOf` of the
///   held set at zero `BodyMotion`, as `viewCover` builds it. `reach_margin_mm`: for a hand-held
///   class `k_hold_reach_fraction * (upper_arm_length + forearm_length)` minus the distance from
///   the right shoulder to the grip's wrist target, the smaller over the zero and the look-posed
///   motion; for `k_large` and `k_arm` the weapon arm's comfortable reach (`(1 -
///   k_rail_arm_soft_reach_band) * 2 l`) minus the distance from its root to the claw anchor on the
///   grip (look-posed). `limits_ok` (look-posed; always true for the robot arms, whose hinge has
///   no table): the right arm inside the joint-limit table, or inside the anatomy
///   (`withinAnatomy`) with no axis sample of its upper arm (beyond its shoulder ball) or forearm
///   within its core radius of a core trunk part; with `exact` the held-arm model's own rule
///   instead
///   (`heldArmPoseViolations` has no right-arm `k_limits` entry, the greenlight included).
///   `clip`: the number of the gun's part samples strictly inside the look-posed core body
///   (human arms excepted; the trigger box excepted, it sits in the fist), for a hand-held class
///   plus the right upper arm's and forearm's axis samples within their core radius of a gun part
///   (with `exact` instead one per right-arm `k_limb` or `k_arm_gun` entry of
///   `heldArmPoseViolations`), and for the robot arms plus the `armFiringViolationsAt` entries
///   of kinds `k_hint_chord`, `k_arm_body`, `k_arm_head`, `k_arm_gun`, `k_gun_body`,
///   `k_gun_head` and `k_view`; `gun_clip` the gun's own samples of that count, `holder_clip` the
///   rest, so `clip == gun_clip + holder_clip` always. `barrel_up`: `|barrel.up|`. `wrist`,
///   `support_margin_mm` and `elbow_lateral_mm`: below.
struct HoldMeasure {
    double aim_error_deg = 0.0;
    ViewCover cover;
    double reach_margin_mm = 0.0;
    bool limits_ok = true;
    std::size_t clip = 0;
    std::size_t gun_clip = 0;
    std::size_t holder_clip = 0;
    double barrel_up = 0.0;
    /// For a `k_side_arm` sample of a `holdWristRuled` suit: `wristAngles` of the look-posed right
    /// arm (the arms `limits_ok` is measured on); empty otherwise.
    std::optional<WristAngles> wrist;
    /// For a `k_side_arm` sample: the smaller `supportMargin(suit, grip box, weapon, left
    /// shoulder)` (mm) over the zero and the look-posed motion, the grip box the held box with
    /// `weaponGripHalfExtents`; empty otherwise.
    std::optional<double> support_margin_mm;
    /// For a `k_side_arm` sample (every suit): the look-posed right elbow's offset (mm) from the
    /// shoulder-wrist line along the hold frame's right, positive outward (toward the body's
    /// right): with `S` the shoulder, `u = unit(wrist - S)`, `e = elbow - S`, `dot(e - u * dot(e,
    /// u), right)`; empty for every other class.
    std::optional<double> elbow_lateral_mm;
};

/// \brief The measure of `c` held by `curve` (the held-arm model's exact holder rule with
///   `exact`, the search's faster one without), `wrist` engaged for a `k_side_arm` sample of a
///   `holdWristRuled` suit, `support_margin_mm` and `elbow_lateral_mm` for every `k_side_arm`
///   sample (`HoldMeasure`).
///   Pure, deterministic.
/// \pre `table.suit == c.state.spawn.suit_type`, well formed; `c` from `holdCase`.
[[nodiscard]] HoldMeasure measureHold(JointLimitTable const& table, HoldCase const& c,
                                      HoldCurve const& curve, bool exact = false);

/// \brief How far the wrist of `m` leaves its bound (degrees; 0 inside): 0 unless
///   `cls == HoldClass::k_side_arm`, `|pitch_deg| <= k_hold_wrist_band_deg` and `m.wrist` is
///   engaged; otherwise `max(0, |flexion| - B) + max(0, deviation - B) + max(0,
///   -k_hold_wrist_radial_max_deg - deviation)` with `B = holdWristMaxDeg(pitch_deg)`. Pure.
[[nodiscard]] double holdWristExcessDeg(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief How far the support margin of `m` falls short (mm; 0 when met): 0 unless
///   `cls == HoldClass::k_side_arm`, `|pitch_deg| <= k_hold_support_band_deg` and
///   `m.support_margin_mm` is engaged; otherwise `max(0, k_hold_support_margin_min_mm -
///   *m.support_margin_mm)`. Pure.
[[nodiscard]] double holdSupportDeficitMm(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief How far (mm) the elbow of `m` falls short of the outward minimum: 0 unless `cls ==
///   HoldClass::k_side_arm`, `|pitch_deg| <= k_hold_wrist_band_deg` (60) and
///   `m.elbow_lateral_mm` is engaged; otherwise `max(0, k_hold_elbow_out_min_mm -
///   *m.elbow_lateral_mm)`. Pure.
[[nodiscard]] double holdElbowDeficitMm(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief Whether `m` of a sample of `cls` at `pitch_deg` breaks a hard rule: the reach margin
///   below 0, the joint limits, a clip, `|barrel.up| > sin 89 degrees`, the cover above
///   `holdCoverLimit` inside `holdCoverStrict`, the gun share below `holdGunMin(cls)` inside
///   `holdCoverStrict` and `holdGunBand`, the aim error above `k_hold_aim_error_max_deg` (at
///   every pitch), `holdWristExcessDeg(cls, pitch_deg, m) > 0`, `holdSupportDeficitMm(cls,
///   pitch_deg, m) > 0`, or `holdElbowDeficitMm(cls, pitch_deg, m) > 0`. Pure.
[[nodiscard]] bool holdHardFailure(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief How far `m` breaks the hard rules of `holdHardFailure` (0 when it keeps them): the clip
///   count, plus the reach deficit in mm, plus 10 for a joint-limit break, plus 10000 times the
///   barrel's excess over `sin 89 degrees`, plus 1000 times the cover's excess over
///   `holdCoverLimit` and the gun share's shortfall below `holdGunMin(cls)` where those are hard,
///   plus the aim error's excess over `k_hold_aim_error_max_deg` (degrees) at every pitch, plus
///   `holdSupportDeficitMm` (mm), plus `holdElbowDeficitMm` (mm). The wrist excess is not part of
///   the depth: the search ranks it in a tier of its own (`searchHold`). The search's tie-breaker
///   among equal failure counts. Pure.
[[nodiscard]] double holdFailureDepth(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief The rules `m` breaks that a robot-arm class may break, in `HoldYieldKind` order, each
///   at most once; empty for a hand-held class (`handHold(cls)`).
/// \detail For `k_large` and `k_arm`: `k_reach` when `m.reach_margin_mm < 0`; `k_arm_clip` when
///   `m.holder_clip > 0`; `k_gun_clip` when `m.gun_clip > 0`; `k_gun_share` when
///   `holdCoverStrict(cls, pitch_deg)`, `holdGunBand(cls, pitch_deg)` and `m.cover.gun <
///   holdGunMin(cls)`. Aim error, joint limits, `barrel_up` and the strict cover limit are never
///   in the result. Pure.
[[nodiscard]] std::vector<HoldYieldKind> holdYieldKinds(HoldClass cls, double pitch_deg,
                                                        HoldMeasure const& m);

/// \brief The value a yield of `kind` is listed at: `k_reach`: `m.reach_margin_mm` rounded to
///   tenths of a mm; `k_arm_clip`: `m.holder_clip`; `k_gun_clip`: `m.gun_clip`; `k_gun_share`:
///   `m.cover.gun` rounded to thousandths. Rounding half away from zero, keeping the sign: a
///   negative value that rounds to zero lists as -0.0. Pure.
[[nodiscard]] double holdYieldValue(HoldYieldKind kind, HoldMeasure const& m);

/// \brief Whether `m` breaks a hard rule that does not yield: for a hand-held class
///   `holdHardFailure(cls, pitch_deg, m)`; for `k_large` and `k_arm` the joint limits,
///   `|barrel.up| > sin 89 degrees`, the cover above `holdCoverLimit` inside `holdCoverStrict`,
///   or the aim error above `k_hold_aim_error_max_deg`. So for every sample `holdHardFailure`
///   holds exactly when `holdUnyieldingFailure` holds or `holdYieldKinds` is not empty. Pure.
[[nodiscard]] bool holdUnyieldingFailure(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief Whether `m` is an acceptable residual outside the strict bands: the cover above
///   `k_hold_cover_max` outside `holdCoverStrict`, or the gun share below `holdGunMin(cls)` inside
///   `holdGunBand` but outside `holdCoverStrict`. Pure.
[[nodiscard]] bool holdResidual(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief The pitches every hold rule is checked at: -89, -85, -80, ..., 85, 89 (37 values).
[[nodiscard]] std::span<double const> holdCheckPitches();

/// \brief The guns of `guns` the search evaluates: for each of the envelope's three axes (right,
///   forward, up; `weaponBoxHalfExtents`, the launcher's own envelope for the grapple) the gun with
///   the smallest and the one with the largest half extent (the first in `guns` on ties), without
///   repeats, ascending `WeaponType`. Pure.
[[nodiscard]] std::vector<weapon::WeaponType> holdRepresentatives(
    std::vector<weapon::WeaponType> const& guns);

/// \brief One reported sample.
struct HoldSampleReport {
    weapon::WeaponType weapon;
    double pitch_deg;
    HoldMeasure measure;
};

/// \brief The exact measures (`measureHold` with `exact`) of `curve` for every gun of
///   `holdGunSet(suit, cls)` at every pitch of `holdCheckPitches()`, gun-major, pitch ascending.
///   Deterministic (evaluated in parallel threads; the order does not depend on their count).
/// \pre `table.suit == suit`; `suit` has a carrier of `cls`.
[[nodiscard]] std::vector<HoldSampleReport> holdReport(JointLimitTable const& table,
                                                       suit::SuitType suit, HoldClass cls,
                                                       HoldCurve const& curve);

/// \brief The refined curve and what it reached: the curve, the unyielding failures
///   (`holdUnyieldingFailure`) and the yield entries (`holdYieldKinds`) of its report, and the
///   seconds used (the refinement and the final report together).
struct HoldSearchResult {
    HoldCurve curve;
    std::size_t hard_failures = 0;
    std::size_t yields = 0;
    double seconds = 0.0;
};

/// \brief The local refinement of `seed` for `suit` and `cls`, one key at a time from the first,
///   within `budget_s` seconds (a share per key).
/// \detail Per key its grip (right, forward, up), its barrel (yaw and pitch of the direction, in
///   degrees, about the hold frame's up and right) and its elbow hint (right, forward, up) form
///   the state; the objective, lexicographic, is (the unyielding failures, then the yield
///   entries, then the summed `holdWristExcessDeg`, then the summed `holdFailureDepth` of the
///   hard-failing samples, then the cover residual (the sum of the cover above
///   `k_hold_cover_max` and of the gun share below `holdGunMin(cls)` over the residual samples),
///   then the L1 distance of the grip and the elbow hint from the seed in mm, then the summed aim
///   error in degrees: the search never trades the barrel rule for a yielding one, moves a key
///   only to remove a failure, a yield, a wrist excess or a residual, and otherwise only turns its
///   barrel; the unyielding failures, the yield entries and the depth are evaluated on each
///   measure with `wrist` reset, so the wrist counts only in its own tier)
///   over the samples the key moves (every check pitch strictly between its neighbouring keys and
///   the key's own) of the class's representative guns (`holdRepresentatives(holdGunSet(suit,
///   cls))`), evaluated on one thread; for `k_small` and `k_medium` a grip more than
///   `k_hold_small_medium_spread_mm` from the other class's key of `curves` counts as an
///   unyielding failure, and a `k_side_arm` key with `grip.right <
///   k_hold_side_arm_grip_right_min` counts 1000 unyielding failures. Coordinate descent: each
///   parameter in turn by -s, +s, the best strictly better move applied, with steps 80, 40, 20, 10,
///   5, 2, 1 mm and 8, 4, 2, 1, 0.5, 0.25, 0.25 degrees, each step until no move improves; no
///   restarts, no random sampling. A key that runs out of its share keeps the best found; the share
///   is checked before each candidate evaluation, so a key overruns it by at most one candidate
///   evaluation (its seed's evaluation always runs). Deterministic up to the budget's cut. Prints
///   its progress to stderr. Only the refinement is bounded by `budget_s`: after it,
///   `hard_failures` counts the unyielding failures and `yields` the yield entries of `holdReport`
///   of the result (every gun, exact rule), which runs outside the budget. No budget promises
///   `hard_failures == 0`; the result is the best found.
/// \pre `table.suit == suit`; `suit` has a carrier of `cls`; `budget_s > 0`.
[[nodiscard]] HoldSearchResult searchHold(JointLimitTable const& table, suit::SuitType suit,
                                          HoldClass cls, HoldCurve const& seed,
                                          SuitHoldCurves const& curves, double budget_s);

}  // namespace unbound::tools
