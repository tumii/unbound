/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// ISSUE 26-12-17-07 No promise bounds how far the legs are down at touchdown

#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent.hpp"

// Whether a flying suit is about to meet a surface, so its legs come down for the landing (the
// leg swing's `LegSwingInput::near_surface`). Pure pose math for the 3D backend.
namespace unbound::render {

/// \brief How far below the feet a surface counts as near (mm).
inline constexpr double k_landing_below_range_mm = 1500.0;
/// \brief How far ahead in time along the flight path a surface counts as near (seconds).
inline constexpr double k_landing_horizon_s = 0.4;
/// \brief The longest cast along the flight path (mm), whatever the speed.
inline constexpr double k_landing_ahead_cap_mm = 20000.0;
/// \brief The march step of both casts (mm).
inline constexpr double k_landing_step_mm = 100.0;

/// \brief Whether solid lies close below or ahead of `state`'s feet.
/// \pre `state.spawn.suit_type` valid.
/// \detail With the feet `F = state.live.body.position` (whole mm) and `v =
///   state.live.body.velocity` (mm/s): true iff `clearanceAlong(map, F, (0, 0, -1),
///   k_landing_below_range_mm, k_landing_step_mm, 0).hit`, or `|v| > 0` and `clearanceAlong(map,
///   F, v / |v|, min(|v| * k_landing_horizon_s, k_landing_ahead_cap_mm), k_landing_step_mm,
///   0).hit` (world/jet_clearance.hpp: terrain and structures; a solid thinner than the step may
///   be missed). So a suit standing on the ground, within 1.5 m above it, or whose flight reaches
///   a surface within 0.4 s (at most 20 m out) is near; a suit high in open air is not, whatever
///   its speed. Depends on `state` only through position and velocity. Pure; safe from any thread.
[[nodiscard]] bool landingApproach(PlayerState const& state, GameMap const& map);

}  // namespace unbound::render
