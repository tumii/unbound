/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

// The hover mine's two-disc pose: pure function of (snapshot time, entity id), so a joined client
// and the host draw the exact same figure for the exact same snapshot -- no per-frame accumulated
// spin state, like render/disc_pose.hpp's DiscPose. Unlike that leaf, this one depends on nothing
// but the standard library (no physics::ProjectileState/ DeployableState) so both render backends
// can derive whatever geometry they each need (3D: two rotated cylinder axes; 2D: a single spin-cue
// line) from the same two angles without this header knowing which caller it is.
namespace unbound::render {

/// \brief Orientation of the hover mine's two discs at a sim time: `horizontal_pitch_rad` tilts
///   the disc whose rest plane is the ground plane (about world +y); `vertical_yaw_rad` spins the
///   disc standing upright (about world +z). Both always in `[0, 2*pi)`.
struct HoverMinePose {
    double horizontal_pitch_rad = 0.0;
    double vertical_yaw_rad = 0.0;
};

/// \brief One full turn every 2s for the horizontal disc's tilt -- engineering choice, slow enough
///   to read at 30m and co-prime-ish with `k_hover_mine_yaw_period_ns` so the two-disc figure never
///   visibly repeats.
inline constexpr std::int64_t k_hover_mine_pitch_period_ns = 2'000'000'000;
/// \brief One full turn every 1.2s for the vertical disc's spin -- see
///   `k_hover_mine_pitch_period_ns`.
inline constexpr std::int64_t k_hover_mine_yaw_period_ns = 1'200'000'000;

/// \brief Both discs' pose at sim time `t_ns` for the mine/grenade `id`.
/// \detail Each angle is `2*pi * ((t_ns + phase) mod period) / period`, with its own period
///   (`k_hover_mine_pitch_period_ns` for `horizontal_pitch_rad`, `k_hover_mine_yaw_period_ns` for
///   `vertical_yaw_rad`) and `phase = (id * 0x9E3779B97F4A7C15) mod period` (Fibonacci hashing) --
///   a per-id offset so neighbouring mines are never in lockstep. Pure: the same `(t_ns, id)`
///   always returns the same angles, so a joined client and the host draw the identical figure for
///   the identical snapshot; never throws. `t_ns < 0` is treated as `t_ns == 0`. Both returned
///   angles land in `[0, 2*pi)`; `hoverMinePose(t, id)` and `hoverMinePose(t + period, id)` return
///   the same angle for the disc whose own period that is (exactly, integer arithmetic under the
///   hood).
/// \todo ISSUE 26-09-19-00 Fix hover mine readability and animation
[[nodiscard]] HoverMinePose hoverMinePose(std::int64_t t_ns, std::uint64_t id);

}  // namespace unbound::render
