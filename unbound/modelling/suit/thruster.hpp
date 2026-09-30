#pragma once

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// Data leaf: one suit thruster. The per-suit table is in suit_geometry.hpp; the firing rule
// (`thrusterFires`) is presentation and lives in animation/thruster_firing.hpp.
namespace unbound {
inline namespace modelling {

/// \brief Which world-space axis, if any, can turn a thruster off for a given world thrust
///   direction: `k_none` never turns off (the back thruster), `k_left`/`k_right` are the shoulder
///   pair's own mounted side, `k_down` is a boot.
enum class ThrusterSide : U8 { k_none, k_left, k_right, k_down };

/// \brief One thruster: `center` in the body frame (origin at the feet; `right`/`forward` along
///   the horizontal heading, `up` world up), sphere `radius`, `flames` drawn while it fires,
///   `side` for `thrusterFires` (animation/thruster_firing.hpp).
struct ThrusterGeometry {
    FrameOffsetMm center;
    MilliMeterI32 radius;
    U8 flames;
    ThrusterSide side;
};

}  // namespace modelling
}  // namespace unbound
