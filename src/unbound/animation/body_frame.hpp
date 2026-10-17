#pragma once

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The body frame's one mapping to world space: an integer body-frame offset of //unbound/modelling
// placed at a player's feet along the horizontal heading. Shared by the weapon, arm, thruster and
// body poses.
namespace unbound {
namespace detail {

/// \brief `feet + heading.right * o.right + heading.horizontal * o.forward + world_up * o.up`
///   for `o` in the body frame (origin at the feet, `state.live.body.position`; `right`/`forward`
///   along the horizontal heading, `up` world up). Independent of pitch. Shared with arm_pose.hpp,
///   body_pose.hpp and the thruster drawing.
[[nodiscard]] inline Vec3<Length> bodyPoint(PlayerState const& state, HeadingBasis const& heading,
                                            FrameOffsetMm o) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    return feet + heading.right * MilliMeterF64{o.right} +
           heading.horizontal * MilliMeterF64{o.forward} + world_up * MilliMeterF64{o.up};
}

}  // namespace detail
}  // namespace unbound
