#pragma once

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// Data leaf: one suit thruster pod. The per-suit table is in suit_geometry.hpp; the aim rule
// (`thrusterAim`) is presentation and lives in animation/thruster_firing.hpp.
namespace unbound {
inline namespace modelling {

/// \brief The side of the suit's mirror plane a thruster sits on: in a suit's table
/// (`suitThrusters`)
///   `k_left` has `center.right < 0` and `k_right` has `center.right > 0`. The zero entries past a
///   table's used count (`ThrusterGeometry{}`) carry `k_left` with `center.right == 0`.
enum class ThrusterSide : U8 { k_left, k_right };

/// \brief What a thruster is, which sets where it sits (`derivedThrusters`) and its rest axis
///   (`thrusterIdleAxis`, animation/thruster_firing.hpp): a main on the pack's bottom; a
///   shoulder pod outboard of the pack's top corner (light, medium); the heavy's top pod over the
///   pack's top corner and its flank pod outboard of it; a boot pod on the shin's rear or on the
///   outer ankle.
enum class ThrusterRole : U8 {
    k_main,
    k_shoulder,
    k_shoulder_top,
    k_shoulder_flank,
    k_boot_shin,
    k_boot_ankle
};

/// \brief One thruster pod: `center` in the body frame (origin at the feet; `right`/`forward`
///   along the horizontal heading, `up` world up), ball `radius`, `side`, `role`. Every pod
///   draws one flame.
struct ThrusterGeometry {
    FrameOffsetMm center;
    MilliMeterI32 radius;
    ThrusterSide side;
    ThrusterRole role;
    constexpr bool operator==(ThrusterGeometry const&) const = default;
};

/// \brief A pod's glowing cut-out as shares of its ball radius `r`, in the pod frame (`+z` the
///   exhaust, origin the ball centre): the cut-out's flat floor is the disc of radius
///   `k_pod_outlet_radius_share * r` about `(0, 0, k_pod_outlet_depth_share * r)`; its wall is the
///   cylinder of that radius from the floor up to where it meets the ball (`z = 0.8 r`, since
///   `0.6^2 + 0.8^2 = 1`). The flame leaves the floor at the floor's radius. Read by
///   render/suit_mesh.hpp (`buildThrusterPod`, `thrusterPodOutlet`) and
///   animation/thruster_firing.hpp (`thrusterFlameRadiusMm`, `exhaustClearsBody`).
inline constexpr double k_pod_outlet_radius_share = 0.6;
inline constexpr double k_pod_outlet_depth_share = 0.55;
/// \brief A pod's socket cup: the spherical shell about the pod centre between
///   `k_pod_cup_inner_share * r` and `k_pod_cup_outer_share * r`, over the polar cap of half angle
///   `k_pod_cup_half_angle` about the direction opposite the pod's idle axis (`thrusterIdleAxis`).
inline constexpr double k_pod_cup_inner_share = 1.05;
inline constexpr double k_pod_cup_outer_share = 1.2;
inline constexpr DegreeI32 k_pod_cup_half_angle = 45 * deg;

/// \brief A pod's housing (PLAN-thruster-housings; animation/thruster_housing.hpp
///   `thrusterHousingDistance`), as shares of the pod's ball radius `r`. The recess: the ball of
///   radius `k_housing_recess_share * r` about the pod centre that every housing leaves empty (the
///   gap between orb and housing).
inline constexpr double k_housing_recess_share = 1.05;
/// \brief An embedded pod's collar radius (share of `r`) about its housing axis; the lip ring is
///   `(k_housing_collar_share - 1) * r` wide around the half-sunk orb.
inline constexpr double k_housing_collar_share = 1.5;
/// \brief How deep (share of `r`) an embedded pod's collar reaches behind its lip plane (the
///   plane through the pod centre normal to the housing axis), enclosing the recess with a wall.
inline constexpr double k_housing_collar_depth_share = 1.3;
/// \brief The radius (share of `r`) of the bridge capsule from an embedded pod whose centre lies
///   outside its mount part into that part.
inline constexpr double k_housing_bridge_share = 0.9;
/// \brief How far (share of `r`) a bridge reaches past the mount part's surface into the part.
inline constexpr double k_housing_mount_overlap_share = 0.3;
/// \brief The width (share of `r`) of the smooth union that fuses neighbouring housings (the
///   mains' collars into one pan).
inline constexpr double k_housing_blend_share = 0.25;
/// \brief A holder pod's yoke: each boss centre lies this far (share of `r`) from the pod centre
///   along the pivot axis, body forward.
inline constexpr double k_yoke_reach_share = 1.15;
/// \brief A yoke boss's radius (share of `r`).
inline constexpr double k_yoke_boss_share = 0.35;
/// \brief The radius (share of `r`) of a yoke's two arms and its base bar.
inline constexpr double k_yoke_arm_share = 0.3;
/// \brief How far (share of `r`) the yoke's base lies behind the bosses, against the pod's idle
///   axis (inside the pack).
inline constexpr double k_yoke_base_share = 1.2;
/// \brief The angular half width of a yoke's base seen from the pod centre about the direction
///   opposite the idle axis (engineering: `atan(1.15 / 1.2)` plus the arm).
inline constexpr DegreeI32 k_yoke_base_half_angle = 45 * deg;

}  // namespace modelling
}  // namespace unbound
