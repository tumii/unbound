#pragma once

#include <span>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"

// Where each thruster of a suit grows from the drawn body: cast once per suit on the rest body.
namespace unbound::render {

/// \brief How far a lower-back root of an odd rank sits below its even neighbours (mm), so five
///   roots per side fit the band (engineering).
inline constexpr double k_root_stagger_mm = 25.0;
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

/// \brief Where a thruster grows from: the bone it rides, the point in the body frame at rest, a
///   little under the drawn surface, and the unit direction it leaves along, as components
///   `(right, forward, up)` of the bone's axes.
struct ThrusterRoot {
    Bone bone = Bone::k_pelvis;
    FrameOffsetMm point{};
    Vec3<double> tangent{};
};

/// \brief One root per pod of `suitThrusters(suit)`, in that order.
/// \pre `suit` valid.
/// \detail Built once per suit from the drawn parts of `suitBody(suit)`, whatever the faction. `r =
///   k_thruster_stalk_radius_mm`, `c` the pod's centre. Rules:
///   - every chest pod but `k_shoulder`: `bone == k_pelvis`. Per side the pods sort by `|right|`,
///     ties by index; pod `i` of `n` sits at height `u = stow_floor_up - r - (i odd ?
///     k_root_stagger_mm : 0)` and across `k_root_band_span (i + 1/2) / n W(u)`, `W` the drawn
///     pelvis's half width at that height (its top's above the pelvis, its bottom's below). Cast
///     from behind the body along `+forward` onto the drawn pelvis, abdomen and hip joints. So
///     `hip_up < point.up <= stow_floor_up` (up to `k_root_sink_mm` along the normal) and per side
///     the roots' `|right|` rise strictly in the order of the pods' `|right|`: trunks do not cross
///     at the root;
///   - `k_shoulder`: `bone == k_chest`. Cast from `c` toward `(k_root_shoulder_share |J.right|,
///     Y.forward, Y.up)` on its side, `J` the drawn shoulder joint, `Y` the drawn yoke, onto the
///     drawn yoke and chest;
///   - foot roles: `bone` the pod's shin (`thrusterBone`). Cast from `c + (0, 0,
///     k_root_foot_rise_mm)` horizontally toward the axis of the drawn `k_shin` of that side at
///     that height, onto that shin;
///   - left and right twins mirror exactly in `right`;
///   - `point` is the hit moved `k_root_sink_mm` inward along the outward normal `n`, rounded to
///     whole mm, so it lies that deep inside the drawn surface within 1 mm;
///   - with `w` the unit direction from `point` to the pod's rest nozzle `c +
///     k_pod_outlet_depth_share radius k_thruster_idle_axis`: `tangent = unit(n + w)` when `n · w
///     >= 0`, else `n`. So `tangent` is unit, turns less than 90 degrees from `n`, and `tangent · w
///     >= cos 45°` whenever `n` and `w` do not point apart.
///   A cast that misses is a programming error on a shipped suit: the first call throws
///   `std::bad_optional_access`. Thread safe, deterministic.
[[nodiscard]] std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit);

}  // namespace unbound::render
