/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// Data leaf: one suit thruster orb and the sizes every orb shares. The placement rules are in
// thruster_placement.hpp, the per-suit table in suit_geometry.hpp, the forbidden jet directions per
// role in thruster_field.hpp; the firing rule (`thrusterFiring`) is presentation and lives in
// animation/thruster_firing.hpp.
namespace unbound {
inline namespace modelling {

/// \brief The side of the suit's mirror plane a thruster sits on: in a suit's table
///   (`suitThrusters`) `k_left` has `center.right < 0` and `k_right` has `center.right > 0`. The
///   zero entries past a table's used count (`ThrusterGeometry{}`) carry `k_left` with
///   `center.right == 0`.
enum class ThrusterSide : U8 { k_left, k_right };

/// \brief What a thruster orb is; it sets the orb's field of fire (`thrusterForbiddenMask`,
///   thruster_field.hpp), its carrying bone (`thrusterBone`) and its placement rule
///   (`derivedThrusterLayout`, thruster_placement.hpp). Bottom row of mains at the lower back:
///   `k_main_lower` (inner pair, every suit), `k_main_lower_outer` (outer pair, heavy);
///   `k_main_upper` up and out of the outermost bottom-row pair (medium, heavy); `k_main_rear`
///   behind and above the bottom row, between its two pairs (heavy); `k_shoulder` behind and beside
///   the shoulders, above the joint; `k_waist` beside the waist above the mains (heavy);
///   `k_heel_outer`: set into the boot at the heel's rear, bottom, outer corner (medium, heavy);
///   `k_heel_inner`: at the heel's rear, bottom, inner corner (heavy). Heel orbs have no trunk and
///   turn in place.
enum class ThrusterRole : U8 {
    k_main_lower,
    k_main_upper,
    k_main_lower_outer,
    k_main_rear,
    k_shoulder,
    k_waist,
    k_heel_outer,
    k_heel_inner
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

/// \brief The ball radius of every thruster orb on every suit (Ø80); its exhaust (dish rim and
///   flame outlet) has radius `k_pod_outlet_radius_share * k_thruster_pod_radius` = half of it.
inline constexpr MilliMeterI32 k_thruster_pod_radius = 40 * mm;

/// \brief The clearance (mm) an exhaust column keeps beyond its own radius from every obstacle.
inline constexpr MilliMeterI32 k_thruster_exhaust_margin = 5 * mm;

/// \brief Extra clearance (mm) every placement rule keeps beyond the exhaust checks, so no
///   rule-placed orb meets a check at equality (engineering).
inline constexpr MilliMeterI32 k_thruster_layout_slack = 5 * mm;

/// \brief The flame length every exhaust check sweeps (render draws flames this long).
inline constexpr MilliMeterI32 k_thruster_flame_length = 3000 * mm;

/// \brief A stalk's radius as a share of the orb radius (the exhaust radius).
inline constexpr double k_thruster_stalk_radius_share = 0.5;

/// \brief An orb's glowing cut-out as shares of its ball radius `r`, in the orb frame (`+z` the
///   exhaust, origin the ball centre): the rim is the circle of radius `k_pod_outlet_radius_share *
///   r` on the ball, and the deepest point of the spherical dish, where the flame leaves at the
///   rim's radius, is `(0, 0, k_pod_outlet_depth_share * r)` (the outlet). Read by
///   render/suit_mesh.hpp (`buildThrusterOrb`, `thrusterPodOutlet`) and
///   animation/thruster_firing.hpp (`thrusterFlameRadiusMm`, `flameObstaclePart`,
///   `flameClearsOrb`).
inline constexpr double k_pod_outlet_radius_share = 0.5;
inline constexpr double k_pod_outlet_depth_share = 0.55;

/// \brief The orb's cut-out rim height (share of the ball radius `r`): the rim circle of radius
///   `k_pod_outlet_radius_share * r` lies on the ball at `z = k_pod_rim_height_share * r`
///   (`sqrt(1 - 0.5²)`; static_asserted: the two squares sum to 1 within 1e-12).
inline constexpr double k_pod_rim_height_share = 0.8660254037844386;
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
