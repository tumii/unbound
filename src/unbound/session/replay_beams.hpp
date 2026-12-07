/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <set>
#include <span>
#include <unordered_map>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief How far ahead of the playback position SpoolPublisher reads a replay's game events to
///   rebuild beam rounds (1 s): more than a client recording's input lead plus round trip, the
///   delay between a shot in the presented world and the arrival of its events.
inline constexpr std::int64_t k_replay_beam_lookahead_ns = 1'000'000'000;

/// \brief Rebuilds the beam rounds of a replay from its recorded game events, for the rounds no
///   world record held. Not thread-safe; one per publisher.
class ReplayBeamQueue {
   public:
    /// \brief Takes one decoded `k_game_events` batch, in event order.
    /// \detail A `k_fire` whose body is a beam kind
    /// (`isBeamProjectile(weapon::projectile(weapon))`)
    ///   is remembered by `projectile_id`; a later beam `k_fire` with the same id replaces it.
    ///   A `k_despawn` or `k_explosion` whose `projectile_id` is remembered queues one EndedRound
    ///   and forgets the fire. That round has: `id` = projectile_id, `weapon`, `muzzle` and
    ///   `spawn_tick` = the fire's weapon, position and tick, `end_position` and `end_tick` = the
    ///   end event's position and tick, `owner` = the fire's owner, and `owner_team` =
    ///   `spawn.team_id` of the agent in `agents` whose `spawn.agent_id` is that owner (0 when none
    ///   is). Every other event is ignored: non-beam fires, other kinds, and end events whose id is
    ///   not remembered. Queued rounds keep their queue order.
    void addEvents(std::span<NetGameEvent const> events, std::span<PlayerState const> agents);
    /// \brief Remembers the `spawn.id` of every projectile in `world.projectiles` as held by a
    /// world.
    void noteWorld(WorldState const& world);
    /// \brief Removes every queued round with `end_tick <= tick` and returns those whose id
    ///   `noteWorld` never saw, in queue order. Rounds whose id was seen are dropped, because the
    ///   ledger already observes them. Rounds with a later end_tick stay queued.
    [[nodiscard]] std::vector<EndedRound> takeDue(TickPoint tick);
    /// \brief Forgets remembered fires, queued rounds and seen ids, as if default-constructed.
    void reset();

   private:
    std::unordered_map<std::uint64_t, NetGameEvent> m_fires;
    std::vector<EndedRound> m_queued;
    // ISSUE 26-12-07-19 ReplayBeamQueue's seen ids and unmatched fires grow until a reset
    std::set<std::uint64_t> m_seen;
};

}  // namespace unbound
