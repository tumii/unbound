#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/carrier_layout.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// The deterministic search for a suit's weapon-arm layout (the utility arm's root on the yoke, the
// shortest weapon-arm segment length, the arm-gun firing offset, the fire hint, the hang, the idle
// tilt and the ready via) and its hand-held mounts, against the look-posed layout model of
// animation/arm_layout.hpp, and for its carrier pairs and hand-over key, against the carrier-pair
// model of animation/carrier_layout.hpp. A tool library: nothing in the game links it; its output
// is pasted
// into `k_suit_geometry_inputs`, the suits in the order light, medium, heavy, each after a rebuild
// (the growth bound reads the previous suit's pasted row). It prints its progress (per `l`, per
// start, per stage) to stderr.
namespace unbound::tools {

/// \brief The fixed anchors of the search: the right-shoulder offsets, indexed by `SuitType`: light
///   (250, 400, 100), medium (300, 450, 110), heavy (350, 500, 120). The firing window and
///   `firingScore` are taken around them, never around the table the search writes, so the search
///   has a fixed point.
inline constexpr std::array<FrameOffsetMm, 3> k_right_shoulder_anchors{{
    {.right = 250 * mm, .forward = 400 * mm, .up = 100 * mm},
    {.right = 300 * mm, .forward = 450 * mm, .up = 110 * mm},
    {.right = 350 * mm, .forward = 500 * mm, .up = 120 * mm},
}};

/// \brief How far (mm) each right-shoulder component may move from its anchor (engineering).
inline constexpr I64 k_firing_window_mm = 400;

/// \brief How many valid hangs the ready stage tries per `l` before the search moves on
///   (engineering).
inline constexpr std::size_t k_hang_ready_tries = 4;

/// \brief The `right` (mm) at which `armRootStart` first seeks the root of a suit with a large
///   carrier, before trying the neighbouring multiples of 5 (engineering start).
inline constexpr I32 k_heavy_root_right_start_mm = 200;

/// \brief The grid step (degrees) of the extra hint starts of the firing descent: polar 0, 30,
///   ..., 180 crossed with azimuth -180, -150, ..., 150 (84 starts).
inline constexpr I32 k_hint_start_grid_deg = 30;

/// \brief The segment lengths (mm) the search tries, in order: 150, 160, ..., 450.
inline constexpr I32 k_segment_length_min_mm = 150;
inline constexpr I32 k_segment_length_max_mm = 450;
inline constexpr I32 k_segment_length_step_mm = 10;

/// \brief `k_right_shoulder_anchors[type]`. \pre `type` valid.
[[nodiscard]] constexpr FrameOffsetMm rightShoulderAnchor(suit::SuitType type) {
    return k_right_shoulder_anchors[static_cast<std::size_t>(type)];
}

/// \brief Whether `root` is an admissible start root of `type`, ignoring the flame check: it keeps
///   `armRootRelationsHold(row's body_proportions, describe(type).capacity, root)`,
///   `armRootViolations` of a layout with that root is empty, and at every pitch `p` of
///   `k_arm_layout_pitches` the root carried by the chest of `T = armLayoutTorso(type, p)`
///   (`restPointOn(type, T, k_chest, root)`, and on a suit with a large carrier also its mirror)
///   lies at least `k_utility_arm_segment_radius + k_arm_head_margin_mm` outside the drawn
///   `k_head` and `k_jaw` placed on `T` (`posedBodyPartOutsideMm` of
///   `bodyPartPosesOn(armLayoutState(type, p), T)`) and at least `L.head_reach +
///   k_utility_arm_segment_radius + k_arm_head_margin_mm` from the head centre carried by the head
///   of `T` (`restPointOn(type, T, k_head, L.head_center)`, `L = bodyLandmarks(row's
///   body_proportions)`): the root keeps the hang's head margin and the idle arm's head clause at
///   every look. Pure.
/// \pre `type` valid.
[[nodiscard]] bool armRootStartAdmissible(suit::SuitType type, FrameOffsetMm root);

/// \brief The root the firing descent starts from and `firingScore` measures from, body frame:
///   among the roots with every component a multiple of 5 mm that are `armRootStartAdmissible`
///   (the constexpr root rules, the at-rest root clauses and the head margin at every look, not
///   the flame check), at `right` 0 on
///   a suit without a large carrier, and on one with a large carrier at the first `right` of
///   `k_heavy_root_right_start_mm`, then that minus 5, plus 5, minus 10, plus 10, ... (every
///   positive multiple of 5 up to `describe(type).radius`) that has one: the one with the largest
///   `up`, then the largest `forward`. The candidates at one `right` are `up` from the largest the
///   constexpr root rules allow (`Y_top + r`, rounded down to a multiple of 5) down to
///   `shoulder_up`, and `forward` from the largest they allow (`-(neck_radius + inflation / 2) -
///   r`, rounded down to a multiple of 5) down to 400 mm behind that (an engineering bound of the
///   start grid; the drawn yoke's back face lies well within it on every row, so an admissible
///   root, which lies within `r` of the yoke, is never cut off). Deterministic; the result
///   depends only on the row's body.
/// \pre `type` valid; an admissible root exists (else the search's stop condition; the result is
///   then the first candidate tried at the start `right`: `forward` and `up` the largest the
///   constexpr root rules allow, rounded down to multiples of 5 mm).
[[nodiscard]] FrameOffsetMm armRootStart(suit::SuitType type);

/// \brief The firing score of `layout` for suit `type`, integer mm: `2 * |right_shoulder -
///   anchor|_1 + |root - armRootStart(type)|_1` (`anchor = rightShoulderAnchor(type)`, L1 norms
///   over right, forward, up). Pure.
/// \pre `type` valid.
[[nodiscard]] I64 firingScore(suit::SuitType type, ArmLayout const& layout);

/// \brief The hang score of `layout` for suit `type` ("low and compact"), integer mm: the sum over
///   every gun `w` of `armGunSet(type, +1)` and `armGunSet(type, -1)` of `max(0, top -
///   L.backpack_top) + 2 * max(0, top - describe(type).height) + max(0, L.backpack_bottom - bottom)
///   + (L.backpack_rear - rearmost)`, `top`, `bottom` the highest and lowest `up` and `rearmost`
///   the smallest `forward` over the corners of `armLayoutHang(layout, type, w, side).gun` (at
///   rest), `L = bodyLandmarks(row's body_proportions)`; the sum is taken in double mm and rounded
///   to the nearest integer. Pure.
/// \pre `type` valid; `layout.segment_length > 0`.
[[nodiscard]] I64 hangScore(suit::SuitType type, ArmLayout const& layout);

/// \brief The ready score of `layout` for suit `type`, integer mm: the sum over every side, every
///   gun `w` of `armGunSet(type, side)` and every pitch `p` of `k_arm_ready_pitches` of the gun
///   centre's and the effector's path lengths along the ready path, each the sum of its 100 steps
///   between `armLayoutReady(layout, type, w, side, p, k/100)` for `k = 0..100` (the gun's
///   `center`, the effector `joint[2]`), each path rounded to whole mm (`std::llround`) before
///   summing. Shorter paths score lower. Pure.
/// \pre `type` valid; `layout.segment_length > 0`.
[[nodiscard]] I64 readyScore(suit::SuitType type, ArmLayout const& layout);

/// \brief A searched layout with its five firing offsets (indexed by `FiringMount`; `k_throw` is
///   `{}`, as in the input rows), whether every stage passed (`found`), the recounts of the
///   predicates on `layout` (`firing_asserted` the entries with `armViolationAsserted`,
///   `ready_asserted` those with `armReadyViolationAsserted`, `*_total` every entry) and its
///   scores.
struct ArmSearchResult {
    ArmLayout layout;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    bool found;
    std::size_t firing_asserted;
    std::size_t firing_total;
    std::size_t hang_violations;
    std::size_t idle_violations;
    std::size_t ready_asserted;
    std::size_t ready_total;
    std::size_t hand_violations;
    I64 score_f;
    I64 score_h;
    I64 score_r;
};

/// \brief A searched ready via with its remaining asserted violation count and score.
struct ArmReadySearchResult {
    ArmReadyPath ready;
    std::size_t violations;
    I64 score_r;
};

/// \brief The ready descent for `type` on `base` (its hang, drawn pose, root and firing offsets
///   fixed; only `ready` varies). Deterministic: two calls give equal results.
/// \pre `type` valid; `base.segment_length > 0`.
/// \detail The state `x = (via_level.right, .forward, .up, via_pitch.right, .forward, .up)`
///   together with the via hints (`via_hint` polar and azimuth, and on a suit with a large carrier
///   `large_via_hint` polar and azimuth) descends on the objective `(the number of entries of
///   armReadyViolations(layout, type) with armReadyViolationAsserted, readyScore(type,
///   layout))`,
///   lexicographic. Moves, in this order: each component of `x` in turn by -10, +10, -20, +20,
///   -40, +40, -80, +80 mm, then each hint angle in turn by -5, +5, -15, +15 degrees. A move is
///   admissible iff the result keeps `ArmReadyPath`'s ranges (`via_level.up` in [0,
///   `k_arm_ready_via_height_limit_mm`], every other via component within
///   `k_arm_ready_via_limit_mm`, every hint polar in [0, 180] and azimuth in [-180, 180]). Every
///   admissible move is evaluated (in parallel threads; its count through
///   `armReadyViolationCount`, which stops once it exceeds the current state's count, so such a
///   move is never applied), the best (earliest on ties) is applied only when strictly better
///   than the current state, until none improves. The result does not depend on the thread count.
///   Eight starts, every one with `via_pitch = (0, 0, 0)` and every via component rounded to the
///   nearest multiple of 10 mm (half away from zero), with `H = describe(type).height`, `m` the
///   midpoint of the hang effector `E0` and the drawn claw anchor `T1` of the first gun of
///   `armGunSet(type, +1)` at pitch 0 (body frame), `f = base.right_shoulder` and `R = base.root`:
///   (s1) `(m.right, m.forward, H)`, (s2) `(f.right, R.forward, H + 100)`, (s3) `(R.right,
///   R.forward, H + 200)`, (s4) `(f.right, 0, H)`, each first with both via hints `base.fire_hint`
///   (s1 to s4), then with both `(90, 90)` (horizontal, toward the arm's own side; s5 to s8). The
///   best final by (count, score, start order) is kept. On the heavy the one via serves both sides
///   (side -1 mirrored), so both sides' violations count. Result: `ready` that via, `violations`
///   its asserted count, `score_r == readyScore(type, base with ready)`. It prints its progress
///   (per start, per applied move) to stderr.
[[nodiscard]] ArmReadySearchResult searchArmReady(suit::SuitType type, ArmLayout const& base);

/// \brief The stages of the search at the segment length `l` for `type`. Deterministic: two calls
///   give equal results.
/// \pre `type` valid; `l` a multiple of 10 mm in [150, 450]. Uses the shipped rows of the suits
///   before `type` (light before medium before heavy) as the growth bound.
/// \detail The base layout is `suitArmLayout(type)` with `segment_length = l`, `root =
///   armRootStart(type)` and `right_shoulder` the anchor. The stages, each run only when the one
///   before passed:
///   1. Root and firing descent. State `(root.forward, root.up, [with a large carrier:
///      root.right], right_shoulder.right, .forward, .up, fire_hint.polar, .azimuth)`, objective
///      `(the number of armFiringViolations entries with armViolationAsserted, firingScore)`,
///      lexicographic. Moves in this order: each root component by -5, +5, -10, +10, -20, +20 mm;
///      each right-shoulder component (right, forward, up) by -5, +5, -10, +10, -20, +20, -40, +40
///      mm; the hint's polar, then azimuth, by -5, +5, -15, +15 degrees. A move is admissible iff
///      the root is admissible (`armRootStartAdmissible` and `armSocketFlameHits(type, root) ==
///      0`), the right shoulder keeps `up > 0`, `forward > 0`, `|right| < describe(type).radius`,
///      each component within `k_firing_window_mm` of its anchor and each component's magnitude at
///      least that of the previous suit's row (`firingOffset(previous, k_right_shoulder)`; none on
///      the light), and the hint keeps polar in [0, 180] and azimuth in [-180, 180]. Every
///      admissible move is evaluated (in parallel threads), the best (earliest on ties) is applied
///      only when strictly better, until none improves. 88 starts, each with the root
///      `armRootStart(type)` and the anchor offset (each component's magnitude raised to the
///      previous suit's where it is below it), with the hints (45, 90), (0, 0), (90, 90), (45, 0)
///      and then the 84 of the `k_hint_start_grid_deg` grid (polar ascending, then azimuth
///      ascending); the best
///      final by (count, score, start order) is kept. The stage passes when its count is 0.
///   2. Hang. Every `(a1, a2)` in {0, 5, ..., 180}^2 whose arm alone is clear (no `k_arm_body`,
///      `k_arm_head`, `k_arm_orb`, `k_arm_stow`, `k_silhouette` or arm `k_view` (obstacle 0) among
///      `armHangViolations` with `rear_drop` 0, on either side), crossed with every `rear_drop` in
///      {-200, -190, ..., 1000}, ordered by `hangScore` then `(a1, a2, rear_drop)`; up to 200000
///      of them are scanned in that order, and the first `k_hang_ready_tries` with no
///      `armHangViolations` are kept. The stage passes when one is kept.
///   3. Idle tilt, per kept hang in order: the smallest multiple of 5 in [0, 90] with no
///      `idleTiltViolations` (it depends on the hang only
///      through the large arm's hanging guns). A hang without one is dropped. The stage passes when
///      a hang keeps a tilt.
///   4. Ready, per remaining hang in order: `searchArmReady(type, layout with that hang and
///      tilt)`. The first whose count is 0 wins; with none, the one with the fewest (earliest on
///      ties).
///   Then the hand mounts: a greedy descent on `firing[k_hand]`, then on `firing[k_sidearm]`,
///   moves -5, +5, -10, +10, -20, +20, -40, +40 per component (right, forward, up), objective
///   (`handMountViolations` size on the row's body, L1 distance from the row), admissible iff
///   `hand.right > 0`, `hand.up < 0`, `hand.forward > 0`, `|hand.right| < radius`, `sidearm.right >
///   0`, `sidearm.up < 0`, `sidearm.forward > hand.forward`, `|sidearm.right| < radius` and each
///   component's magnitude at least the previous suit's row; the row is kept when it has no
///   violation.
///   Result: `layout` the state the stages reached (an unrun stage leaves its fields as the base
///   layout has them), `firing` the row's with the searched hand, right shoulder and sidearm, the
///   left shoulder the mirror of the right on a suit with a large carrier and the row's otherwise,
///   `k_throw` `{}`; `found` iff stage 1 ended at 0, stage 2 kept a hang, stage 3 a tilt and stage
///   4 reached 0; the counts the recounts of `armFiringViolations`, `armHangViolations`,
///   `idleTiltViolations`, `armReadyViolations` and `handMountViolations` on the result;
///   `score_f = firingScore`, `score_h = hangScore`, `score_r = readyScore` of `layout`.
[[nodiscard]] ArmSearchResult searchArmLayoutAt(suit::SuitType type, MilliMeterI32 l);

/// \brief `searchArmLayoutAt(type, l)` for the first `l` in 150, 160, ..., 450 whose result is
///   `found`; with none, the evaluated result with the fewest asserted violations in total
///   (`firing_asserted + hang_violations + idle_violations + ready_asserted`), ties to the shorter
///   `l`, with `found == false`. Deterministic.
/// \pre as `searchArmLayoutAt`.
[[nodiscard]] ArmSearchResult searchArmLayout(suit::SuitType type);

/// \brief The number of right-arm entries of `heldArmReportFor(table, type, k_full, hand,
///   sidearm, {}, {})`: the right hand's violations with the left hand never steadying and the
///   right hand gripping at every pitch (so a grip out of comfortable reach counts). Pure.
/// \pre `type` valid; `table.suit == type`, well formed.
[[nodiscard]] std::size_t rightHandViolations(JointLimitTable const& table, suit::SuitType type,
                                              FrameOffsetMm hand, FrameOffsetMm sidearm);

/// \brief The searched hand-held mounts of a suit: `firing[k_hand]` and `firing[k_sidearm]`, the
///   recounts `mount_violations = handMountViolations(type, row's body_proportions, hand,
///   sidearm).size()` and `held_violations = rightHandViolations(table, type, hand, sidearm)`, and
///   `distance` the L1 distance (whole mm) of both from the row's.
struct HeldMountSearchResult {
    FrameOffsetMm hand;
    FrameOffsetMm sidearm;
    std::size_t mount_violations;
    std::size_t held_violations;
    I64 distance;
};

/// \brief Whether `searchHeldMounts` keeps the growth relation against the previous suit's row.
enum class MountGrowth : U8 { k_kept, k_ignored };

/// \brief The hand-mount descent on `type`'s row against the held-arm model's right hand.
///   Deterministic: two calls give equal results.
/// \pre `type` valid; `table.suit == type`, well formed (the suit's baked joint-limit table).
/// \detail The objective of a pair `(hand, sidearm)` is `(handMountViolations(type, row's
///   body_proportions, hand, sidearm).size() + rightHandViolations(table, type, hand, sidearm),
///   hand.right + sidearm.right, l1(hand, row hand) + l1(sidearm, row sidearm))`, lexicographic:
///   among equal counts the gun nearer the centre line wins. A pair is admissible iff `hand.right >
///   0`, `hand.up < 0`, `hand.forward > 0`, `|hand.right| < radius`, `sidearm.right > 0`,
///   `sidearm.up < 0`, `sidearm.forward > hand.forward`, `|sidearm.right| < radius` (`radius =
///   describe(type).radius`), neither mount further right than the row's (`hand.right <= row
///   hand.right`, `sidearm.right <= row sidearm.right`) and, with `growth == k_kept`, each
///   component's magnitude is at least that of the previous suit's row (light before medium before
///   heavy; none on the light). Start: the row's pair. A pass descends `hand`, then `sidearm`: each
///   in turn, repeatedly, every admissible move of that mount (each of right, forward, up by -5,
///   +5, -10, +10, -20, +20, -40, +40 mm, in that order) is evaluated, and the best (earliest on
///   ties) is applied only when strictly better than the current pair, until none is. Passes repeat
///   until one applies no move. The result's objective is never above the start's. Prints its
///   progress (per applied move) to stderr.
/// \todo ISSUE 26-10-12-04 Mount search ignores the airborne gun clearance and the view ray
[[nodiscard]] HeldMountSearchResult searchHeldMounts(suit::SuitType type,
                                                     JointLimitTable const& table,
                                                     MountGrowth growth = MountGrowth::k_kept);

/// \brief The right hand's grip tops of `type` on its own row mounts, one entry per gun of
///   `heldCases(type, k_full)` (ascending `WeaponType`; one top for every carrier of the gun).
///   Deterministic.
/// \pre `type` valid; `table.suit == type`, well formed.
/// \detail The left hand never steadies here (an empty `steady`). First every gun grips at every
///   pitch (`k_grip_everywhere_deg`): each right-arm entry of `heldArmReportFor(table, type,
///   k_full, row hand, row sidearm, {}, those entries)` lowers its gun's top to the pitch of
///   `k_arm_layout_pitches` just below the entry's pitch (-90 below the lowest). Then, repeatedly,
///   the report is taken with these tops (its cases include the eased band 2.5 degrees above each
///   top, `heldCases`), and every right-arm entry other than a `k_reach` above its gun's top lowers
///   that top to the pitch of `k_arm_layout_pitches` just below the smaller of the top and the
///   entry's pitch; until no top moves. So with the result the right arm has no entry on `k_full`
///   but `k_reach` above its gun's top (the hand easing off or off the grip there). Prints one
///   line per round to stderr.
[[nodiscard]] std::vector<GripPitchEntry> searchGripTops(suit::SuitType type,
                                                         JointLimitTable const& table);

/// \brief The steady intervals of `type` on its own row mounts, one entry per gun a small or
///   medium carrier of `type` holds in `heldCases(type, k_full)` (ascending `WeaponType`).
///   Deterministic.
/// \pre `type` valid; `table.suit == type`, well formed.
/// \detail First every gun steadies everywhere (interval `[-1000, 1000]`): a pitch of
///   `k_arm_layout_pitches` is clean for a gun when no left-arm violation of
///   `heldArmReportFor(table, type, k_full, row hand, row sidearm, those entries)` with the laser
///   not shown has that gun and that pitch. The interval is the run of consecutive clean pitches
///   that contains 0, from its first to its last pitch; `k_no_steady_pitch` when 0 is not clean
///   (a developer decision: a gun without a clean level-aim run is held one-handed at every
///   pitch). Then, repeatedly, the report is taken with these intervals (its cases include the
///   eased band 2.5 degrees inside each interval end, `heldCases`), and each left-arm violation
///   (laser not shown) of a gun at a pitch inside its interval moves the nearer end past it to the
///   next pitch of `k_arm_layout_pitches` (the lower end when equally near); an interval whose ends
///   cross, or that no longer steadies fully at level aim (`steadyPitchWeight(interval, 0) < 1`),
///   becomes `k_no_steady_pitch`; until a report has no such violation. So the left hand has no
///   violation on `k_full` with the result, and every non-empty result has
///   `steadyPitchWeight(interval, 0) == 1`.
///   Prints one line per round to stderr.
[[nodiscard]] std::vector<SteadyPitchEntry> searchSteadyIntervals(suit::SuitType type,
                                                                  JointLimitTable const& table);

/// \brief A searched carrier layout of a suit (`layout`), its remaining violation counts
///   (`key_violations` of `keyViolations(table, layout.key, type)`, `pair_violations` of
///   `carrierPairViolations(table, layout, type)`, which includes the key ones) and its score:
///   the key's `|lead - 50| + |rise|` plus, for each present pair, `(segment_count - 1) *
///   segment_length + 2 * |root - start|_1` (mm; `start` the pair's `carrierSearchStart` root,
///   `|.|_1` over `root_up` and `root_forward`).
struct CarrierSearchResult {
    CarrierLayout layout;
    std::size_t key_violations;
    std::size_t pair_violations;
    I64 score;
};

/// \brief The fixed start of `pair`'s root descent on `type`, independent of the suit's input row
///   (so a rerun after pasting reproduces the paste): `root_up` the largest multiple of 10 mm at or
///   below the stow floor `suitGeometry(type).stow_floor_up` for the small pair and below
///   `L.backpack_top` for the medium pair, `root_forward` the largest multiple of 10 mm at or below
///   `L.backpack_forward` (`L` the suit's `bodyLandmarks`); every other field 0. Pure.
/// \pre `type` valid.
[[nodiscard]] CarrierPairLayout carrierSearchStart(suit::SuitType type, CarrierPairId pair);

/// \brief The carrier-pair search on `type`, three stages. Deterministic: two calls give the same
///   result. Prints one progress line per stage step to stderr.
/// \pre `type` valid; `table.suit == type`, well formed.
/// \detail Moves of a coordinate are tried by magnitude, ascending, and per magnitude the first
///   coordinate before the second, minus before plus; a move outside the admissible set is
///   skipped. A descent evaluates every move of the current point and takes the best by its
///   objective (lexicographic), the earliest on ties, only when it is strictly better than the
///   current point; it stops when none is.
///   - Stage K (the key): the descent on `(lead, rise)` from `{50, 0}` with moves 10, 20 and 40
///     mm; admissible: `lead` in [0, 200], `rise` in [-100, 200], multiples of 10; the objective is
///     (`keyViolations(table, key, type)` count, `|lead - 50| + |rise|`).
///   - Stage S (the small pair, when the suit has it), with that key: for `n` = 3, 4, 5 and `L`
///     from `max(60, the smallest multiple of 10 greater than backpack_half_forward + 2 r)` (`r`
///     half the link width) to 300 mm in steps of 10, the descent on `(root_up, root_forward)` from
///     `carrierSearchStart(type, k_small)` with moves 10, 20, 40 and 80 mm; admissible: `root_up`
///     in `[L.backpack_bottom, L.backpack_top]`, `root_forward` in `[L.backpack_rear,
///     L.backpack_forward]`, multiples of 10, and the fold within the pack's height at the `L`
///     (`pairFoldWithinPack`); an `L` whose start root is not admissible is skipped. Counts are
///     pairs (`k_unreached` entries, every other
///     entry), compared lexicographically, so reach ranks before clearance. At each point the rest
///     stand-off is the first index (0 .. 23) with the smallest count of
///     `carrierPairFamilyViolations(.., k_rest, false)` (key stand-off 0 meanwhile), then the key
///     stand-off the first index with the smallest `k_key` count with that rest stand-off, and the
///     point's count is those two minima plus the `k_folded` count; its objective is (unreached,
///     other, `(n - 1) L + 2 |root - start|_1`). For each `n` the lengths stop at the first `L`
///     whose descent reaches no violation. The best of all `(n, L)` by (unreached, other, score,
///     n, L) is kept.
///   - Stage M (the medium pair, when the suit has it), with the key and the small pair fixed: as
///     Stage S with the medium's link section and `carrierSearchStart(type, k_medium)`, `L` from
///     at least the small pair's
///     length, admissible only with `root_up` above the small pair's, the families counted with the
///     other pair (`with_other_pair` true), and the point's violations the medium pair's three
///     minima plus the small pair's three family counts with the candidate medium pair as its other
///     pair.
///   Every visited state is admissible (the relations documented on `k_suit_geometries`); the
///   counts are recounted on the result.
///   With `fixed_key` engaged, Stage K is skipped and that key is used (`search --pairs --key
///   LEAD,RISE`: the pair stages for a chosen key, to compare keys by their pair violations).
/// \pre with `fixed_key` engaged, its `lead` in [0, 200] mm and `rise` in [-100, 200] mm, both
///   multiples of 10 (the row's hand-over key ranges).
[[nodiscard]] CarrierSearchResult searchCarrierPairs(
    suit::SuitType type, JointLimitTable const& table,
    std::optional<HandoverKey> fixed_key = std::nullopt);

}  // namespace unbound::tools
