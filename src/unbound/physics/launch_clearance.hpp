/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// A round whose straight path from its shooter's body to its launch point is blocked starts on the
// body instead, so a gun held through a wall cannot launch inside or past it.

#include <span>

#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief How far (mm) a launch hop's swept end may lie from its contact-free reference end and
///   still count as clear, and how close to the launch point the hops must come: 5.
inline constexpr double k_launch_clear_tolerance_mm = 5.0;

/// \brief The most hops `clearLaunchStart` takes toward a launch point: 8. A heavy-drag round
///   (a thrown mine) needs several, because its contact-free flight stops short of the point.
inline constexpr int k_launch_clear_max_hops = 8;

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

/// \brief `round` as it enters the world: unchanged when its straight path from
///   `launchSafePoint(author, round.live.position)` to `round.live.position` is clear for it,
///   else with `live.position` and `live.prev_position` both set to that safe point and every
///   other field unchanged.
/// \pre `round` is fresh from `spawnFromBasis` (`position == prev_position`, motion `k_free`,
///   no `left_map_at`); `author` is `round.spawn.owner`'s state produced at
///   `round.spawn.spawn_timestamp`: the state step() produced this tick, or for a late round the
///   author's entry in a past world stepWorld was given (see stepWorld's late judgement).
/// \detail Clear is decided by hops from `p = safe point` toward `origin = round.live.position`,
///   at most `k_launch_clear_max_hops`. Before each hop: `p` within
///   `k_launch_clear_tolerance_mm` of `origin` means clear. A hop takes a copy of `round` at `p`
///   (`position` and `prev_position`), `left_map_at` empty, velocity `(origin - p) /
///   k_physics_tick` rounded per axis to whole mm/s, and steps it once with
///   `stepProjectile(copy, map, round.spawn.spawn_timestamp, freeHeading(), solids)` (swept end);
///   the same copy with `left_map_at = round.spawn.spawn_timestamp`, stepped the same way, is the
///   contact-free reference end (gravity and drag only). Swept and reference ends farther apart
///   than `k_launch_clear_tolerance_mm`: blocked. Else `p` = swept end and the next hop follows.
///   After the last hop without reaching `origin`: clear.
///   So whatever stops a round of this weapon in flight (terrain and layer faces, region walls,
///   pinches, map structures, deployables in `solids`) blocks the launch, for every weapon's
///   gravity and drag; the map edge does not. The session's movement constraint plays no part
///   (the check is in full 3D, a clamped session's off-slice muzzle included). The copy's
///   despawn, bounce or stick flags never reach the result. Pure; deterministic.
[[nodiscard]] ProjectileState clearLaunchStart(ProjectileState round, PlayerState const& author,
                                               GameMap const& map, SolidSet solids);

}  // namespace unbound
