/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <vector>

#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"

// The fading trail of slabs a melee swing leaves behind, pure and SDL-free: a function of state
// alone (like animation/weapon_motion.hpp's meleeBladeReachPose it draws from), so a joined client
// draws a remote swing's trail identically.
namespace unbound::render {

/// \brief One trail slab: a thin translucent box along the blade's radial span at an earlier yaw
///   of the current swing, with its fade alpha.
struct MeleeTrailSlab {
    unbound::WeaponBoxPose pose;
    float alpha = 0.0f;
};

/// \brief The fading trail of `state`'s melee swing, per the "Melee swing" section: empty when
///   `meleeSwingProgress(state)` is `nullopt` or the arc's progress `a =
///   meleeArcProgress(q)` is 0 (no swing, or the left hand still grabbing the grip); otherwise up
///   to `N = k_melee_trail_segment_count` slabs at the arc's progress `a_i = a * i / N`, `i =
///   1..N`, each `meleeBladeReachPose(state, a_i)` with `half_extents.x =
///   k_melee_trail_half_thickness_mm`, alpha `k_melee_trail_alpha * max(0, 1 - age /
///   k_melee_trail_window_ns)`, `age = (a - a_i) * swing * (1 - k_melee_grab_end) + max(0, elapsed
///   - swing)` (`swing`/`elapsed` from `meleeOf` of the melee slot's weapon; `swing * (1 -
///   k_melee_grab_end)` the arc's duration). Slabs whose alpha would be 0 are omitted. Alphas are
///   non-increasing from the newest slab (`i = N`) to the oldest (`i = 1`).
/// \todo ISSUE 26-09-20-00 Fix melee trail colour, shape and timing
/// \todo ISSUE 26-09-20-11 Melee blade art and hand/latch issues
[[nodiscard]] std::vector<MeleeTrailSlab> buildMeleeTrail(unbound::PlayerState const& state);

}  // namespace unbound::render
