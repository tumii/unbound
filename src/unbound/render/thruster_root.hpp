#pragma once

#include <array>
#include <optional>
#include <span>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Where each thruster of a suit grows from the drawn body: cast once per suit on the rest body.
namespace unbound::render {

/// \brief A shoulder root's distance from the mirror plane as a share of the shoulder joint's
///   (engineering).
inline constexpr double k_root_shoulder_share = 0.75;
/// \brief How far under the drawn surface a root sits (mm), so a muscle or plate never leaves a gap
///   (engineering).
inline constexpr double k_root_sink_mm = 10.0;

/// \brief The height (mm, body frame) the ridge pods' roots of each suit are cast at, indexed by
///   `suit::SuitType` (light, medium, heavy): between the stow floor and the small slot's tubes
///   (engineering; the trunk clauses of `thrusterRoots` are measured at these heights).
inline constexpr std::array<double, 3> k_ridge_root_up_mm{1027.0, 1146.0, 1238.0};
/// \brief How far below the higher of their two roots (mm) two ridge trunks of one side may merge:
///   above that height they sink into each other as one base, below it
///   `k_root_pair_overlap_max_mm` bounds them (engineering).
inline constexpr double k_root_merge_drop_mm = 40.0;
/// \brief How far the innermost ridge root's centre sits beside the spine ridge's flank (mm):
///   a little under one trunk radius (engineering).
inline constexpr double k_root_flank_gap_mm = 20.0;
/// \brief The distance between neighbouring ridge roots of a flat side (mm): trunks lie side by
///   side; on a stacked side neighbouring lanes lie half of it apart, so the roots of one layer
///   keep it (engineering).
/// \todo ISSUE 26-11-16-01 Main thruster roots: closer spacing and a smooth trunk-to-thruster
/// transition
inline constexpr double k_root_pitch_mm = 40.0;
/// \brief How far a main trunk's knee sits below the stow floor on a flat side and in the upper
///   layer of a stacked side (mm) (engineering).
inline constexpr double k_root_knee_drop_mm = 30.0;
/// \brief How far a main trunk's knee centre stands off the drawn back on a flat side and in the
///   lower layer of a stacked side (mm): the trunk lies on the body, a little sunk; an upper-layer
///   knee stands `k_root_layer_mm` further off (engineering).
inline constexpr double k_root_knee_stand_mm = 15.0;
/// \brief The share of the surface normal in a main root's tangent beside straight down: the
///   trunk leaves the back gently and heads down (engineering).
inline constexpr double k_root_lean = 0.5;
/// \brief How far any two ridge trunks of one side may sink into each other at rest below their
///   merge height (mm) (engineering).
inline constexpr double k_root_pair_overlap_max_mm = 6.0;
/// \brief How far an upper-layer root and knee stand further off the back than a lower-layer one
///   (mm): the upper trunk lies in the groove between two lower trunks (engineering); with
///   `k_root_sink_mm` an upper-layer root's centre stands less than one stalk radius
///   (render/thruster_stalk.hpp) off the back, so its start reaches into the back.
inline constexpr double k_root_layer_mm = 32.0;
/// \brief How far a lower-layer main trunk's knee sits below the stow floor on a stacked side
///   (mm): it turns to its orb under the upper layer's trunks (engineering).
inline constexpr double k_root_lower_knee_drop_mm = 50.0;
/// \brief How deep an upper-layer trunk's centre may lie inside MERC's pack panel
///   (`packRidgeOutsideMm`) (mm): the roots may come from the ridge (engineering).
inline constexpr double k_root_pack_sink_max_mm = 8.0;

/// \brief Where a thruster grows from: the bone it rides, the point in the body frame at rest, a
///   little under the drawn surface (an upper-layer ridge root stands off it), the unit direction
///   it leaves along as components
///   `(right, forward, up)` of the bone's axes, and for a main pod the knee its trunk passes
///   before it turns to the orb (body frame at rest, same bone); nullopt on every other pod. At
///   rest a bone's axes are the body axes, so `tangent` is also the direction's components in the
///   body frame.
struct ThrusterRoot {
    Bone bone = Bone::k_pelvis;
    FrameOffsetMm point{};
    Vec3<double> tangent{};
    std::optional<FrameOffsetMm> knee{};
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
/// \detail Built once per suit from the drawn parts of `suitBody(suit)`, whatever the faction. `c`
///   the pod's centre, `floor = suitGeometry(suit).stow_floor_up`, `T` the right tube of
///   `k_tube_rows[suit].slots[StowSlot::k_small]`. Rules:
///   - ridge pods (`isRidgeThruster(role)`): `bone == k_chest`; `knee` set on a main, nullopt on
///     the waist. Per side the ridge pods rank by `|c.right|`, ties by index: rank `k` of `n`.
///     With `u_r = k_ridge_root_up_mm[suit]`, `x_0 = spineRidgeHalfWidthMm(suit,
///     u_r) + k_root_flank_gap_mm`: a flat side (`n <= 2`) has `x = x_0 + k k_root_pitch_mm`,
///     `lift = 0`, `u_k = floor - k_root_knee_drop_mm`; a stacked side (`n > 2`) has `x = x_0 + k
///     k_root_pitch_mm / 2`, and for even `k` (the lower layer) `lift = 0`, `u_k = floor -
///     k_root_lower_knee_drop_mm`, for odd `k` (the upper layer) `lift = k_root_layer_mm`, `u_k =
///     floor - k_root_knee_drop_mm`. Root and knee are cast from behind the body along `+forward`
///     at `(x, ·, u_r)` and `(x, ·, u_k)` onto the drawn chest, abdomen, pelvis, yoke and hip
///     joints and the seat form (`seatFormOutsideMm`, render/seat_form.hpp), so a knee below the
///     glutes' upper edge lies on a glute. `point` is the root hit moved `lift - k_root_sink_mm`
///     along its outward normal `n`, rounded to whole mm. A main: `tangent = unit((0, 0, -1) +
///     k_root_lean n)`, `knee` the knee hit moved `k_root_knee_stand_mm + lift` outward along its
///     normal, rounded to whole mm. The waist: `tangent` by the knee-less rule below. On every
///     shipped suit `floor < point.up < T.base.up - T.radius` on a lower-layer or flat root (an
///     upper-layer root within `k_root_layer_mm` of that band), as found, not as a consequence of
///     the rule; `knee.up < floor` on a flat or lower-layer knee (its move is shorter than its
///     drop), a main's `tangent.z < 0`, per side the lanes `x` rise strictly with rank, and on a
///     stacked side the upper layer's knee cast height `u_k` lies `k_root_lower_knee_drop_mm -
///     k_root_knee_drop_mm` above the lower layer's. The moves along the normals have sideways and
///     vertical parts the rule does not bound, so the rule alone orders neither the root points nor
///     the knees: that per side the roots' `|point.right|` rise strictly with rank, that an
///     upper-layer `knee.up < floor`, and that on a stacked side every upper-layer knee lies above
///     every lower-layer knee hold on the shipped suits, as found, not as consequences;
///   - `k_shoulder`: `bone == k_chest`, `knee` nullopt. Cast from `c` toward
///     `(k_root_shoulder_share |J.right|, Y.forward, Y.up)` on its side, `J` the drawn shoulder
///     joint, `Y` the drawn yoke, onto the drawn yoke and chest;
///   - heel pods (`isHeelThruster(role)`): no cast; `bone = thrusterBone(pod)` (the pod's foot),
///     `point` the core foot box's centre on the pod's side `(σ hip_half_width, foot_forward,
///     inflation + foot_half.up)` from the suit row's `body_proportions`, `knee` nullopt, `tangent
///     = unit(c - point)`. No trunk is drawn for a heel pod; the trunk clauses below hold for every
///     other pod;
///   - left and right twins mirror exactly in `right` (`point`, `knee`, `tangent`);
///   - without a knee, off the ridge and off the heel: `point` is the hit moved `k_root_sink_mm`
///   inward along the
///     outward normal `n`, rounded to whole mm, so it lies that deep inside the drawn surface
///     within 1 mm; with `w` the unit direction from `point` to the pod's rest nozzle `c +
///     k_pod_outlet_depth_share radius k_thruster_idle_axis`: `tangent = unit(n + w)` when `n · w
///     >= 0`, else `n`. So `tangent` is unit, turns less than 90 degrees from `n`, and `tangent · w
///     >= cos 45°` whenever `n` and `w` do not point apart.
///   The trunk of a pod is `sampleTube` over `{thrusterStalk(point, tangent, c, e, ...).curve}`
///   without a knee and over `{thrusterDropSpan(point, tangent, knee, (0, 0, -1)),
///   thrusterStalk(knee, (0, 0, -1), c, e, ...).curve}` with one, `k_thruster_stalk_samples`
///   pieces per span, radius `k_thruster_stalk_radius_mm` throughout
///   (render/thruster_stalk.hpp). At rest, for every pod but a heel pod and every jet direction
///   `e` allowed by `thrusterForbiddenMask` and for `k_thruster_idle_axis`:
///   - every sample past the first stays ahead of the root, `(p - point) · tangent > 0`;
///   - no sample lies deeper inside `suitBody(suit)`, the `k_backpack` landmark included, than its
///     radius plus `k_root_sink_mm`; on a ridge pod's trunk nor deeper inside the seat form;
///   - no sample's centre lies inside the spine ridge (`spineRidgeOutsideMm`), and none inside the
///     pack panel (`packRidgeOutsideMm`, render/pack_ridge.hpp) but an upper-layer trunk's, by at
///     most `k_root_pack_sink_max_mm`;
///   - on a ridge pod's trunk no sample's surface (centre less radius) lies inside a stow solid of
///     `armLayoutStowsAt(suit, floor)` (animation/arm_layout.hpp), small or medium slot;
///   - two ridge trunks of one side at `k_thruster_idle_axis`, with `u` the higher of their two
///     `point.up` less `k_root_merge_drop_mm`: every two samples, one of each, whose centres both
///     lie at or below `u` overlap by at most `k_root_pair_overlap_max_mm` (sample surfaces);
///     samples above `u` may merge.
///   The rest pose only; trunks on a posed body are not covered. A cast that misses is a
///   programming error on a shipped suit: the first call throws `std::bad_optional_access`.
///   Thread safe, deterministic.
[[nodiscard]] std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit);

}  // namespace unbound::render
