/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"

// The cover test every flag touch passes: a clear line from the agent's body to the flag pole.
namespace unbound {

/// \brief Spacing of the solid samples along a flag line: k_melee_line_step_mm's value (25 mm,
///   below the thinnest shipped map structure, 28 mm).
inline constexpr double k_flag_line_step_mm = 25.0;

/// \brief How far above the flag's base the pole segment of a flag line starts (100 mm), so a
///   flag resting on a surface never reads that surface as cover.
inline constexpr double k_flag_line_base_lift_mm = 100.0;

/// \brief Whether `agent` reaches a flag whose pole base is at `flag_base` without terrain, a
///   region solid or a map structure in between.
/// \pre The agent's suit is valid; every layer height of `map` is finite.
/// \detail In double millimetres. With `r` and `s` the radius and segment length of
///   suitCapsule(agent.spawn.suit_type) and `f` = agent.live.body.position (the feet), the agent's
///   core is the vertical segment at f.x, f.y from f.z + r to f.z + r + s. The pole is the vertical
///   segment at flag_base.x, flag_base.y from flag_base.z + k_flag_line_base_lift_mm to
///   flag_base.z + k_flag_pole_height_mm. The line runs from the core point `o` to the pole point
///   `q`: core top to pole bottom when the core lies wholly below the pole; core bottom to pole
///   top when it lies wholly above; otherwise both at the middle height of the two segments'
///   z overlap (a horizontal line). With d = |q - o|: d < 1 mm is clear; otherwise the result is
///   `!clearanceAlong(map, o, (q - o) / d, d, k_flag_line_step_mm, 0).hit`. Solid columns and map
///   structures block; agents, deployables, flags and rounds never do (they are not in the map).
///   A solid thinner than the step can be missed; none is shipped. Pure; safe from several
///   threads.
[[nodiscard]] bool flagLineClear(GameMap const& map, PlayerState const& agent,
                                 Vec3Point<ExactLength> const& flag_base);

}  // namespace unbound
