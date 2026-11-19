#pragma once

// A round whose straight path from its shooter's body to its launch point is blocked starts on the
// body instead, so a gun held through a wall cannot launch past or inside it.

#include <span>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief How far (mm) the one-tick launch sweep may end from the launch point and still count as
///   clear: 5. Gravity and drag move a clear sweep by about 1 mm; a blocked one stops at the
///   blocking face, hundreds of mm short.
inline constexpr double k_launch_clear_tolerance_mm = 5.0;

/// \brief The point on `author`'s capsule axis a launch from `origin` is checked from: with
///   `f = author.live.body.prev_position` (the tick-start feet), `r` and `h` the radius and height
///   of `suitCapsule(author.spawn.suit_type)`: `(f.x, f.y, clamp(origin.z, f.z + r, f.z + h - r))`,
///   rounded to whole mm.
/// \pre `author.spawn.suit_type` valid.
/// \detail Reads only the tick-start feet and the suit. An origin above the capsule's axis top
///   (a throw origin over the head) gives the axis top; one below the axis bottom gives the axis
///   bottom. Pure.
[[nodiscard]] Vec3Point<ExactLength> launchSafePoint(PlayerState const& author,
                                                     Vec3Point<ExactLength> origin);

/// \brief `round` as it enters the world: unchanged when the straight path from
///   `launchSafePoint(author, round.live.position)` to `round.live.position` is clear for it,
///   else with `live.position` and `live.prev_position` both set to that safe point and every
///   other field unchanged.
/// \pre `round` is fresh from `spawnFromBasis` (`position == prev_position`, motion `k_free`);
///   `author` is the state step() produced this tick for `round.spawn.owner`.
/// \detail Clear means: a copy of `round` placed at the safe point, with velocity
///   `(origin - safe) / k_physics_tick` rounded per axis to whole mm/s, stepped once by
///   `stepProjectile(copy, map, round.spawn.spawn_timestamp, constraint, solids)` (no rubber
///   patches), ends with its `live.position` within `k_launch_clear_tolerance_mm` of the origin.
///   So whatever stops a round of this weapon in flight (terrain and layer faces, region walls,
///   pinches, map structures, deployables in `solids`) blocks the launch. The map edge does not.
///   A safe point equal to the origin is clear without a step. The copy's despawn, bounce or
///   stick flags never reach the result. Pure; deterministic.
[[nodiscard]] ProjectileState clearLaunchStart(ProjectileState round, PlayerState const& author,
                                               GameMap const& map,
                                               std::span<StructurePrimitive const> solids,
                                               MovementConstraint const& constraint);

}  // namespace unbound
