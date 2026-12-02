/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <unordered_map>

// Per-agent session stats as pure data.
namespace unbound {

/// \brief Per-agent session stats, accumulated AUTHORITATIVELY (server-only) from stepWorld's
///   event stream plus top-speed sampling (rules/stats.hpp's foldStepStats).
/// \detail Keyed by the stable agent id, so they persist across death/respawn (resetAgent keeps
///   the id). NOT part of WorldState / snapshots -- broadcast separately for the client
///   scoreboard. `captures`/`returns` come from the flag event stream: a `FlagEvent::k_captured`
///   credits its `agent` with a capture; a `FlagEvent::k_returned` credits its `agent` (any id, 0
///   included) with a return unless its `origin` is k_timer; a timed return credits nobody.
///   `midairs` counts midair contacts, credited to source_owner: +1 per DamageEvent of the tick
///   with `midair` and source k_projectile, and +1 per one with `midair` and source k_explosion for
///   which the tick holds no `midair` k_projectile DamageEvent with the same source_owner and
///   target_agent (a contact blast carries the hit alone only when the direct contact dealt
///   nothing). `damage_dealt` counts damage to OTHER agents only (self-damage excluded).
struct PlayerStats {
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;
    std::int32_t top_speed_mm_s = 0;
    std::int64_t captures = 0;
    std::int64_t returns = 0;
    std::int64_t midairs = 0;
    [[nodiscard]] bool operator==(PlayerStats const&) const = default;
};

/// \brief Stats rows by stable agent id.
using StatsTable = std::unordered_map<std::uint64_t, PlayerStats>;

}  // namespace unbound
