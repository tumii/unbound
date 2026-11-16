#pragma once

#include <optional>
#include <span>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Where each thruster of a suit grows from the drawn body: cast once per suit on the rest body.
namespace unbound::render {

/// \brief How far the lower row of lower-back roots sits below the upper row (mm) (engineering).
inline constexpr double k_root_stagger_mm = 36.0;
/// \brief How far the upper row of lower-back roots sits below the stow floor (mm) (engineering).
inline constexpr double k_root_floor_margin_mm = 12.0;
/// \brief The share of the pelvis's half width the lower-back roots spread over (engineering).
inline constexpr double k_root_band_span = 0.9;
/// \brief A shoulder root's distance from the mirror plane as a share of the shoulder joint's
///   (engineering).
inline constexpr double k_root_shoulder_share = 0.75;
/// \brief How far above its pod's centre a foot pod's root cast starts (mm) (engineering).
inline constexpr double k_root_foot_rise_mm = 90.0;
/// \brief How far under the drawn surface a root sits (mm), so a muscle or plate never leaves a gap
///   (engineering).
inline constexpr double k_root_sink_mm = 10.0;

/// \brief How far a main pod's root centre sits below the lower edge of the small slot's carrier
///   tube (mm): the trunk's root radius plus a gap (engineering).
inline constexpr double k_root_tube_drop_mm = 24.0;
/// \brief How far the innermost main root's centre sits beside the spine ridge's flank (mm): about
///   one root radius (engineering).
inline constexpr double k_root_flank_gap_mm = 20.0;
/// \brief The distance between neighbouring main roots of one side (mm): trunks lie side by side
///   (engineering).
/// \todo ISSUE 26-11-16-01 Main thruster roots: closer spacing and a smooth trunk-to-thruster
/// transition
inline constexpr double k_root_pitch_mm = 40.0;
/// \brief How far a main trunk's knee sits below the stow floor (mm) (engineering).
inline constexpr double k_root_knee_drop_mm = 30.0;
/// \brief How far a main trunk's knee centre stands off the drawn back (mm): the trunk lies on the
///   body, a little sunk (engineering).
inline constexpr double k_root_knee_stand_mm = 15.0;
/// \brief The share of the surface normal in a main root's tangent beside straight down: the
///   trunk leaves the back gently and heads down (engineering).
inline constexpr double k_root_lean = 0.5;
/// \brief How far any two main trunks of one side may sink into each other at rest (mm)
///   (engineering).
inline constexpr double k_root_pair_overlap_max_mm = 6.0;

/// \brief Where a thruster grows from: the bone it rides, the point in the body frame at rest, a
///   little under the drawn surface, the unit direction it leaves along as components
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

/// \brief One root per pod of `suitThrusters(suit)`, in that order.
/// \pre `suit` valid.
/// \detail Built once per suit from the drawn parts of `suitBody(suit)`, whatever the faction. `c`
///   the pod's centre, `floor = suitGeometry(suit).stow_floor_up`, `T` the right tube of
///   `k_tube_rows[suit].slots[StowSlot::k_small]`. Rules:
///   - main pods (`isMainThruster(role)`): `bone == k_chest`, `knee` set. Per side the mains rank
///     by `|c.right|`, ties by index. With `u_r = T.base.up - T.radius - k_root_tube_drop_mm`, `u_k
///     = floor - k_root_knee_drop_mm` and `x = spineRidgeHalfWidthMm(suit, u_r) +
///     k_root_flank_gap_mm + rank k_root_pitch_mm`: root and knee are cast from behind the body
///     along `+forward` at `(x, ·, u_r)` and `(x, ·, u_k)` onto the drawn chest, abdomen, pelvis,
///     yoke and hip joints and the seat form (`seatFormOutsideMm`, render/seat_form.hpp), so a
///     knee below the glutes' upper edge lies on a glute. `point` is the root hit moved
///     `k_root_sink_mm` inward along its outward normal `n`, rounded to whole mm; `tangent =
///     unit((0, 0, -1) + k_root_lean n)`; `knee` is the knee hit moved `k_root_knee_stand_mm`
///     outward along its normal, rounded to whole mm. So `floor < point.up < T.base.up - T.radius`,
///     `knee.up < floor`, `tangent.z < 0`, and per side the roots' `|right|` rise strictly with the
///     pods' rank;
///   - `k_waist`: `bone == k_pelvis`, `knee` nullopt; the lower-back rule: per side the chest pods
///     other than `k_shoulder` (mains included in the count) sort by `|right|`, ties by index; pod
///     `i` of `n` sits at height `floor - k_root_floor_margin_mm` when some such pod of its side
///     has a lower centre, else `k_root_stagger_mm` lower, across `k_root_band_span (i + 1/2) / n
///     W(u)`, `W` the drawn pelvis's half width at that height (its top's above the pelvis, its
///     bottom's below); cast from behind the body along `+forward` onto the drawn pelvis, abdomen
///     and hip joints; `tangent` as the last rule below. So `hip_up < point.up <= floor` (up to
///     `k_root_sink_mm` along the normal) and per side the waist roots' `|right|` rise strictly in
///     the order of their pods' `|right|`;
///   - `k_shoulder`: `bone == k_chest`, `knee` nullopt. Cast from `c` toward
///     `(k_root_shoulder_share |J.right|, Y.forward, Y.up)` on its side, `J` the drawn shoulder
///     joint, `Y` the drawn yoke, onto the drawn yoke and chest;
///   - foot roles: `bone` the pod's shin (`thrusterBone`), `knee` nullopt. Cast from `c + (0, 0,
///     k_root_foot_rise_mm)` horizontally toward the axis of the drawn `k_shin` of that side at
///     that height, onto that shin;
///   - left and right twins mirror exactly in `right` (`point`, `knee`, `tangent`);
///   - without a knee: `point` is the hit moved `k_root_sink_mm` inward along the outward normal
///     `n`, rounded to whole mm, so it lies that deep inside the drawn surface within 1 mm, and
///     with `w` the unit direction from `point` to the pod's rest nozzle `c +
///     k_pod_outlet_depth_share radius k_thruster_idle_axis`: `tangent = unit(n + w)` when `n · w
///     >= 0`, else `n`. So `tangent` is unit, turns less than 90 degrees from `n`, and `tangent · w
///     >= cos 45°` whenever `n` and `w` do not point apart.
///   The trunk of a pod is `sampleTube` over `{thrusterStalk(point, tangent, c, e, ...).curve}`
///   without a knee and over `{thrusterDropSpan(point, tangent, knee, (0, 0, -1)),
///   thrusterStalk(knee, (0, 0, -1), c, e, ...).curve}` with one, `k_thruster_stalk_samples`
///   pieces per span, radius `k_thruster_root_share k_thruster_stalk_radius_mm` to
///   `k_thruster_stalk_radius_mm` (render/thruster_stalk.hpp). At rest, for every jet direction
///   `e` allowed by `thrusterForbiddenMask` and for `k_thruster_idle_axis`:
///   - every sample past the first stays ahead of the root, `(p - point) · tangent > 0`;
///   - no sample lies deeper inside `suitBody(suit)`, the `k_backpack` landmark included, than its
///     radius plus `k_root_sink_mm`; on a main pod's trunk nor deeper inside the seat form;
///   - no sample's centre lies inside the drawn ridge (`packRidgeOutsideMm`,
///     `spineRidgeOutsideMm`, render/pack_ridge.hpp);
///   - on a main pod's trunk no sample's surface (centre less radius) lies inside a stow solid of
///     `armLayoutStowsAt(suit, floor)` (animation/arm_layout.hpp), small or medium slot;
///   - main trunks of one side overlap each other by at most `k_root_pair_overlap_max_mm` at
///     `k_thruster_idle_axis` (sample surfaces; they lie side by side).
///   The rest pose only; trunks on a posed body are not covered. A cast that misses is a
///   programming error on a shipped suit: the first call throws `std::bad_optional_access`.
///   Thread safe, deterministic.
/// \todo ISSUE 26-11-16-02 Heavy waist trunk passes inside a stowed small-slot gun
/// \todo ISSUE 26-11-16-14 Heavy waist trunks start inside the seat form's cheek
[[nodiscard]] std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit);

}  // namespace unbound::render
