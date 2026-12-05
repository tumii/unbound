/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent.hpp"

// The cover test every melee hit passes: a clear line from the attacker's left shoulder to the
// target's body.
namespace unbound {

/// \brief Spacing of the solid samples along a melee line (25 mm; below the thinnest shipped
///   map structure, 28 mm).
inline constexpr double k_melee_line_step_mm = 25.0;

/// \brief Whether `attacker`'s melee reaches `target` without terrain, a region solid or a map
///   structure in between.
/// \pre Both suits valid; `attacker` and `target` are different agents.
/// \detail In double millimetres. The origin `o` is `speedLanceAxis(attacker).butt`
///   (kinematics/speed_lance.hpp, the committed look), pulled onto the attacker's capsule when it
///   lies outside it: with `a` the nearest point of the attacker's core segment (the vertical
///   from feet + radius to feet + radius + segment length) and `r_a` its capsule radius, `o`
///   moves to `a + (o - a) * (r_a - 1) / |o - a|` whenever `|o - a| > r_a - 1`. With `q` the
///   nearest point of `target`'s core segment to `o`, `r_t` its radius and `d = |o - q|`:
///   `d <= r_t` (the origin inside the target) is clear; otherwise the result is
///   `!clearanceAlong(map, o, (q - o) / d, d - r_t, k_melee_line_step_mm, 0).hit`
///   (world/jet_clearance.hpp): solid columns and map structures block, deployables, agents,
///   flags and rounds never do. When `d - r_t` is below the step only `o` itself is sampled. A
///   solid thinner than the step can be missed; none is shipped. Pure; safe from several threads.
[[nodiscard]] bool meleeLineClear(GameMap const& map, PlayerState const& attacker,
                                  PlayerState const& target);

}  // namespace unbound
