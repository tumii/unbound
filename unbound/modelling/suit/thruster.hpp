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
///   `k_main_upper_outer` flat up-outward of the upper pair (heavy). `k_shoulder` over and behind
///   the shoulders; `k_hip` at waist height inward of the shoulders (heavy); `k_ankle_outer`
///   backward-outward of the ankle (medium, heavy), `k_ankle_inner` its twin on the inner side
///   (heavy).
enum class ThrusterRole : U8 {
    k_main_lower,
    k_main_upper,
    k_main_lower_outer,
    k_main_upper_outer,
    k_shoulder,
    k_hip,
    k_ankle_outer,
    k_ankle_inner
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

/// \brief A pod's glowing cut-out as shares of its ball radius `r`, in the pod frame (`+z` the
///   exhaust, origin the ball centre): the cut-out's flat floor is the disc of radius
///   `k_pod_outlet_radius_share * r` about `(0, 0, k_pod_outlet_depth_share * r)`; its wall is the
///   cylinder of that radius from the floor up to where it meets the ball (`z = 0.8 r`, since
///   `0.6^2 + 0.8^2 = 1`). The flame leaves the floor at the floor's radius. Read by
///   render/suit_mesh.hpp (`buildThrusterPod`, `thrusterPodOutlet`) and
///   animation/thruster_firing.hpp (`thrusterFlameRadiusMm`, `exhaustClearsBody`).
inline constexpr double k_pod_outlet_radius_share = 0.6;
inline constexpr double k_pod_outlet_depth_share = 0.55;

}  // namespace modelling
}  // namespace unbound
