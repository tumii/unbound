#pragma once

#include <array>
#include <limits>
#include <span>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Where each thruster of a suit grows from the drawn body: built once per suit on the rest body.
namespace unbound::render {

/// \brief A shoulder root's distance from the mirror plane as a share of the shoulder joint's
///   (engineering).
inline constexpr double k_root_shoulder_share = 0.75;
/// \brief How far under the drawn surface a root sits (mm), so a muscle or plate never leaves a gap
///   (engineering).
inline constexpr double k_root_sink_mm = 10.0;

/// \brief The `|right|` (mm) of an inner main root: two trunks of `k_thruster_stalk_radius_mm`
///   (render/thruster_stalk.hpp) side by side across the mirror plane with a 4 mm gap
///   (engineering).
inline constexpr double k_root_inner_x_mm = 27.0;
/// \brief How far (mm) the two rows of a side with a `k_main_rear` pod sit in front of and
///   behind the fall's middle (engineering).
inline constexpr double k_root_row_offset_mm = 24.0;
/// \brief The longest arrival handle (mm) of a main trunk's curve (`thrusterStalk`'s
///   `arrival_reach_max_mm`): short enough that every main trunk stays out of the small stows
///   (measured).
/// \todo ISSUE 26-11-16-01 Main thruster roots: closer spacing and a smooth trunk-to-thruster
/// transition
inline constexpr double k_root_arrival_reach_mm = 35.0;
/// \brief The height (mm, body frame) the waist roots are cast at, indexed by `suit::SuitType`
///   (light, medium, heavy): between the stow floor and the small right tube's lower edge
///   `T.base.up - T.radius`, `T` the right tube of `k_tube_rows[suit].slots[StowSlot::k_small]`
///   (engineering; only a suit with a waist pod, the heavy, reads it).
inline constexpr std::array<double, 3> k_ridge_root_up_mm{1027.0, 1146.0, 1238.0};
/// \brief How far below the higher of their two roots (mm) two ridge trunks of one side may merge:
///   above that height they sink into each other as one base, below it
///   `k_root_pair_overlap_max_mm` bounds them (engineering).
inline constexpr double k_root_merge_drop_mm = 40.0;
/// \brief How far the innermost lane of a cast ridge root sits beside the spine ridge's flank
///   (mm): a little under one trunk radius (engineering).
inline constexpr double k_root_flank_gap_mm = 20.0;
/// \brief Twice the distance between neighbouring lanes of a cast ridge root (the waist) (mm):
///   lane `k` lies `k k_root_pitch_mm / 2` beside the innermost (engineering).
inline constexpr double k_root_pitch_mm = 40.0;
/// \brief How far any two ridge trunks of one side may sink into each other at rest below their
///   merge height (mm) (engineering).
inline constexpr double k_root_pair_overlap_max_mm = 6.0;
/// \brief Where a thruster grows from: the bone it rides, the point in the body frame at rest, a
///   little under the drawn surface or inside the spine ridge, the unit direction it leaves along
///   as components `(right, forward, up)` of the bone's axes (at rest a bone's axes are the body
///   axes, so `tangent` is also the direction's components in the body frame), and the longest
///   arrival handle of its trunk's curve (mm; `+inf` but on a main pod).
struct ThrusterRoot {
    Bone bone = Bone::k_pelvis;
    FrameOffsetMm point{};
    Vec3<double> tangent{};
    double arrival_reach_mm = std::numeric_limits<double>::infinity();
};

/// \brief Whether `role` is a main thruster: `k_main_lower`, `k_main_upper`,
///   `k_main_lower_outer` or `k_main_rear`.
[[nodiscard]] constexpr bool isMainThruster(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

/// \brief Whether `role` roots beside the ridge: a main thruster or `k_waist`.
[[nodiscard]] constexpr bool isRidgeThruster(ThrusterRole role) {
    return isMainThruster(role) || role == ThrusterRole::k_waist;
}

/// \brief One root per pod of `suitThrusters(suit)`, in that order.
/// \pre `suit` valid.
/// \detail Built once per suit, whatever the faction. `c` the pod's signed centre (a
///   left twin's `c.right` is negative), `F = suitGeometry(suit).stow_floor_up`, `B =
///   spineRidgeBottomMm(suit)`, `ρ(u) = spineRidgeRearMm(suit, u, 0)`, `W =
///   k_spine_foot_half_width_mm[suit]` (render/pack_ridge.hpp), `nozzle = c +
///   k_pod_outlet_depth_share radius k_thruster_idle_axis`, `T` the right tube of
///   `k_tube_rows[suit].slots[StowSlot::k_small]`. Rules:
///   - main pods (`isMainThruster(role)`): no cast; `bone == k_chest`, `arrival_reach_mm ==
///     k_root_arrival_reach_mm`. Built on the right, mirrored to the pod's side. Rows: a side with
///     a `k_main_rear` pod has a rear row (`k_main_rear`, `k_main_upper`) and a front row (the
///     others), every other side one row; `f_mid = (ρ(F) + ρ(B)) / 2`, `f_row = f_mid` on a
///     one-row side, `f_mid + k_root_row_offset_mm` on a front row, `f_mid -
///     k_root_row_offset_mm` on a rear row. `u_row` the height in `[B, F]` with `ρ(u_row) = f_row`
///     (60 bisections from `[B, F]`, the midpoint of the last interval; `ρ` is monotone there). `n
///     = unit(0, -1, ρ(u_row + 0.5) - ρ(u_row - 0.5))`, the fall's outward normal. Inner slot
///     (`k_main_lower`, `k_main_rear`): `s = (k_root_inner_x_mm, f_row, u_row)`, `ν = n`; corner
///     slot (`k_main_upper`, `k_main_lower_outer`): `s = (W, f_row, u_row)`, `ν = unit((1, 0, 0) +
///     n)`. `point = round(s - k_root_sink_mm ν)` (whole mm). `tangent = ν` on a corner slot (45°
///     to the side: `|tangent.right| = cos 45°`, `tangent.up < 0`); on an inner slot `unit(ν + w)`
///     with `w = unit(nozzle - point)` when `ν · w >= 0`, else `ν`. Consequences: every main root
///     lies inside the spine ridge (`spineRidgeOutsideMm(suit, point, 0) < 0`) and `B < point.up <
///     F`; an inner root has `|point.right| == k_root_inner_x_mm`; a corner root's `|point.right|`
///     is within 0.5 of `W - k_root_sink_mm / sqrt 2`; on a two-row side each rear-row root lies
///     behind and above the front-row root of its slot;
///   - the waist (`k_waist`, the heavy): `bone == k_chest`; with `u_r = k_ridge_root_up_mm[suit]`,
///     `x_0 = spineRidgeHalfWidthMm(suit, u_r) + k_root_flank_gap_mm` and `k` the pod's rank by
///     `|c.right|` (ties by index) among the ridge pods (`isRidgeThruster`, mains included) of its
///     side: cast from behind the body along `+forward` at `(x_0 + k k_root_pitch_mm / 2, ·, u_r)`
///     onto the drawn chest, abdomen, pelvis, yoke and hip joints and the seat form
///     (`seatFormOutsideMm`, render/seat_form.hpp); `point` the hit moved `k_root_sink_mm` inward
///     along its outward normal, rounded to whole mm; `tangent` by the lean rule below. On the
///     shipped heavy `F < point.up < T.base.up - T.radius`, as found, not as a consequence of the
///     rule;
///   - `k_shoulder`: `bone == k_chest`. Cast from `c` toward `(k_root_shoulder_share |J.right|,
///     Y.forward, Y.up)` on its side, `J` the drawn shoulder joint, `Y` the drawn yoke, onto the
///     drawn yoke and chest;
///   - heel pods (`isHeelThruster(role)`): no cast; `bone = thrusterBone(pod)` (the pod's foot),
///     `point` the core foot box's centre on the pod's side `(σ hip_half_width, foot_forward,
///     inflation + foot_half.up)` from the suit row's `body_proportions`, `tangent = unit(c -
///     point)`. No trunk is drawn for a heel pod; the trunk clauses below hold for every other
///     pod;
///   - every pod but a main has `arrival_reach_mm == +inf`;
///   - left and right twins mirror exactly in `right` (`point`, `tangent`);
///   - the lean rule (the waist and `k_shoulder`): `point` is the hit moved `k_root_sink_mm`
///     inward along the outward normal `n`, rounded to whole mm, so it lies that deep inside the
///     drawn surface within 1 mm; with `w` the unit direction from `point` to `nozzle`: `tangent =
///     unit(n + w)` when `n · w >= 0`, else `n`. So `tangent` is unit, turns less than 90 degrees
///     from `n`, and `tangent · w >= cos 45°` whenever `n` and `w` do not point apart.
///   The trunk of a pod is `sampleTube` over `{thrusterStalk(point, tangent, c, e, depth, r,
///   arrival_reach_mm).curve}` (render/thruster_stalk.hpp), `k_thruster_stalk_samples` pieces,
///   radius `k_thruster_stalk_radius_mm`. At rest, for every pod but a heel pod and every jet
///   direction `e` allowed by `thrusterForbiddenMask` and for `k_thruster_idle_axis`:
///   - every sample past the first stays ahead of the root, `(p - point) · tangent > 0`;
///   - no sample lies deeper inside `suitBody(suit)`, the `k_backpack` landmark included, than its
///     radius plus `k_root_sink_mm`; on a ridge pod's trunk nor deeper inside the seat form;
///   - on a trunk whose root lies outside the spine ridge (`spineRidgeOutsideMm`) no sample's
///     centre lies inside it; on one whose root lies inside it (every main; the heavy's
///     shoulders, rooted in the anvil until their roots move) every sample from index 3 on lies
///     outside it;
///   - on a ridge pod's trunk no sample's surface (centre less radius) lies inside a stow solid of
///     `armLayoutStowsAt(suit, F)` (animation/arm_layout.hpp), small or medium slot;
///   - on a main pod's trunk every sample's centre lies at least `k_thruster_stalk_radius_mm` plus
///     the other pod's radius from every other pod's centre (no trunk through another orb);
///   - two ridge trunks of one side at `k_thruster_idle_axis`, with `u` the higher of their two
///     `point.up` less `k_root_merge_drop_mm`: every two samples, one of each, whose centres both
///     lie at or below `u` overlap by at most `k_root_pair_overlap_max_mm` (sample surfaces);
///     samples above `u` may merge;
///   - on the light and the medium every main trunk at `k_thruster_idle_axis` has a least radius
///     of curvature of at least `k_thruster_stalk_radius_mm` (as found; not on the heavy).
///   The stilt of a main pod (MERC's drawing, `addThrusters` with `k_orb`) is the frustum from
///   `point` to `c`, radius `k_thruster_stilt_root_radius_mm` at `point` falling linearly to
///   `k_thruster_stilt_tip_radius_mm` at `c` (render/thruster_stalk.hpp); with `S(s) = point + s (c
///   - point)`, `q(s)` its radius and `v(s) = packRidgeOutsideMm(suit, S(s))`
///   (render/pack_ridge.hpp), at rest on every suit:
///   - `point` lies inside the drawn pack: `v(0) < 0`;
///   - the stilt leaves it by its midpoint: some `s_e <= 1/2` has `v(s_e) >= q(s_e)`, and for
///     every `s >= s_e` the axis stays outside, `v(s) >= 0` (the surface may touch the pack's
///     underside again: as found, by up to 2 mm on the heavy's `k_main_upper`);
///   - its surface clears every solid of every `k_small`-carrier stow of `armLayoutStowsAt(suit,
///     F)`: box distance of `S(s)` at least `q(s)`;
///   - its surface clears every other pod's orb: `|S(s) - c_j| >= R_j + q(s)`.
///   The rest pose only; trunks on a posed body are not covered. A cast that misses is a
///   programming error on a shipped suit: the first call throws `std::bad_optional_access`.
///   Thread safe, deterministic.
/// \todo ISSUE 26-11-24-18 heavy corner main trunks cross the inner ones; the two rows do not read
[[nodiscard]] std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit);

}  // namespace unbound::render
