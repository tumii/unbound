/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/view_cull.hpp"

// Whole-agent view culling for the 3D render path: one reach bound around an agent's capsule
// centre and the outside-the-view test the backend uses to skip posing and recording an agent.
// Pure, header-only; world distances in millimetres.

namespace unbound::render3d {

/// \brief How far from its capsule centre anything drawn as part of an agent can reach, in mm:
///   the body in any pose and lean, its hands, guns, carrier arms, thruster pods and flames, the
///   speed lance, the buckler's emitter and dome, the ski disc, the shield, overcharge and
///   spawn shells, held items and the melee trail. Not covered: the grapple line (it runs to the
///   hook) and the contact shadow (up to `k_contact_shadow_range_mm` below the feet).
inline constexpr double k_agent_draw_reach_mm = 7000.0;

/// \brief Whether nothing an agent draws within `k_agent_draw_reach_mm` of `capsule_center_mm`
///   can be inside `frustum`: `sphereOutside(frustum, capsule_center_mm, k_agent_draw_reach_mm)`.
/// \detail `capsule_center_mm` is the agent's feet (world mm) raised by half its capsule height.
///   True only when the whole sphere is on the outer side of one plane, so an agent whose sphere
///   touches or crosses the view volume is never reported outside; false for a default
///   `ViewFrustum` and for a NaN centre. The 3D backend skips an agent this reports outside,
///   except for its grapple line and its contact shadow.
[[nodiscard]] inline bool agentOutsideView(ViewFrustum const& frustum,
                                           Vec3 const& capsule_center_mm) {
    return sphereOutside(frustum, capsule_center_mm, k_agent_draw_reach_mm);
}

}  // namespace unbound::render3d
