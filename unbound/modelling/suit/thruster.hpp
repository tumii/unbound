#pragma once

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// Data leaf: one suit thruster orb. The per-suit table is in suit_geometry.hpp, the forbidden jet
// directions per role in thruster_field.hpp; the firing rule (`thrusterFiring`) is presentation and
// lives in animation/thruster_firing.hpp.
namespace unbound {
inline namespace modelling {

/// \brief The side of the suit's mirror plane a thruster sits on: in a suit's table
///   (`suitThrusters`) `k_left` has `center.right < 0` and `k_right` has `center.right > 0`. The
///   zero entries past a table's used count (`ThrusterGeometry{}`) carry `k_left` with
///   `center.right == 0`.
enum class ThrusterSide : U8 { k_left, k_right };

/// \brief What a thruster orb is; it sets the orb's forbidden jet directions
///   (`thrusterForbiddenMask`, thruster_field.hpp) and its carrying bone (`thrusterBone`). Mains
///   sit behind the lower back: `k_main_lower` the inner pair (every suit), `k_main_upper` steep
///   up-outward of it (medium, heavy), `k_main_lower_outer` flat up-outward of the lower pair and
///   `k_main_rear` flat up-outward of the upper pair (heavy). `k_shoulder` over and behind
///   the shoulders; `k_waist` at waist height inward of the shoulders (heavy); `k_foot_rear`
///   behind the shin at the ankle (medium, heavy), `k_foot_outer` its twin on the inner side
///   (heavy).
enum class ThrusterRole : U8 {
    k_main_lower,
    k_main_upper,
    k_main_lower_outer,
    k_main_rear,
    k_shoulder,
    k_waist,
    k_foot_rear,
    k_foot_outer
};

/// \brief One thruster orb: `center` in the body frame (origin at the feet; `right`/`forward`
///   along the horizontal heading, `up` world up), ball `radius`, `side`, `role`. Every orb
///   draws at most one flame.
struct ThrusterGeometry {
    FrameOffsetMm center;
    MilliMeterI32 radius;
    ThrusterSide side;
    ThrusterRole role;
    constexpr bool operator==(ThrusterGeometry const&) const = default;
};

/// \brief A stalk's radius as a share of the orb radius (the exhaust radius).
inline constexpr double k_thruster_stalk_radius_share = 0.5;

/// \brief An orb's glowing cut-out as shares of its ball radius `r`, in the orb frame (`+z` the
///   exhaust, origin the ball centre): the rim is the circle of radius `k_pod_outlet_radius_share *
///   r` on the ball, and the deepest point of the spherical dish, where the flame leaves at the
///   rim's radius, is `(0, 0, k_pod_outlet_depth_share * r)` (the outlet). Read by
///   render/suit_mesh.hpp (`buildThrusterOrb`, `thrusterPodOutlet`) and
///   animation/thruster_firing.hpp (`thrusterFlameRadiusMm`, `flameObstaclePart`,
///   `flameClearsOrb`).
inline constexpr double k_pod_outlet_radius_share = 0.6;
inline constexpr double k_pod_outlet_depth_share = 0.55;

/// \brief The orb's cut-out rim height (share of the ball radius `r`): the rim circle of radius
///   `k_pod_outlet_radius_share * r` lies on the ball at `z = k_pod_rim_height_share * r`
///   (static_asserted: the two squares sum to 1 within 1e-12).
inline constexpr double k_pod_rim_height_share = 0.8;
static_assert((k_pod_outlet_radius_share * k_pod_outlet_radius_share) +
                          (k_pod_rim_height_share * k_pod_rim_height_share) - 1.0 <
                      1e-12 &&
                  1.0 - (k_pod_outlet_radius_share * k_pod_outlet_radius_share) -
                          (k_pod_rim_height_share * k_pod_rim_height_share) <
                      1e-12,
              "the rim lies on the ball");

/// \brief The cut sphere's centre height and radius (shares of `r`): the sphere through the rim
///   whose lowest point is the outlet floor `(0, 0, k_pod_outlet_depth_share * r)`;
///   `(1 - p²) / (2 (h - p))` and that minus `p`, with `p = k_pod_outlet_depth_share`,
///   `h = k_pod_rim_height_share`.
inline constexpr double k_pod_cut_center_share =
    (1.0 - (k_pod_outlet_depth_share * k_pod_outlet_depth_share)) /
    (2.0 * (k_pod_rim_height_share - k_pod_outlet_depth_share));
inline constexpr double k_pod_cut_radius_share = k_pod_cut_center_share - k_pod_outlet_depth_share;

}  // namespace modelling
}  // namespace unbound
