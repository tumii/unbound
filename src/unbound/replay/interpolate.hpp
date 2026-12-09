/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/state/world.hpp"

namespace unbound::replay {

/// \brief The world between two recorded worlds `a` and `b` at fraction `f`. Pure.
/// \detail `f <= 0` returns `a` exactly and `f >= 1` returns `b` exactly. Otherwise the result is
///   `a` with:
///   - `tick` = a.tick + f * (b.tick - a.tick), rounded to the ns, when b.tick > a.tick; a.tick
///     otherwise (a world reset lies between them).
///   - For every agent whose `agent_id` is in both: `body.position` linear, rounded to the mm
///     (common/interp.hpp's lerpPoint); `body.velocity` linear, rounded to the mm/s;
///     `look.view_yaw` along the shorter arc of its u16 circle (a difference of exactly half the
///     circle goes the increasing way), rounded to the unit and wrapped; `look.view_pitch` linear,
///     rounded; `look.aim_target` linear (rounded to the mm) when both are set, else a's.
///   - For every projectile whose `id` is in both: `position` linear (rounded to the mm) and
///     `velocity` linear (rounded to the mm/s).
///   - For every flag index present in both where neither flag is `k_carried`: `position` linear,
///     rounded to the mm.
///   Agents and projectiles only in `a` are kept unchanged; agents only in `b` are absent. A
///   projectile only in `b` is absent, except when b.tick > a.tick, it is `k_free`, its weapon is
///   not a beam kind (`isBeamProjectile(weapon::projectile(weapon))`) and its `spawn_timestamp`
///   is at or before the result's tick: then it is appended after a's projectiles (in b's order)
///   as b's copy with `position` = b's position minus b's velocity times (b.tick - result tick),
///   each axis rounded to the mm, and `prev_position` = that position.
///   Every other field of the result, `prev_position` of a projectile in both included, is a's;
///   an appended b-only projectile carries b's fields except the two above.
// ISSUE 26-12-06-17 a respawning agent is drawn travelling from its corpse; the dropped flag
// vanishes
[[nodiscard]] WorldState interpolateWorld(WorldState const& a, WorldState const& b, double f);

}  // namespace unbound::replay
