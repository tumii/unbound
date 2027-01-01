/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <span>

#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/stats.hpp"

namespace unbound {

/// \brief Adds `from` into `into`: kills, deaths, damage_dealt, damage_taken, captures, returns
///   and midairs add; top_speed_mm_s becomes the larger of the two. Pure.
void foldStats(PlayerStats& into, PlayerStats const& from);

/// \brief Accumulates one step's stats into `stats`, in place.
/// \detail For each DamageEvent: target_agent's damage_taken += amount; source_owner's
///   damage_dealt += amount unless source_owner == target_agent. Midairs, credited to
///   source_owner: +1 per DamageEvent with `midair` and source k_projectile; +1 per one with
///   `midair` and source k_explosion when `events.damage` holds no `midair` k_projectile
///   DamageEvent with the same source_owner and target_agent; a non-midair event or another
///   source credits none. Per DeathEvent: victim's deaths += 1; killer's kills += 1 unless
///   killer == victim. Per FlagEvent: k_captured credits `agent` a capture; a k_returned adds 1 to
///   `returns` of its agent (any id, 0 included) unless its origin is k_timer (a timed return
///   names no id, so it creates no row); other kinds credit nothing. A flag event with a
///   `zone_index` (other than k_flag_no_zone) credits nothing and creates no row. Then for every
///   agent in `agents`: top_speed_mm_s = max(row, llround(|velocity| in mm/s)). A row is created
///   the first time any of these names an id (in that order: damage, midairs, deaths, flags,
///   speed), so every agent in `agents` has a row afterwards; rows not named are untouched.
void foldStepStats(StatsTable& stats, WorldStepEvents const& events,
                   std::span<PlayerState const> agents);

}  // namespace unbound
