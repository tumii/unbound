#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/animation/arm_layout.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// PLAN-utility-arm-layout Design §5: the deterministic search for a suit's weapon-arm layout (the
// weapon-arm segment length, the arm-gun firing offset, the fire hint, the hang, the idle tilt,
// the heavy's root and pack top width) and its hand-held mounts, against the layout model of
// animation/arm_layout.hpp. A tool library: nothing in the game links it; its output is pasted
// into `k_suit_geometry_inputs`. It prints its progress (per start, per root candidate) to stderr.
namespace unbound::tools {

/// \brief The fixed anchors of the search (PLAN-utility-arm-layout review M2, orchestrator decision
///   D18): the developer-approved right-shoulder offsets of main before the plan (2026-09-27
///   table), indexed by `SuitType`: light (250, 400, 100), medium (300, 450, 110), heavy (350, 500,
///   120). The firing window and `firingScore` are taken around them, never around the table the
///   search writes, so the search has a fixed point.
inline constexpr std::array<FrameOffsetMm, 3> k_right_shoulder_anchors{{
    {.right = 250 * mm, .forward = 400 * mm, .up = 100 * mm},
    {.right = 300 * mm, .forward = 450 * mm, .up = 110 * mm},
    {.right = 350 * mm, .forward = 500 * mm, .up = 120 * mm},
}};

/// \brief The reference pack top half widths the search starts from, indexed by `SuitType`: the
///   rows of main before the plan (light 145, medium 167, heavy 207 mm); only the heavy's root may
///   widen it (`searchArmLayout`).
inline constexpr std::array<MilliMeterI32, 3> k_reference_backpack_top_half_right{
    {145 * mm, 167 * mm, 207 * mm}};

/// \brief How far (mm) each right-shoulder component may move from its anchor (engineering: the
///   plan's 200, widened to 400 by orchestrator decision D16).
inline constexpr I64 k_firing_window_mm = 400;

/// \brief `k_right_shoulder_anchors[type]`. \pre `type` valid.
[[nodiscard]] constexpr FrameOffsetMm rightShoulderAnchor(suit::SuitType type) {
    return k_right_shoulder_anchors[static_cast<std::size_t>(type)];
}

/// \brief A searched layout with its five firing offsets (indexed by `FiringMount`; `k_throw` is
///   `{}`, as in the input rows) and its remaining violation counts and scores.
struct ArmSearchResult {
    ArmLayout layout;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    std::size_t firing_violations;
    std::size_t hang_violations;
    std::size_t idle_violations;
    std::size_t hand_violations;
    I64 score_f;
    I64 score_h;
};

/// \brief The firing score of `layout` for suit `type` (PLAN-utility-arm-layout Design §5, L5),
///   integer mm: `4 * |2 l - (upper_arm_length + forearm_length)| + 2 * |right_shoulder -
///   anchor|_1`, with `l = layout.segment_length`, the arm lengths of `layout.body` and `anchor =
///   rightShoulderAnchor(type)` (the L1 norm over right, forward, up). Pure.
/// \pre `type` valid.
[[nodiscard]] I64 firingScore(suit::SuitType type, ArmLayout const& layout);

/// \brief The hang score of `layout` for suit `type` (Design §5, "low and compact"), integer mm:
///   the sum over every gun `w` of `armGunSet(type, +1)` and `armGunSet(type, -1)` of `max(0, top
///   - L.backpack_top) + 2 * max(0, top - describe(type).height) + max(0, L.backpack_bottom -
///   bottom) + (L.backpack_rear - rearmost)`, `top`, `bottom` the highest and lowest `up` and
///   `rearmost` the smallest `forward` over the corners of `armLayoutHang(layout, type, w,
///   side).gun`, `L = bodyLandmarks(layout.body)`; the sum is taken in double mm and rounded to
///   the nearest integer. Pure.
/// \pre `type` valid; `layout.segment_length > 0`.
[[nodiscard]] I64 hangScore(suit::SuitType type, ArmLayout const& layout);

/// \brief The search of Design §5 for `type`. Deterministic: two calls give equal results.
/// \pre `type` valid.
/// \detail The earlier suits (light before medium before heavy) are searched first, each call
///   from scratch, and the previous suit's result bounds this one from below (the growth relation:
///   every component's magnitude of the right-shoulder, hand and sidearm offsets at least the
///   previous suit's).
///   - Roots: on a suit with a large carrier the candidates `g = g0 + {0, -10, +10, -20, +20, -40,
///     +40}` mm (`g0` half the right `k_shoulder` orb's `right`, rounded to 5 mm), each with the
///     pack's `backpack_top_half_right = max(k_reference_backpack_top_half_right[type], g +
///     k_utility_arm_segment_radius)` and admissible
///     only when `thrusterFieldViolations(buildBody(body), suitThrusters(type), 3000 mm)` is empty;
///     otherwise the root `right` 0 on the reference pack. Every other body field and every input
///     the layout model reads (orbs, stows, eye, shoulder) are the table's, which the search never
///     writes.
///   - Firing descent per root, state `(l, right_shoulder, fire_hint)`: objective
///   `(armFiringViolations
///     size, firingScore)` lexicographic; moves in this order: `l` -10, +10, -20, +20, -40, +40;
///     each right-shoulder component (right, forward, up) -5, +5, -10, +10, -20, +20, -40, +40;
///     the hint's polar, then azimuth, -5, +5, -15, +15 degrees. A move is admissible iff `l` is
///     in [150, 450], the offset keeps `up > 0`, `forward > 0` and `|right| <
///     describe(type).radius`, every component lies within `k_firing_window_mm` (400 mm) of its
///     anchor (the plan's 200, widened by orchestrator decision D16) and has a magnitude at least
///     the previous suit's, and the hint's polar is in [0, 180] and its azimuth in [-180, 180].
///     Every admissible move is evaluated, the best (earliest on ties) is applied only when
///     strictly better, until none improves. Four starts, each with `l0 = round10((upper_arm_length
///     + forearm_length) / 2)` and the anchor `rightShoulderAnchor(type)` (each component's
///     magnitude raised to the previous suit's where it is below it): hints (45, 90), (0, 0), (90,
///     90), (45, 0); the best final by (count, score, start order) is kept.
///   - Hang grid at that `l`: every `(a1, a2)` in {0, 5, ..., 180}^2 whose arm alone is clear (no
///     `k_arm_body`, `k_arm_orb` or `k_arm_stow` among `armHangViolations` on either side), with
///     every `rear_drop` in {-200, -190, ..., 1000}, ordered by `hangScore` then `(a1, a2,
///     rear_drop)`; the first with no `armHangViolations` wins (every candidate is scanned up to a
///     cap of 200000, the plan's 2000 raised by D16); with none, the one with the fewest violations
///     among them (earliest on ties).
///   - Idle tilt: the smallest multiple of 5 in [0, 45] with no `idleTiltViolations`; with none,
///     the one with the fewest (smallest on ties).
///   - The best root by (firing + hang + idle violations, `score_f + score_h + 2 |g - g0|`,
///     candidate order).
///   - Hand mounts: greedy descent on `firing[k_hand]`, then on `firing[k_sidearm]`, moves -5, +5,
///     -10, +10, -20, +20, -40, +40 per component (right, forward, up), objective
///     (`handMountViolations` size, L1 distance from the row), admissible iff `hand.right > 0`,
///     `hand.up < 0`, `hand.forward > 0`, `|hand.right| < radius`, `sidearm.right > 0`,
///     `sidearm.up < 0`, `sidearm.forward > hand.forward`, `|sidearm.right| < radius` and the
///     growth relation; the row is kept when it has no violation.
///   Result: `layout` (every body field but the heavy's `backpack_top_half_right` the row's),
///   `firing` the searched hand, right shoulder and sidearm, the left shoulder the mirror of the
///   right on a suit with a large carrier and the row's otherwise, `k_throw` `{}`; the counts are
///   the recounts of `armFiringViolations`, `armHangViolations`, `idleTiltViolations` and
///   `handMountViolations` on the result; `score_f = firingScore(type, layout)`, `score_h =
///   hangScore(type, layout)`.
///   Provenance (PLAN-utility-arm-layout L1, review M2): each suit's table row was this search's
///   output on the PLAN-thruster-orbs/-mannequin-skeleton body, and is re-searched in segments 3-4
///   (PLAN-body-proportions); on the current body the row need not equal it. There,
///   `k_suit_geometry_inputs[type]` had `arm_root_right == layout.root.right`,
///   `weapon_arm_segment_length == layout.segment_length`, `arm_hang == layout.hang`,
///   `arm_fire_hint == layout.fire_hint`, `idle_tilt_back == layout.idle_tilt_back`,
///   `body_proportions.backpack_top_half_right == layout.body.backpack_top_half_right`, and its
///   `firing` equal to `firing` entry by entry (its `k_throw` entry `{}` as well). Every anchor is
///   a constant of this header, so the search is deterministic.
[[nodiscard]] ArmSearchResult searchArmLayout(suit::SuitType type);

/// \brief A searched ready via (PLAN-arm-weapon-ready Design §4) with its remaining violation
///   count and score.
struct ArmReadySearchResult {
    ArmReadyPath ready;
    std::size_t violations;
    I64 score_r;
};

/// \brief The ready score of `layout` for suit `type` (PLAN-arm-weapon-ready Design §4), integer
/// mm:
///   the sum over every side, every gun `w` of `armGunSet(type, side)` and every pitch `p` of
///   `k_arm_ready_pitches` of the gun centre's and the effector's path lengths along the ready
///   path, each the sum of its 100 steps between `armLayoutReady(layout, type, w, side, p, k/100)`
///   for `k = 0..100` (the gun's `center`, the effector `joint[2]`), each path rounded to whole mm
///   (`std::llround`) before summing. Shorter paths score lower. Pure.
/// \pre `type` valid; `layout.segment_length > 0`.
[[nodiscard]] I64 readyScore(suit::SuitType type, ArmLayout const& layout);

/// \brief The ready descent of PLAN-arm-weapon-ready Design §4 for `type`. Deterministic: two calls
///   give equal results.
/// \pre `type` valid.
/// \detail On the suit's own row `base = suitArmLayout(type)` (hang, drawn pose and firing offsets
///   fixed; only `ready` varies), the state `x = (via_level.right, .forward, .up, via_pitch.right,
///   .forward, .up)` together with the via hints (orchestrator amendment D19: `via_hint` polar and
///   azimuth, and on a suit with a large carrier `large_via_hint` polar and azimuth) descends on
///   the objective `(armReadyViolations(layout, type).size(),
///   readyScore(type, layout))`, lexicographic. Moves, in this order: each component of `x` in
///   turn by -10, +10, -20, +20, -40, +40, -80, +80 mm, then each hint angle in turn by -5, +5,
///   -15, +15 degrees. A move is admissible iff the result keeps
///   `ArmReadyPath`'s ranges (`via_level.up` in [0, `k_arm_ready_via_height_limit_mm`], every other
///   via component within `k_arm_ready_via_limit_mm`, every hint polar in [0, 180] and azimuth in
///   [-180, 180]). Every admissible move is evaluated (in parallel
///   threads; its count through `armReadyViolationCount`, which stops once it exceeds the current
///   state's count, so such a move is never applied), the best (earliest on ties) is applied only
///   when strictly better than the current state, until none improves. The result does not
///   depend on the thread count. Eight starts, every one with `via_pitch = (0, 0, 0)` and every
///   via component rounded to the nearest multiple of 10 mm (half away from zero), with `H =
///   describe(type).height`, `m` the midpoint of the hang effector `E0` and the drawn claw anchor
///   `T1` of the first gun of `armGunSet(type, +1)` at pitch 0 (body frame), `f =
///   firingOffset(type, k_right_shoulder)` and `R = base.root`: (s1) `(m.right, m.forward, H)`,
///   (s2) `(f.right, R.forward, H + 100)`, (s3) `(R.right, R.forward, H + 200)`, (s4) `(f.right,
///   0, H)`, each first with both via hints the suit's `arm.fire_hint` (s1 to s4), then with both
///   `(90, 90)` (horizontal, toward the arm's own side; s5 to s8). The best final by (count, score,
///   start order) is kept. On the heavy the one via serves both sides (side -1 mirrored), so both
///   sides' violations count. Result: `ready` that via, `violations ==
///   armReadyViolations(layout with ready, type).size()` (not above the best start's count),
///   `score_r == readyScore(type, layout with ready)`. It prints its progress (per start, per
///   applied move) to stderr.
[[nodiscard]] ArmReadySearchResult searchArmReady(suit::SuitType type);

}  // namespace unbound::tools
