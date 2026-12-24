/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/replay/round_backfill.hpp"
#include "src/unbound/replay/round_sightings.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief How far ahead of the playback position SpoolPublisher reads a replay's game events (1 s):
///   more than a client recording's input lead plus round trip, the delay between a shot in the
///   presented world and the arrival of its events.
inline constexpr std::int64_t k_replay_round_lookahead_ns = 1'000'000'000;
/// \brief How far behind the playback position SpoolPublisher starts reading events after a reset
///   (one back-fill span, 500 ms), so a round fired before a seek is known.
inline constexpr std::int64_t k_replay_round_backscan_ns =
    replay::k_backfill_max_span_ticks * k_physics_tick_ns;
/// \brief How long after its end tick a round anchored on its end event is shown once, despawning,
///   at its end position (100 ms).
inline constexpr std::int64_t k_replay_round_end_window_ns = 100'000'000;

/// \brief Rebuilds, from a replay's game events, the beam rounds no world record held (as ended
///   rounds) and the flight of non-beam rounds a world record holds late or never (as projectiles
///   in the published world). Not thread-safe; one per publisher.
class ReplayRoundQueue {
   public:
    /// \brief Takes one decoded `k_game_events` batch, in event order.
    /// \detail Beams (unchanged): a `k_fire` whose body is a beam kind
    ///   (`isBeamProjectile(weapon::projectile(weapon))`) is remembered by `projectile_id`; a later
    ///   beam `k_fire` with the same id replaces it. A `k_despawn` or `k_explosion` whose
    ///   `projectile_id` is a remembered beam queues one EndedRound and forgets the fire: `id` =
    ///   projectile_id, `weapon`, `muzzle` and `spawn_tick` = the fire's weapon, position and tick,
    ///   `end_position` = `endPosition(end, the round's k_fire)`, `end_tick` = the end event's,
    ///   `owner` = the fire's owner, `owner_team` = `spawn.team_id` of the agent in `agents` whose
    ///   `spawn.agent_id` is that owner (0 when none is). Queued beam rounds keep their queue
    ///   order.
    ///   Rounds (new): a `k_fire` whose weapon is not `k_none`, not a beam kind and whose body is
    ///   not `weapon::ProjectileType::k_flag` is remembered by `projectile_id` with its tick T0,
    ///   position p0, owner, weapon and the owner's team in `agents` (same rule, 0 when none),
    ///   unless that id is already remembered (the first fire counts). A `k_despawn` or
    ///   `k_explosion` for a remembered round with no end yet and tick >= T0 sets its end (tick Te,
    ///   position pe = `endPosition(end, the round's k_fire)`).
    ///   An end event for which that `endPosition` is empty is ignored: the fire or round stays
    ///   remembered, and a later end can still count.
    ///   Every other event is ignored.
    /// \detail Order: an end event (k_despawn, k_explosion) may be read before its fire. One whose
    ///   id is no remembered fire is kept, the first read per id. When a fire with that id is read
    ///   and the kept end's tick is at or after the fire's tick, the result is as if the end had
    ///   been read right after the fire (so one without an `endPosition` for that fire is dropped
    ///   without effect); else the kept end is dropped. For a remembered round an
    ///   end with tick < T0 is ignored, and a second end is ignored.
    void addEvents(std::span<NetGameEvent const> events, std::span<PlayerState const> agents);

    /// \brief Remembers the `spawn.id` of every projectile in `world.projectiles` as held by a
    ///   world, seen last at `world.tick` (used by `takeDue` for beams only).
    void noteWorld(WorldState const& world);

    /// \brief Puts every remembered round's rebuilt flight into `world`, with X = world->tick.
    /// \detail Anchor of a round (T0, p0): the sighting `sightings->find(id)` when `sightings` is
    ///   non-null and it returns one with tick > T0 ("sighting anchor", Ta = its tick, pa = its
    ///   position); else its end when set with Te > T0 ("end anchor", Ta = Te, pa = pe); else none,
    ///   and the round is skipped. A round with Ta - T0 > k_backfill_max_span_ticks ticks is
    ///   skipped. For each remaining round, in ascending id order:
    ///   - Sighting anchor, T0 <= X < Ta: every projectile with that id is removed from
    ///     `world->projectiles` (a late recorded copy is replaced), and one copy is appended:
    ///     `spawn` = {id, owner, owner_team, weapon, spawn_timestamp = T0, origin = p0};
    ///     `live.position` = lerpPoint(p0, pa, (X - T0) / (Ta - T0)) (each axis rounded to the mm);
    ///     `prev_position` = that position; `velocity` per axis round((pa - p0) / (Ta - T0)) in
    ///     mm/s, clamped to +-k_max_wire_speed_mm_s; `motion` k_free; `should_despawn` false; every
    ///     other field default (as backfillRounds' copy).
    ///   - End anchor, T0 <= X < Ta: the same copy is appended only when `world` holds no
    ///     projectile with that id; a world that holds the round is left untouched (its recorded
    ///     flight, curved or bounced, is kept, as backfillRounds skips such a record).
    ///   - End anchor, Ta <= X < Ta + k_replay_round_end_window_ns, no projectile with that id in
    ///     `world`, and this round's despawning copy not yet appended since it was remembered: the
    ///     same copy with `position` = `prev_position` = pe and `should_despawn` true is appended
    ///     once.
    ///   - Otherwise nothing (X < T0; a sighting anchor at X >= Ta, where the recorded world holds
    ///     the round; an end anchor after its window).
    ///   Appended copies follow the world's existing projectiles. Nothing else in `world` changes.
    /// \pre world is non-null.
    void applyGhosts(WorldState* world, replay::RoundSightings const* sightings);

    /// \brief Beams: removes every queued beam round with `end_tick <= tick` and returns those
    ///   whose id is not a remembered seen id, in queue order. Rounds whose id was seen are
    ///   dropped, because the ledger already observes them. Rounds with a later end_tick stay
    ///   queued.
    /// \detail Then forgets, so memory stays bounded over a long replay: every seen id last seen
    ///   more than k_trail_history_retention_ns before `tick` that no still-queued round has, and
    ///   every remembered beam fire and non-beam round whose fire tick, and every kept end whose
    ///   tick, lies more than k_trail_history_retention_ns before `tick`.
    [[nodiscard]] std::vector<EndedRound> takeDue(TickPoint tick);

    /// \brief Forgets remembered fires, rounds, kept ends, queued rounds and seen ids, as if
    ///   default-constructed.
    void reset();

   private:
    /// \brief A remembered non-beam round: its k_fire event and, once read, its end.
    struct Round {
        NetGameEvent fire;
        std::uint8_t owner_team = 0;
        std::optional<TickPoint> end_tick;
        Vec3Point<ExactLength> end_position;
        bool end_shown = false;
    };

    /// \brief Applies the end event `end` to the remembered fire or round with its id; one without
    ///   an endPosition for that fire changes nothing.
    /// \return False when neither is remembered, and nothing changed.
    bool applyEnd(NetGameEvent const& end, std::span<PlayerState const> agents);

    std::unordered_map<std::uint64_t, NetGameEvent> m_fires;
    std::map<std::uint64_t, Round> m_rounds;
    std::unordered_map<std::uint64_t, NetGameEvent> m_early_ends;
    std::vector<EndedRound> m_queued;
    std::unordered_map<std::uint64_t, TickPoint> m_seen;
};

}  // namespace unbound
