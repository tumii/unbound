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

/// \brief What a thruster is, which sets where it sits (`derivedThrusters`) and where it may
///   aim (`thrusterAim`, animation/thruster_firing.hpp): a main on the pack's bottom; a
///   shoulder pod on the pack's top outer edge (light, medium); the heavy's top and flank
///   shoulder pods diagonally over the pack's top corner; a boot pod on the shin's rear or
///   on the outer ankle.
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

}  // namespace modelling
}  // namespace unbound
